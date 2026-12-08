#!/usr/bin/env python3
"""Render the actual P4 LVGL alerts/controls with silent host-only bindings."""
from pathlib import Path
import os, runpy, argparse, subprocess
ROOT=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser();p.add_argument('--out',type=Path,default=ROOT/'artifacts/native');p.add_argument('--objects',type=Path,default=Path('/tmp/p4-operator-native-objects'));p.add_argument('--lvgl',type=Path,default=Path('/tmp/t1n-lvgl-8.3.11'));args=p.parse_args()
out=args.out.resolve();out.mkdir(parents=True,exist_ok=True)
os.environ['P4_NATIVE_WORK_DIR']=str(out)
runpy.run_path(str(ROOT/'tests/native_p4/prepare.py'))
source=(out/'p4-operator-native.cpp').read_text()
# Reuse the display framebuffer harness, with an alert-only main and silent bridge.
source=source[:source.index('static void render(')]
bridge='''
#include "audible_bridge.h"
static audible::View fixtureView;
static audible::Request fixtureRequest;
static unsigned fixtureRequests=0;
static audible::View audibleRead(){return fixtureView;}
static bool audibleEnqueue(const audible::Request &r){fixtureRequest=r;fixtureRequests++;return true;}
'''
index=source.index('struct P4Metric')
source=source[:index]+bridge+source[index:]
source+='''
static void render(const char *path){now+=100;lv_tick_inc(100);lv_refr_now(nullptr);FILE *f=fopen(path,"wb");assert(f);fprintf(f,"P6\\n1024 600\\n255\\n");for(auto pixel:frame){uint32_t c=lv_color_to32(pixel);unsigned char rgb[]={uint8_t(c>>16),uint8_t(c>>8),uint8_t(c)};fwrite(rgb,1,3,f);}fclose(f);}
int main(){
 fixtureView.hardware=audible::HardwareStatus::PinConflict;
 snprintf(fixtureView.message,sizeof(fixtureView.message),"Speaker disabled. Visual alerts remain available.");
 if(getenv("P4_NATIVE_NO_UI_MEMORY")){assert(!p4DashboardBegin());return 0;}
 assert(p4DashboardBegin());
 p4AlertsShared.count=3;
 p4AlertsShared.rows[0]={"coolant","Coolant temperature","C","Stop safely and turn the engine off. Let it cool before inspection.",-INFINITY,115,118,13,100,true,false,true,true};
 p4AlertsShared.rows[1]={"oilTemp","Engine oil temperature","C","Allow the engine to cool.",-INFINITY,130,100,0,100,false,false,true,true};
 p4AlertsShared.rows[2]={"battery","Charging voltage","V","Check charging system and drive belt.",12.5,15.2,14.1,0,100,false,false,true,true};
 lv_event_send(p4Nav[3],LV_EVENT_CLICKED,nullptr);p4UpdateUi();render("alerts.ppm");
 lv_event_send(p4SoundButton,LV_EVENT_CLICKED,nullptr);assert(p4SoundModal);render("sound.ppm");
 assert(lv_obj_has_state(p4SoundPreview,LV_STATE_DISABLED));assert(lv_obj_has_state(p4SoundEnabled,LV_STATE_DISABLED));
 assert(strstr(lv_label_get_text(p4SoundHardware),"GPIO7"));
 assert(lv_slider_get_value(p4SoundVolume)==10&&!lv_obj_has_state(p4SoundEnabled,LV_STATE_CHECKED));
 // UI uses displayed Fahrenheit, passes typed above/below values and debounce.
 lv_event_send(lv_obj_get_child(p4SoundModal,4),LV_EVENT_CLICKED,nullptr);
 lv_dropdown_set_selected(p4SoundSensor,2);lv_event_send(p4SoundSensor,LV_EVENT_VALUE_CHANGED,nullptr);
 assert(strstr(lv_label_get_text(p4SoundRange)," V"));
 lv_dropdown_set_selected(p4SoundDirection,1);lv_textarea_set_text(p4SoundThreshold,"12.8");lv_textarea_set_text(p4SoundHysteresis,"0.4");
 lv_obj_add_state(p4SoundRuleEnabled,LV_STATE_CHECKED);lv_dropdown_set_selected(p4SoundDebounce,1);
 unsigned before=fixtureRequests;lv_textarea_set_text(p4SoundThreshold,"999");p4SoundSave(nullptr);assert(fixtureRequests==before);
 lv_textarea_set_text(p4SoundThreshold,"12.8");p4SoundSave(nullptr);assert(fixtureRequests==before+1);
 const auto&r=fixtureRequest.settings.rules[0];assert(r.enabled&&r.sensor==audible::Sensor::Battery&&r.direction==audible::Direction::Below&&r.threshold==12.8&&r.hysteresis==0.4&&r.debounceMs==5000);
 assert(fixtureRequest.revision==fixtureView.revision);
 // Switch tabs through callbacks and render the native rule editor.
 for(int i=0;i<3;i++)p4AlertShow(p4SoundContent[i],i==1);
 render("custom-rule.ppm");
 lv_event_send(p4SoundThreshold,LV_EVENT_CLICKED,nullptr);assert(p4SoundKeyboard);render("keyboard.ppm");p4SoundKeyboardEvent(nullptr);
 return 0;
}
'''
# Replace the final keyboard-close call (requires a real LVGL event) and finish UI checks.
source=source.replace('p4SoundKeyboardEvent(nullptr);\n return 0;', '''lv_event_send(p4SoundKeyboard,LV_EVENT_READY,nullptr);assert(!p4SoundKeyboard);
 fixtureView.settings=fixtureRequest.settings;fixtureView.custom[0].active=true;fixtureView.custom[0].generation=7;fixtureView.custom[0].value=12.1;fixtureView.custom[0].fresh=false;
 for(int i=0;i<3;i++)p4AlertShow(p4SoundContent[i],i==2);p4AudibleRefresh();render("custom-active.ppm");
 assert(strstr(lv_label_get_text(p4SoundActiveText[0]),"NO FRESH DATA"));
 lv_event_send(p4SoundAck[0],LV_EVENT_CLICKED,nullptr);assert(fixtureRequest.command==audible::Command::Acknowledge&&fixtureRequest.generation==7&&fixtureRequest.rule==0);
 assert(fixtureView.custom[0].active);fixtureView.custom[0].acknowledged=true;p4AudibleRefresh();assert(lv_obj_has_flag(p4SoundAck[0],LV_OBJ_FLAG_HIDDEN));
 p4SoundClose(nullptr);assert(!p4SoundModal);p4UpdateUi();render("acknowledged.ppm");
 assert(p4AlertsShared.rows[0].active&&!p4AlertsShared.rows[0].acknowledged);
 lv_mem_monitor_t m;lv_mem_monitor(&m);size_t free=m.free_size;
 for(int i=0;i<40;i++){p4SoundOpen(nullptr);p4SoundClose(nullptr);}lv_mem_monitor(&m);assert(m.free_size+1000>=free&&m.free_size>16000);
 assert(queued==0);printf("native: controls, typed units/ranges, saved request, keyboard, active/stale/ack visibility; %zu bytes free; no operator requests PASS\\n",m.free_size);
 return 0;''')
(out/'audible-native.cpp').write_text(source)
objects=sorted(args.objects.glob('*.o'))
assert objects,'Build LVGL objects first (see docs/audible-alerts.md)'
subprocess.run(['g++','-std=c++17','-O1','-DCONFIG_IDF_TARGET_ESP32P4','-DLV_CONF_INCLUDE_SIMPLE','-I'+str(ROOT/'firmware/t1n_obd'),'-I'+str(ROOT/'tests/native_p4'),'-I'+str(args.lvgl),str(out/'audible-native.cpp'),str(ROOT/'firmware/t1n_obd/p4_lvgl_memory.cpp'),*map(str,objects),'-lm','-o',str(out/'audible-native')],check=True)
subprocess.run([str(out/'audible-native')],cwd=out,check=True)
try:
 from PIL import Image
 for file in out.glob('*.ppm'):Image.open(file).save(file.with_suffix('.png'))
except ImportError:pass
