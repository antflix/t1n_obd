#!/usr/bin/env python3
"""Compile the actual P4 alert integration with inert Arduino/RTOS fixtures."""
from pathlib import Path
import re, subprocess, os
root=Path(__file__).resolve().parents[1]
out=root/'artifacts/runtime';out.mkdir(parents=True,exist_ok=True)
source=(root/'firmware/t1n_obd/39_speaker_alerts.ino').read_text()
source=source.replace('#include "p4_display_test.h"','').replace('#include <freertos/queue.h>','')
critical=(root/'firmware/t1n_obd/39_critical_alerts.ino').read_text()
critical=critical[critical.index('static const CriticalRule criticalRules[]'):critical.index('void criticalAlertsTick')]
display=(root/'firmware/t1n_obd/p4_display_test.h').read_text()
pins='\n'.join(line for line in display.splitlines() if line.startswith('static constexpr int'))
router=(root/'firmware/t1n_obd/15_relay_router.ino').read_text()
pins+='\n'+router[router.index('static const uint8_t K_RX'):router.index('static const uint8_t K_OBD')]
pre='''
#define CONFIG_IDF_TARGET_ESP32P4 1
#include "audible_bridge.h"
#include <vector>
#include <cassert>
#include <cstring>
#include <cstdio>
#define portMUX_TYPE int
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(x) ((void)(x))
#define portEXIT_CRITICAL(x) ((void)(x))
#define pdTRUE 1
#define pdPASS 1
#define portMAX_DELAY 0xffffffff
struct Queue {std::vector<unsigned char> bytes;};
static Queue q;using QueueHandle_t=Queue*;
static bool taskAvailable=true;
static QueueHandle_t xQueueCreate(int,size_t n){q.bytes.resize(n);return &q;}
static int xQueueOverwrite(QueueHandle_t q,const void *p){memcpy(q->bytes.data(),p,q->bytes.size());return 1;}
static int xQueueReceive(QueueHandle_t,void*,uint32_t){return 0;}
static void vQueueDelete(QueueHandle_t){}
static int xTaskCreate(void(*)(void*),const char*,int,void*,int,void*){return taskAvailable?pdPASS:0;}
static uint32_t now=1;static uint32_t millis(){return now;}
static std::vector<unsigned char> nvs;
struct Preferences {
 bool begin(const char*,bool){return true;}
 size_t getBytesLength(const char*){return nvs.size();}
 size_t getBytes(const char*,void *p,size_t n){if(nvs.size()!=n)return 0;memcpy(p,nvs.data(),n);return n;}
 size_t putBytes(const char*,const void *p,size_t n){nvs.assign((const unsigned char*)p,(const unsigned char*)p+n);return n;}
 void end(){}
};
struct ValueState {double value=0;uint32_t updatedMs=0;bool valid=false;};
static ValueState engCoolant,engOilTemp,engBattery,engRail,engBoost,engLowFuel,engIntake,engRpm,engSpeed;
'''
main='''
int main(){
 audibleBegin();auto view=audibleRead();assert(view.hardware==audible::HardwareStatus::PinConflict&&audibleHardware.pin==7);
 assert(!view.settings.enabled&&view.settings.volume==10);
 // Exact current critical thresholds and debounce values, read from firmware.
 assert(criticalRules[0].high==115&&criticalRules[0].hysteresis==3&&criticalRules[0].debounceMs==2000);
 assert(criticalRules[1].high==130&&criticalRules[1].hysteresis==5&&criticalRules[1].debounceMs==2000);
 assert(criticalRules[2].low==12.5&&criticalRules[2].high==15.2&&criticalRules[2].hysteresis==0.3&&criticalRules[2].debounceMs==5000);
 audible::Request r;r.command=audible::Command::Save;r.revision=view.revision;r.settings=view.settings;r.settings.enabled=true;
 assert(audibleEnqueue(r)&&!audibleEnqueue(r));audibleTick();assert(!audibleSettings.enabled&&strstr(audibleRead().message,"GPIO7"));
 r.settings.enabled=false;r.settings.rules[0].enabled=true;r.settings.volume=14;
 assert(audibleEnqueue(r));audibleTick();view=audibleRead();assert(view.settings.volume==14&&view.saving&&view.revision==2);
 // Simulate the worker's queued NVS record, then verify startup reads it.
 const auto *save=reinterpret_cast<const AudibleSave*>(q.bytes.data());
 audible::Settings decoded;assert(audible::decode(save->bytes,sizeof(save->bytes),decoded)&&decoded.volume==14&&decoded.rules[0].enabled);
 nvs.assign(save->bytes,save->bytes+sizeof(save->bytes));audibleSettings={};audibleBegin();assert(audibleRead().settings.volume==14);
 // Generation-checked acknowledgement and persistent visual state on stale data.
 now=100;engCoolant={112,now,true};audibleTick();now=2200;engCoolant.updatedMs=now;audibleTick();
 view=audibleRead();assert(view.custom[0].active&&view.custom[0].generation==1);
 r={};r.command=audible::Command::Acknowledge;r.rule=0;r.generation=2;assert(audibleEnqueue(r));audibleTick();assert(!audibleRead().custom[0].acknowledged);
 r.generation=1;assert(audibleEnqueue(r));audibleTick();assert(audibleRead().custom[0].active&&audibleRead().custom[0].acknowledged);
 now=30000;audibleTick();assert(audibleRead().custom[0].active&&!audibleRead().custom[0].fresh);
 r={};r.command=audible::Command::Preview;assert(audibleEnqueue(r));audibleTick();assert(audibleScheduler.voice.priority==audible::Priority::None);
 // Active custom configuration cannot disappear by being edited or disabled.
 r.command=audible::Command::Save;r.settings=audibleSettings;r.settings.rules[0].enabled=false;r.revision=audibleRevision;
 assert(audibleEnqueue(r));audibleTick();assert(audibleRead().custom[0].active&&audibleSettings.rules[0].enabled);
 // Storage task failure leaves the previously applied settings intact.
 taskAvailable=false;audibleBegin();r.settings=audibleSettings;r.settings.volume=20;r.revision=audibleRevision;assert(audibleEnqueue(r));audibleTick();assert(audibleSettings.volume==14);
 puts("runtime: actual pin constants, exact critical rules, bounded mailbox, no enable/preview, NVS queue/load, active stale/ack, storage failure PASS");
}
'''
file=out/'runtime.cpp';file.write_text(pre+critical+pins+'\n'+source+main)
subprocess.run(['g++','-std=c++17','-g','-fsanitize=address,undefined','-I'+str(root/'firmware/t1n_obd'),str(file),'-o',str(out/'runtime')],check=True)
env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0')
subprocess.run([str(out/'runtime')],env=env,check=True)
