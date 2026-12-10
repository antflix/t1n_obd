#!/usr/bin/env python3
"""Run actual production flush/input/callback code with inert host HALs.
No device, serial port, bus, speaker or network is opened.
"""
from pathlib import Path
import subprocess
import tempfile
r=Path(__file__).resolve().parents[1]
s=(r/'firmware/t1n_obd/p4_lvgl_dashboard.h').read_text()
callback=s[s.index('static bool IRAM_ATTR p4TransferComplete'):s.index('static bool p4BeginBus')]
transport=s[s.index('static bool p4WriteReg'):s.index('static lv_obj_t *p4Label')]
tick=s[s.index('static void p4DashboardTick()'):];assert tick.rstrip().endswith('}')
tmp=tempfile.TemporaryDirectory(prefix='display-transport-');out=Path(tmp.name)
pre=r'''
#include "p4_display_perf.h"
#include <cassert>
#include <cstdio>
#include <vector>
#include <utility>
#define IRAM_ATTR
#define LV_INDEV_DEF_READ_PERIOD 30
#define LV_DISP_DEF_REFR_PERIOD 30
using BaseType_t=int;
static constexpr int pdFALSE=0,pdTRUE=1,ESP_OK=0,portMAX_DELAY=-1;
using esp_lcd_panel_io_handle_t=void*;
struct esp_lcd_panel_io_event_data_t{};
struct lv_disp_drv_t{};struct lv_indev_drv_t{};
struct lv_area_t{int x1,y1,x2,y2;};struct lv_color_t{uint16_t full;};
struct lv_indev_data_t{struct {int x,y;}point;int state;};
static constexpr int LV_INDEV_STATE_PRESSED=1,LV_INDEV_STATE_RELEASED=0;
static uint32_t clockUs=0;
static uint32_t micros(){return clockUs;}
static uint32_t millis(){return clockUs/1000;}
static P4DisplayPerf p4DisplayPerf;
static void *p4Io=nullptr,*p4TransferDone=nullptr;
static bool outstanding=false,inIsr=false;
static int signalCount=0,ready=0,failReg=0,regCount=0;
static bool failColor=false;
static std::vector<std::pair<int,int>> registers;
static void xSemaphoreGiveFromISR(void*,int *wake){assert(inIsr&&outstanding);signalCount++;*wake=pdTRUE;}
static int xSemaphoreTake(void*,int);
static void lv_disp_flush_ready(lv_disp_drv_t*){assert(!outstanding);ready++;}
struct Log{int messages=0;void println(const char*){messages++;}void printf(const char*,...){messages++;}}Serial;
static int esp_lcd_panel_io_tx_param(void*,int reg,const void *data,int bytes){
 assert(!outstanding&&bytes==1);registers.emplace_back(reg,*(const uint8_t*)data);clockUs+=10;
 return ++regCount==failReg?-1:ESP_OK;
}
static int esp_lcd_panel_io_tx_color(void*,int reg,const void*,int bytes){
 assert(!outstanding&&reg==4&&bytes>0&&bytes<=16384);clockUs+=5;
 if(failColor)return -1;outstanding=true;return ESP_OK;
}
struct GslTouch{unsigned x,y;};
static bool touchReady=true;
struct Touch{bool down=true;unsigned x=250,y=150;bool readTouch(GslTouch *p,int n,uint8_t &count){assert(n==5);clockUs+=300;count=down?1:0;p[0]={x,y};return true;}}touch;
'''
tick_hal=r'''
static uint32_t p4LastUi=0,p4LastTick=0;
static unsigned updates=0,ticks=0;
static void lv_tick_inc(uint32_t delta){ticks+=delta;}
static void p4UpdateUi(){++updates;clockUs+=100;}
static void p4SavedTick(){}
static void p4TraceTick(uint32_t){}
static void lv_timer_handler(){
 clockUs+=90;
 lv_area_t a{0,0,9,9};lv_disp_drv_t driver;lv_color_t buf[100]{};
 p4Flush(&driver,&a,buf);clockUs+=20;
}
'''
post=r'''
static int xSemaphoreTake(void*,int timeout){
 assert(outstanding&&timeout==portMAX_DELAY&&signalCount==0);
 clockUs+=200;inIsr=true;assert(p4TransferComplete(nullptr,nullptr,nullptr));inIsr=false;
 assert(signalCount==1);signalCount--;outstanding=false;return pdTRUE;
}
static void resetTransfer(){regCount=0;failReg=0;failColor=false;registers.clear();}
int main(){
 lv_disp_drv_t driver;lv_color_t pixels[8192]{};lv_area_t a{23,101,278,108};
 p4Flush(&driver,&a,pixels);
 const std::vector<std::pair<int,int>> expected={{0x56,23},{0x57,0},{0x58,101},{0x59,0},{0x5a,0},{0x5b,1},{0x5c,8},{0x5d,0},{0x5f,23},{0x60,0},{0x61,101},{0x62,0}};
 assert(registers==expected&&ready==1&&!p4DisplayPerf.flushActive);
 assert(p4DisplayPerf.flush.lastUs==325&&p4DisplayPerf.windowUs==120&&p4DisplayPerf.transferWaitUs==205&&p4DisplayPerf.pixels==2048);
 // Every window failure and color-enqueue failure releases LVGL exactly once,
 // never overlaps DMA with a window write, and permits the next flush to work.
 for(int fault=1;fault<=13;fault++){
  resetTransfer();const int before=ready;const auto successful=p4DisplayPerf.pixels;
  if(fault<=12)failReg=fault;else failColor=true;
  p4Flush(&driver,&a,pixels);assert(ready==before+1&&!outstanding&&p4DisplayPerf.pixels==successful);
  resetTransfer();p4Flush(&driver,&a,pixels);assert(ready==before+2&&p4DisplayPerf.pixels==successful+2048);
 }
 assert(p4DisplayPerf.flushErrors==13&&Serial.messages==1);
 lv_indev_data_t data{};p4TouchRead(nullptr,&data);assert(data.state==LV_INDEV_STATE_PRESSED&&data.point.x==250);
 clockUs+=90000;touch.down=false;p4TouchRead(nullptr,&data);assert(data.state==LV_INDEV_STATE_RELEASED);
 touch.down=true;touch.x=1024;p4TouchRead(nullptr,&data);assert(data.state==LV_INDEV_STATE_RELEASED);
 assert(p4TouchStats.reads==3&&p4TouchStats.failures==0&&p4TouchStats.contacts==2&&p4TouchStats.presses==1);
 assert(p4TouchStats.offPanel==1&&p4TouchStats.lastX==1024&&p4TouchStats.lastY==150&&p4TouchStats.lastCount==1&&Serial.messages==3);
 assert(p4DisplayPerf.input.count==3&&p4DisplayPerf.input.maxUs==300&&p4DisplayPerf.input.skippedSlots==2);
 p4RefreshMonitor(nullptr,0,2048);assert(p4DisplayPerf.refresh.count==1&&p4DisplayPerf.refresh.lastStartUs==clockUs&&p4DisplayPerf.lastRefreshPixels==2048);
 assert(p4DisplayPerf.handler.count==0&&p4DisplayPerf.ui.count==0);
 // Backlight duty is clamped to 30..100 and written to both PWM compare registers.
 resetTransfer();registers.clear();failReg=0;
 assert(p4SetBacklight(10)&&(registers==std::vector<std::pair<int,int>>{{0x88,30},{0x8c,30}}));
 registers.clear();assert(p4SetBacklight(250)&&(registers==std::vector<std::pair<int,int>>{{0x88,100},{0x8c,100}}));
 registers.clear();assert(p4SetBacklight(55)&&(registers==std::vector<std::pair<int,int>>{{0x88,55},{0x8c,55}}));
 clockUs=1100000;resetTransfer();p4DashboardTick();
 assert(updates==1&&ticks==1100&&p4DisplayPerf.ui.lastUs==100);
 assert(p4DisplayPerf.handler.lastUs==435&&p4DisplayPerf.handlerOtherUs==110);
 p4DashboardTick();assert(updates==1&&p4DisplayPerf.handler.count==2&&p4DisplayPerf.handlerOtherUs==220);
 puts("Production flush/input: LT7381 register order, single outstanding DMA, ISR semaphore, completion ownership, all 13 enqueue failures/retry, one error log, input bounds and timing counters PASS (inert HAL)");
}
'''
source=out/'transport.cpp';source.write_text(pre+callback+transport+tick_hal+tick+post)
subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-Wno-misleading-indentation','-fsanitize=undefined','-fno-sanitize-recover=all','-I'+str(r/'firmware/t1n_obd'),str(source),'-o',str(out/'test')],check=True)
subprocess.run([str(out/'test')],check=True)
