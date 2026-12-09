#pragma once
#include "audible_bridge.h"
// Separate from the critical visual page and operator Tests page. LVGL task only.
static lv_obj_t *p4SoundButton,*p4SoundButtonText,*p4SoundModal,*p4SoundOverlay,*p4SoundContent[3];
static lv_obj_t *p4SoundMessage,*p4SoundHardware,*p4SoundVolume,*p4SoundVolumeText,*p4SoundEnabled,*p4SoundMute,*p4SoundTone,*p4SoundPreview;
static lv_obj_t *p4SoundSlot,*p4SoundSensor,*p4SoundDirection,*p4SoundThreshold,*p4SoundHysteresis,*p4SoundDebounce,*p4SoundRuleEnabled,*p4SoundRange,*p4SoundKeyboard;
static lv_obj_t *p4SoundActiveText[4],*p4SoundAck[4];
static audible::View p4SoundView;
static audible::Settings p4SoundDraft;
static uint32_t p4SoundRevision=0;
static uint8_t p4SoundRule=0;
static bool p4SoundLoading=false;
static const char *p4SoundNotice=nullptr;
static uint32_t p4SoundNoticeResponse=0;
static bool p4SoundAwaitResponse=false;
static void p4SoundShowNotice(const char *text,bool awaiting=false,uint32_t response=0){
 p4SoundNotice=text;p4SoundAwaitResponse=awaiting;p4SoundNoticeResponse=response;
 p4SetText(p4SoundMessage,text);
}
static void p4SoundSend(const audible::Request &request,const char *waiting,const char *busy){
 // A queue admission is not a result. Keep the local notice until the shared state advances.
 const auto response=audibleRead().response;
 if(audibleEnqueue(request))p4SoundShowNotice(waiting,true,response);else p4SoundShowNotice(busy);
}

static lv_obj_t *p4SoundAction(lv_obj_t *parent,const char *text,int x,int y,int width,lv_event_cb_t callback,void *data=nullptr){
 auto*b=lv_btn_create(parent);lv_obj_set_pos(b,x,y);lv_obj_set_size(b,width,42);lv_obj_set_style_bg_color(b,lv_color_hex(0x23546a),0);p4PressFeedback(b);
 auto*l=p4Label(b,text,0,0,&lv_font_montserrat_14,0xffffff);lv_obj_center(l);
 lv_obj_add_event_cb(b,callback,LV_EVENT_CLICKED,data);return b;
}
static void p4SoundClose(lv_event_t*){if(p4SoundModal){lv_obj_del(p4SoundOverlay);p4SoundOverlay=nullptr;p4SoundModal=nullptr;p4SoundKeyboard=nullptr;}}
static void p4SoundVolumeChanged(lv_event_t*){char text[80];snprintf(text,sizeof(text),"Volume: %d%%",lv_slider_get_value(p4SoundVolume));p4SetText(p4SoundVolumeText,text);}
static constexpr uint32_t P4SoundDelays[]={2000,5000,10000,30000};
static constexpr uint16_t P4SoundDelayCount=sizeof(P4SoundDelays)/sizeof(*P4SoundDelays);
static constexpr char P4SoundDelayOptions[]="2 seconds\n5 seconds\n10 seconds\n30 seconds";
static uint32_t p4SoundSelectedDelay(uint32_t saved){
 const auto selected=lv_dropdown_get_selected(p4SoundDebounce);
 return selected<P4SoundDelayCount?P4SoundDelays[selected]:saved;
}
static void p4SoundLoadDelay(uint32_t saved){
 uint16_t i=0;while(i<P4SoundDelayCount&&P4SoundDelays[i]!=saved)++i;
 if(i==P4SoundDelayCount){
  char options[96];snprintf(options,sizeof(options),"%s\n%.3f seconds (saved)",P4SoundDelayOptions,saved/1000.0);
  lv_dropdown_set_options(p4SoundDebounce,options);
 }else lv_dropdown_set_options_static(p4SoundDebounce,P4SoundDelayOptions);
 lv_dropdown_set_selected(p4SoundDebounce,i);
}
static void p4SoundRuleLoad(){
 p4SoundLoading=true;const auto&r=p4SoundDraft.rules[p4SoundRule];
 lv_dropdown_set_selected(p4SoundSensor,(uint8_t)r.sensor);lv_dropdown_set_selected(p4SoundDirection,(uint8_t)r.direction);
 char text[32];snprintf(text,sizeof(text),"%.3f",r.threshold);lv_textarea_set_text(p4SoundThreshold,text);
 snprintf(text,sizeof(text),"%.3f",r.hysteresis);lv_textarea_set_text(p4SoundHysteresis,text);
 p4SoundLoadDelay(r.debounceMs);
 if(r.enabled)lv_obj_add_state(p4SoundRuleEnabled,LV_STATE_CHECKED);else lv_obj_clear_state(p4SoundRuleEnabled,LV_STATE_CHECKED);
 const auto&i=audible::Sensors[(uint8_t)r.sensor];
 char hint[140];snprintf(hint,sizeof(hint),"Range: %.3f to %.3f %s.\nReset margin: how far the reading must recover before the alert can sound again.",i.min,i.max,i.unit);p4SetText(p4SoundRange,hint);
 p4SoundLoading=false;
}
static bool p4SoundRuleStore(){
 auto r=p4SoundDraft.rules[p4SoundRule];r.sensor=(audible::Sensor)lv_dropdown_get_selected(p4SoundSensor);r.direction=(audible::Direction)lv_dropdown_get_selected(p4SoundDirection);
 r.enabled=lv_obj_has_state(p4SoundRuleEnabled,LV_STATE_CHECKED);
 r.debounceMs=p4SoundSelectedDelay(r.debounceMs);
 if(!audible::parseNumber(lv_textarea_get_text(p4SoundThreshold),r.threshold)||!audible::parseNumber(lv_textarea_get_text(p4SoundHysteresis),r.hysteresis)||!audible::validRule(r)){
  p4SoundShowNotice("Invalid rule: check the threshold and reset margin against the shown range.");return false;
 }
 p4SoundDraft.rules[p4SoundRule]=r;return true;
}
static void p4SoundSlotChanged(lv_event_t*){
 if(p4SoundLoading)return;
 uint8_t slot=lv_dropdown_get_selected(p4SoundSlot);
 if(!p4SoundRuleStore()){lv_dropdown_set_selected(p4SoundSlot,p4SoundRule);return;}
 p4SoundRule=slot;p4SoundRuleLoad();
}
static void p4SoundSensorChanged(lv_event_t*){
 if(p4SoundLoading)return;
 auto&r=p4SoundDraft.rules[p4SoundRule];r.sensor=(audible::Sensor)lv_dropdown_get_selected(p4SoundSensor);
 r.direction=(audible::Direction)lv_dropdown_get_selected(p4SoundDirection);
 r.enabled=lv_obj_has_state(p4SoundRuleEnabled,LV_STATE_CHECKED);
 r.debounceMs=p4SoundSelectedDelay(r.debounceMs);
 const auto&i=audible::Sensors[(uint8_t)r.sensor];r.threshold=(i.min+i.max)/2;r.hysteresis=i.hysteresis;p4SoundRuleLoad();
}
static void p4SoundKeyboardEvent(lv_event_t*e){
 if(lv_event_get_code(e)==LV_EVENT_READY||lv_event_get_code(e)==LV_EVENT_CANCEL){lv_obj_del(p4SoundKeyboard);p4SoundKeyboard=nullptr;}
}
static void p4SoundEdit(lv_event_t *e){
 if(p4SoundKeyboard){lv_keyboard_set_textarea(p4SoundKeyboard,lv_event_get_target(e));return;}
 p4SoundKeyboard=lv_keyboard_create(p4SoundModal);lv_obj_set_pos(p4SoundKeyboard,10,270);lv_obj_set_size(p4SoundKeyboard,954,205);
 lv_keyboard_set_mode(p4SoundKeyboard,LV_KEYBOARD_MODE_NUMBER);lv_keyboard_set_textarea(p4SoundKeyboard,lv_event_get_target(e));
 lv_obj_add_event_cb(p4SoundKeyboard,p4SoundKeyboardEvent,LV_EVENT_ALL,nullptr);
}
static lv_obj_t *p4SoundNumber(lv_obj_t *parent,int x,int y){
 auto*t=lv_textarea_create(parent);lv_obj_set_pos(t,x,y);lv_obj_set_size(t,220,42);lv_textarea_set_one_line(t,true);lv_textarea_set_max_length(t,20);lv_textarea_set_accepted_chars(t,"0123456789.-");
 lv_obj_add_event_cb(t,p4SoundEdit,LV_EVENT_CLICKED,nullptr);return t;
}
static lv_obj_t *p4SoundDropdown(lv_obj_t *parent,int x,int y,int width,const char *options){
 auto*d=lv_dropdown_create(parent);lv_obj_set_pos(d,x,y);lv_obj_set_size(d,width,42);lv_dropdown_set_options(d,options);
 lv_obj_set_style_bg_color(d,lv_color_hex(0x142938),0);lv_obj_set_style_border_color(d,lv_color_hex(0x34566d),0);
 lv_obj_set_style_text_color(d,lv_color_hex(0xeaf3f8),0);
 auto*list=lv_dropdown_get_list(d);
 lv_obj_set_style_bg_color(list,lv_color_hex(0x142938),0);lv_obj_set_style_text_color(list,lv_color_hex(0xeaf3f8),0);
 return d;
}
static lv_obj_t *p4SoundSwitch(lv_obj_t *parent,const char *text,int x,int y){
 p4Label(parent,text,x,y+7,&lv_font_montserrat_14,0xeaf3f8);auto*s=lv_switch_create(parent);lv_obj_set_pos(s,x+360,y);return s;
}
static void p4SoundSetTab(int tab){
 for(int i=0;i<3;i++)p4AlertShow(p4SoundContent[i],i==tab);
 if(p4SoundKeyboard){lv_obj_del(p4SoundKeyboard);p4SoundKeyboard=nullptr;}
}
static void p4SoundTab(lv_event_t *e){p4SoundSetTab((intptr_t)lv_event_get_user_data(e));}
static void p4SoundSave(lv_event_t*){
 if(!p4SoundRuleStore()){p4SoundSetTab(1);return;}
 p4SoundDraft.enabled=lv_obj_has_state(p4SoundEnabled,LV_STATE_CHECKED);
 p4SoundDraft.customMute=lv_obj_has_state(p4SoundMute,LV_STATE_CHECKED);
 p4SoundDraft.volume=lv_slider_get_value(p4SoundVolume);p4SoundDraft.tone=(audible::Tone)lv_dropdown_get_selected(p4SoundTone);
 audible::Request request;request.command=audible::Command::Save;request.settings=p4SoundDraft;request.revision=p4SoundRevision;
 p4SoundSend(request,"Applying settings...","Controls busy; try Save again.");
}
static void p4SoundTest(lv_event_t*){
 audible::Request r;r.command=audible::Command::Preview;
 p4SoundSend(r,"Requesting test sound at the saved volume...","Controls busy; try again.");
}
static void p4SoundAcknowledge(lv_event_t *e){
 uint8_t i=(uintptr_t)lv_event_get_user_data(e);if(i>=4)return;
 const auto&s=p4SoundView.custom[i];if(!s.active||s.acknowledged)return;
 audible::Request r;r.command=audible::Command::Acknowledge;r.rule=i;r.generation=s.generation;
 p4SoundSend(r,"Acknowledging alert...","Controls busy; try acknowledge again.");
}
static void p4AudibleRefresh(){
 if(!p4SoundButton)return;
 p4SoundView=audibleRead();unsigned active=0;for(const auto&s:p4SoundView.custom)active+=s.active;
 char text[200];snprintf(text,sizeof(text),"Sound / custom alerts (%u)%s",active,p4SoundView.hardware==audible::HardwareStatus::Ready?"":"  /  speaker off");p4SetText(p4SoundButtonText,text);
 lv_obj_set_style_border_color(p4SoundButton,lv_color_hex(active?0xff856f:0x293e55),0);
 if(!p4SoundModal)return;
 const bool ready=p4SoundView.hardware==audible::HardwareStatus::Ready;
 p4SetText(p4SoundHardware,ready?"Speaker ready. Critical alerts use a siren.":p4SoundView.hardware==audible::HardwareStatus::PinConflict?"Speaker unavailable: speaker and ABS wiring conflict.":"Speaker unavailable. Visual alerts still work.");
 if(ready)lv_obj_clear_state(p4SoundPreview,LV_STATE_DISABLED);else lv_obj_add_state(p4SoundPreview,LV_STATE_DISABLED);
 if(p4SoundRevision!=p4SoundView.revision){
  p4SoundRevision=p4SoundView.revision;p4SoundDraft=p4SoundView.settings;p4SoundRuleLoad();
  lv_slider_set_value(p4SoundVolume,p4SoundDraft.volume,LV_ANIM_OFF);p4SoundVolumeChanged(nullptr);
  lv_dropdown_set_selected(p4SoundTone,(uint8_t)p4SoundDraft.tone);
  if(p4SoundDraft.enabled)lv_obj_add_state(p4SoundEnabled,LV_STATE_CHECKED);else lv_obj_clear_state(p4SoundEnabled,LV_STATE_CHECKED);
  if(p4SoundDraft.customMute)lv_obj_add_state(p4SoundMute,LV_STATE_CHECKED);else lv_obj_clear_state(p4SoundMute,LV_STATE_CHECKED);
 }
 if(ready||lv_obj_has_state(p4SoundEnabled,LV_STATE_CHECKED))lv_obj_clear_state(p4SoundEnabled,LV_STATE_DISABLED);
 else lv_obj_add_state(p4SoundEnabled,LV_STATE_DISABLED);
 if(p4SoundAwaitResponse&&p4SoundNoticeResponse!=p4SoundView.response){p4SoundNotice=nullptr;p4SoundAwaitResponse=false;}
 if(!p4SoundNotice){
  snprintf(text,sizeof(text),"%s%s",p4SoundView.message,p4SoundView.saveFailed?" Save failed; retry Save.":p4SoundView.saving?" Saving...":"");
  p4SetText(p4SoundMessage,text);
 }
 for(uint8_t i=0;i<4;i++){
  const auto&s=p4SoundView.custom[i];const auto&r=p4SoundView.settings.rules[i];const auto&info=audible::Sensors[(uint8_t)r.sensor];
  if(s.active)snprintf(text,sizeof(text),"Rule %u: %s  %.1f %s\n%s%s",i+1,info.label,s.value,info.unit,s.acknowledged?"ACKNOWLEDGED":"ACTIVE",s.fresh?"":" / NO FRESH DATA - last reading");
  else snprintf(text,sizeof(text),"Rule %u: %s\n%s",i+1,info.label,r.enabled?(s.fresh?"Monitoring":"No fresh data"):"Disabled");
  p4SetText(p4SoundActiveText[i],text);p4AlertShow(p4SoundAck[i],s.active&&!s.acknowledged);
 }
}
static void p4SoundOpen(lv_event_t*){
 if(p4SoundModal)return;
 p4SoundNotice=nullptr;p4SoundAwaitResponse=false;
 p4SoundView=audibleRead();p4SoundDraft=p4SoundView.settings;p4SoundRevision=p4SoundView.revision;p4SoundRule=0;
 p4SoundOverlay=p4Panel(lv_scr_act(),0,0,1024,600,0x08131e);
 lv_obj_set_style_bg_opa(p4SoundOverlay,LV_OPA_60,0);lv_obj_set_style_border_width(p4SoundOverlay,0,0);
 lv_obj_add_flag(p4SoundOverlay,LV_OBJ_FLAG_CLICKABLE);
 p4SoundModal=p4Panel(p4SoundOverlay,24,70,976,483,0x101f2c);
 p4Label(p4SoundModal,"Sound and custom alerts",20,14,&lv_font_montserrat_24,0xeaf3f8);
 p4SoundAction(p4SoundModal,"Close",858,7,96,p4SoundClose);
 p4SoundAction(p4SoundModal,"Sound",20,54,180,p4SoundTab,(void*)0);
 p4SoundAction(p4SoundModal,"Custom rules",212,54,180,p4SoundTab,(void*)1);
 p4SoundAction(p4SoundModal,"Active custom alerts",404,54,220,p4SoundTab,(void*)2);
 p4SoundAction(p4SoundModal,"Save settings",760,54,194,p4SoundSave);
 for(int i=0;i<3;i++){p4SoundContent[i]=p4Panel(p4SoundModal,12,105,950,313,0x101f2c);lv_obj_set_style_border_width(p4SoundContent[i],0,0);p4AlertShow(p4SoundContent[i],i==0);}
 auto*sound=p4SoundContent[0];
 p4SoundHardware=p4Label(sound,"",10,0,&lv_font_montserrat_14,0xe0bf87);lv_obj_set_width(p4SoundHardware,920);
 p4SoundEnabled=p4SoundSwitch(sound,"Automatic sounds (off by default)",10,53);
 if(p4SoundDraft.enabled)lv_obj_add_state(p4SoundEnabled,LV_STATE_CHECKED);
 // Cannot enable the blocked driver. Volume/tone/custom settings remain editable.
 if(p4SoundView.hardware!=audible::HardwareStatus::Ready&&!p4SoundDraft.enabled)lv_obj_add_state(p4SoundEnabled,LV_STATE_DISABLED);
 p4SoundVolumeText=p4Label(sound,"",10,108,&lv_font_montserrat_14,0xeaf3f8);
 p4SoundVolume=lv_slider_create(sound);lv_obj_set_pos(p4SoundVolume,22,151);lv_obj_set_size(p4SoundVolume,382,20);lv_obj_set_ext_click_area(p4SoundVolume,12);lv_slider_set_range(p4SoundVolume,0,audible::MaxVolume);lv_slider_set_value(p4SoundVolume,p4SoundDraft.volume,LV_ANIM_OFF);lv_obj_add_event_cb(p4SoundVolume,p4SoundVolumeChanged,LV_EVENT_VALUE_CHANGED,nullptr);p4SoundVolumeChanged(nullptr);
 p4SoundMute=p4SoundSwitch(sound,"Mute custom sounds only",490,53);if(p4SoundDraft.customMute)lv_obj_add_state(p4SoundMute,LV_STATE_CHECKED);
 p4Label(sound,"Custom tone (critical tone is fixed)",490,108,&lv_font_montserrat_14,0xeaf3f8);
 p4SoundTone=p4SoundDropdown(sound,490,136,350,"Chime\nDouble beep\nLow pulse");lv_dropdown_set_selected(p4SoundTone,(uint8_t)p4SoundDraft.tone);
 p4SoundPreview=p4SoundAction(sound,"Play Test Sound",10,211,280,p4SoundTest);
 p4Label(sound,"Save changes before testing. Test sound plays for 15 seconds.\nVisual critical alerts remain active when sound is off or fails.",315,212,&lv_font_montserrat_14,0xa4bac8);
 auto*custom=p4SoundContent[1];
 p4Label(custom,"Rule slot",10,2,&lv_font_montserrat_14,0xeaf3f8);p4SoundSlot=p4SoundDropdown(custom,10,24,136,"1\n2\n3\n4");lv_obj_add_event_cb(p4SoundSlot,p4SoundSlotChanged,LV_EVENT_VALUE_CHANGED,nullptr);
 p4Label(custom,"Measurement",170,2,&lv_font_montserrat_14,0xeaf3f8);
 p4SoundSensor=p4SoundDropdown(custom,170,24,290,"Coolant\nEngine oil\nBattery\nFuel rail\nBoost / MAP\nLow-side fuel\nIntake air\nEngine RPM\nVehicle speed");lv_obj_add_event_cb(p4SoundSensor,p4SoundSensorChanged,LV_EVENT_VALUE_CHANGED,nullptr);
 p4SoundDirection=p4SoundDropdown(custom,490,24,200,"Above\nBelow");
 p4SoundRuleEnabled=p4SoundSwitch(custom,"Enabled",490,87);
 p4Label(custom,"Threshold (displayed units)",10,88,&lv_font_montserrat_14,0xeaf3f8);p4SoundThreshold=p4SoundNumber(custom,10,111);
 p4Label(custom,"Reset margin (displayed units)",250,88,&lv_font_montserrat_14,0xeaf3f8);p4SoundHysteresis=p4SoundNumber(custom,250,111);
 p4Label(custom,"Trigger delay",490,143,&lv_font_montserrat_14,0xeaf3f8);p4SoundDebounce=p4SoundDropdown(custom,490,168,330,P4SoundDelayOptions);
 p4SoundRange=p4Label(custom,"",10,219,&lv_font_montserrat_14,0xa4bac8);lv_obj_set_width(p4SoundRange,910);
 p4SoundRuleLoad();
 auto*alerts=p4SoundContent[2];
 for(uint8_t i=0;i<4;i++){p4SoundActiveText[i]=p4Label(alerts,"",12,i*76+5,&lv_font_montserrat_14,0xeaf3f8);lv_obj_set_width(p4SoundActiveText[i],680);p4SoundAck[i]=p4SoundAction(alerts,"Acknowledge",710,i*76+8,200,p4SoundAcknowledge,(void*)(uintptr_t)i);}
 p4SoundMessage=p4Label(p4SoundModal,"",24,429,&lv_font_montserrat_14,0xe0bf87);lv_obj_set_width(p4SoundMessage,926);
 p4AudibleRefresh();
}
static void p4AudibleBuild(){
 p4SoundButton=p4SoundAction(lv_scr_act(),"Sound / custom alerts",617,78,381,p4SoundOpen);
 p4SoundButtonText=lv_obj_get_child(p4SoundButton,0);lv_obj_set_style_border_width(p4SoundButton,1,0);p4AlertShow(p4SoundButton,false);
}
