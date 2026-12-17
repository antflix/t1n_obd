#pragma once
#include "audible_bridge.h"
// Alerts and sound (Alerts page button, More -> Alert rules and sound). LVGL task only.
//
// One screen, no tabs and no separate Save: every control applies when tapped.
//   Sound (left): alert sounds on/off, custom alert sound on/off, volume, and
//   the custom tone; tapping a tone chooses it and plays it.
//   Custom alerts (right): the four rules, each with its own ON/OFF, what it
//   watches and its live state, an edit button and Silence while sounding.
// The rule editor is its own screen with Cancel and Save, locked while moving.
//
// Changes are sent as whole settings with the current revision. One request
// is in flight at a time; later taps update the wanted settings and are sent
// when the previous request has been answered (p4SoundPump).

static lv_obj_t *p4SoundButton,*p4SoundButtonText,*p4SoundOverlay;
static lv_obj_t *p4SoundMessage,*p4SoundLock,*p4SoundEnabled,*p4SoundCustom,*p4SoundVolumeValue,*p4SoundTone[(int)audible::Tone::Count];
static lv_obj_t *p4SoundRow[audible::CustomCount],*p4SoundRowTitle[audible::CustomCount],*p4SoundRowState[audible::CustomCount],
  *p4SoundRowOn[audible::CustomCount],*p4SoundRowEdit[audible::CustomCount],*p4SoundRowAck[audible::CustomCount];
// Rule editor.
static lv_obj_t *p4RuleEditor,*p4RuleSummary,*p4RuleSensor[(int)audible::Sensor::Count],*p4RuleDir[2],*p4RuleThreshold,*p4RuleMargin,
  *p4RuleDelay[4],*p4RuleRange,*p4RuleOn,*p4RuleSave;
static audible::CustomRule p4RuleDraft;
static uint8_t p4RuleSlot=0;
// Wanted settings and the request in flight.
static audible::View p4SoundView;
static audible::Settings p4SoundWant;
static bool p4SoundDirty=false,p4SoundInflight=false,p4SoundPreviewWanted=false,p4SoundInflightPreview=false;
static audible::Tone p4SoundPreviewTone=audible::Tone::Count;
static uint32_t p4SoundInflightResponse=0,p4SoundInflightRevision=0;
static char p4SoundNote[128];
static bool p4SoundNoteBad=false;
static uint32_t p4SoundNoteUntil=0;

// Rule numbers are edited with steppers, in the units shown (audible::Sensors).
static constexpr double P4SoundSteps[]={1,1,0.1,100,0.5,1,1,50,1};
static_assert(sizeof(P4SoundSteps)/sizeof(*P4SoundSteps)==(size_t)audible::Sensor::Count,"Step every sensor");
static const char *const P4SoundSensorNames[]={"Coolant","Engine oil","Battery","Fuel rail","Boost","Low-side fuel","Intake air","Engine RPM","Speed"};
// A sensible starting rule for each measurement: direction, threshold.
struct P4RuleDefault { audible::Direction direction; double threshold; };
static constexpr P4RuleDefault P4SoundDefaults[]={
  {audible::Direction::Above,220},{audible::Direction::Above,250},{audible::Direction::Below,12},
  {audible::Direction::Above,23000},{audible::Direction::Above,30},{audible::Direction::Below,30},
  {audible::Direction::Above,150},{audible::Direction::Above,4000},{audible::Direction::Above,75}};
static constexpr uint32_t P4SoundDelays[]={2000,5000,10000,30000};

static const char *p4SoundUnit(audible::Sensor s) {
  const char *u=audible::Sensors[(uint8_t)s].unit;return !strcmp(u,"F")?"°F":u;
}
static void p4SoundNumber(char *out,size_t n,double v) {
  if(fabs(v-round(v))<1e-6)snprintf(out,n,"%.0f",v);else snprintf(out,n,"%.1f",v);
}
// "Coolant above 230 °F"
static void p4SoundRuleText(const audible::CustomRule &r,char *out,size_t n) {
  char v[24];p4SoundNumber(v,sizeof(v),r.threshold);
  snprintf(out,n,"%s %s %s %s",P4SoundSensorNames[(uint8_t)r.sensor],r.direction==audible::Direction::Above?"above":"below",v,p4SoundUnit(r.sensor));
}
static void p4SoundSay(const char *text,bool bad=false) {
  snprintf(p4SoundNote,sizeof(p4SoundNote),"%s",text);p4SoundNoteBad=bad;p4SoundNoteUntil=millis()+(bad?8000:3000);
}

// ---- Requests ------------------------------------------------------------------
static void p4SoundPump() {
  const audible::View v=audibleRead();
  if(p4SoundInflight&&v.response!=p4SoundInflightResponse){
    p4SoundInflight=false;
    if(p4SoundInflightPreview){
      if(!strncmp(v.message,"Test Sound unavailable",22))p4SoundSay(v.message,true);
    } else if(v.revision==p4SoundInflightRevision){
      // Not applied: show why and drop back to what the scanner has.
      p4SoundSay(v.message,true);p4SoundDirty=false;
    } else if(!p4SoundDirty&&!p4SoundNoteBad)p4SoundSay("Saved.");
  }
  if(!p4SoundInflight&&p4SoundDirty){
    audible::Request r;r.command=audible::Command::Save;r.settings=p4SoundWant;r.revision=v.revision;
    if(audibleEnqueue(r)){p4SoundInflight=true;p4SoundInflightPreview=false;p4SoundInflightResponse=v.response;p4SoundInflightRevision=v.revision;p4SoundDirty=false;}
  } else if(!p4SoundInflight&&p4SoundPreviewWanted){
    audible::Request r;r.command=audible::Command::Preview;r.tone=p4SoundPreviewTone;
    if(audibleEnqueue(r)){p4SoundInflight=true;p4SoundInflightPreview=true;p4SoundInflightResponse=v.response;p4SoundPreviewWanted=false;}
  }
  if(!p4SoundInflight&&!p4SoundDirty)p4SoundWant=v.settings;
  p4SoundView=v;
}
static void p4SoundRefreshScreen();
static void p4SoundApply() { p4SoundDirty=true;p4SoundNoteBad=false;p4SoundNote[0]=0;p4SoundPump();p4SoundRefreshScreen(); }

// ---- Sound controls ------------------------------------------------------------
static void p4SoundToggleEnabled(lv_event_t *) {
  if(p4Swiping())return;
  if(!p4SoundWant.enabled&&p4SoundView.hardware!=audible::HardwareStatus::Ready){p4SoundSay("The speaker is not ready, so sounds cannot be turned on.",true);p4SoundRefreshScreen();return;}
  p4SoundWant.enabled=!p4SoundWant.enabled;p4SoundApply();
}
static void p4SoundToggleCustom(lv_event_t *) {
  if(p4Swiping())return;
  p4SoundWant.customMute=!p4SoundWant.customMute;p4SoundApply();
}
static void p4SoundVolumeStep(lv_event_t *e) {
  if(p4Swiping())return;
  int next=int(p4SoundWant.volume)+(int)(intptr_t)lv_event_get_user_data(e);
  if(next<0)next=0;if(next>audible::MaxVolume)next=audible::MaxVolume;
  if(next==p4SoundWant.volume)return;
  p4SoundWant.volume=uint8_t(next);p4SoundApply();
}
static void p4SoundToneClicked(lv_event_t *e) {
  if(p4Swiping())return;
  const int t=(int)(intptr_t)lv_event_get_user_data(e);
  if(t<0||t>=(int)audible::Tone::Count)return;
  if(p4SoundWant.tone!=audible::Tone(t)){p4SoundWant.tone=audible::Tone(t);p4SoundApply();}
  p4SoundPreviewTone=audible::Tone(t);p4SoundPreviewWanted=true;p4SoundPump();p4SoundRefreshScreen();
}

// ---- Custom alert rows ---------------------------------------------------------
static void p4SoundRuleToggle(lv_event_t *e) {
  if(p4Swiping())return;
  const int i=(int)(intptr_t)lv_event_get_user_data(e);if(i<0||i>=audible::CustomCount)return;
  p4SoundWant.rules[i].enabled=!p4SoundWant.rules[i].enabled;p4SoundApply();
}
static void p4SoundRuleAck(lv_event_t *e) {
  if(p4Swiping())return;
  const int i=(int)(intptr_t)lv_event_get_user_data(e);if(i<0||i>=audible::CustomCount)return;
  const auto &s=p4SoundView.custom[i];if(!s.active||s.acknowledged)return;
  audible::Request r;r.command=audible::Command::Acknowledge;r.rule=uint8_t(i);r.generation=s.generation;
  if(!audibleEnqueue(r))p4SoundSay("Busy; tap Silence again.",true);
}

// ---- Rule editor ---------------------------------------------------------------
static void p4RuleRefresh() {
  if(!p4RuleEditor)return;
  const P4Palette &pal=p4Pal();
  const auto &r=p4RuleDraft;const auto &info=audible::Sensors[(uint8_t)r.sensor];
  for(int s=0;s<(int)audible::Sensor::Count;s++)p4Check(p4RuleSensor[s],s==(int)r.sensor);
  for(int d=0;d<2;d++)p4Check(p4RuleDir[d],d==(int)r.direction);
  for(int d=0;d<4;d++)p4Check(p4RuleDelay[d],P4SoundDelays[d]==r.debounceMs);
  char text[160],v[24],m[24],back[24];
  p4SoundNumber(v,sizeof(v),r.threshold);snprintf(text,sizeof(text),"%s %s",v,p4SoundUnit(r.sensor));p4SetText(p4RuleThreshold,text);
  p4SoundNumber(m,sizeof(m),r.hysteresis);snprintf(text,sizeof(text),"%s %s",m,p4SoundUnit(r.sensor));p4SetText(p4RuleMargin,text);
  const bool above=r.direction==audible::Direction::Above;
  p4SoundNumber(back,sizeof(back),above?r.threshold-r.hysteresis:r.threshold+r.hysteresis);
  snprintf(text,sizeof(text),"Alert when %s goes %s %s %s for %lu seconds. It clears when back %s %s %s.",
    info.label,above?"above":"below",v,p4SoundUnit(r.sensor),(unsigned long)(r.debounceMs/1000),above?"below":"above",back,p4SoundUnit(r.sensor));
  p4SetText(p4RuleSummary,text);
  char lo[24],hi[24];p4SoundNumber(lo,sizeof(lo),info.min);p4SoundNumber(hi,sizeof(hi),info.max);
  const bool valid=audible::validRule(r);
  if(valid)snprintf(text,sizeof(text),"%s can be set from %s to %s %s.",info.label,lo,hi,p4SoundUnit(r.sensor));
  else snprintf(text,sizeof(text),"The clear point must stay within %s to %s %s: lower the threshold or the recovery.",lo,hi,p4SoundUnit(r.sensor));
  p4SetText(p4RuleRange,text);p4Tint(p4RuleRange,valid?pal.muted:pal.bad);
  p4SetText(lv_obj_get_child(p4RuleOn,0),r.enabled?"Alert: ON":"Alert: OFF");p4Check(p4RuleOn,r.enabled);
  const bool locked=p4Driving();
  p4Enable(p4RuleSave,valid&&!locked);
  p4SetText(lv_obj_get_child(p4RuleSave,0),locked?"Stop to save":LV_SYMBOL_OK "  Save");
}
static void p4RuleClose(lv_event_t *) {
  if(!p4RuleEditor)return;
  lv_obj_del(p4RuleEditor);p4RuleEditor=nullptr;
}
static void p4RuleSaveClicked(lv_event_t *) {
  if(!p4RuleEditor||p4Swiping())return;
  if(p4Driving()){p4ShowToast("Stop the vehicle to save alert changes");return;}
  if(!audible::validRule(p4RuleDraft))return;
  p4SoundWant.rules[p4RuleSlot]=p4RuleDraft;p4RuleClose(nullptr);p4SoundApply();
}
static void p4RuleSensorClicked(lv_event_t *e) {
  if(p4Swiping())return;
  const int s=(int)(intptr_t)lv_event_get_user_data(e);if(s<0||s>=(int)audible::Sensor::Count||s==(int)p4RuleDraft.sensor)return;
  p4RuleDraft.sensor=audible::Sensor(s);p4RuleDraft.direction=P4SoundDefaults[s].direction;
  p4RuleDraft.threshold=P4SoundDefaults[s].threshold;p4RuleDraft.hysteresis=audible::Sensors[s].hysteresis;
  p4RuleRefresh();
}
static void p4RuleDirClicked(lv_event_t *e) {
  if(p4Swiping())return;
  p4RuleDraft.direction=audible::Direction((int)(intptr_t)lv_event_get_user_data(e));p4RuleRefresh();
}
static void p4RuleDelayClicked(lv_event_t *e) {
  if(p4Swiping())return;
  p4RuleDraft.debounceMs=P4SoundDelays[(int)(intptr_t)lv_event_get_user_data(e)];p4RuleRefresh();
}
static void p4RuleOnClicked(lv_event_t *) { if(!p4Swiping()){p4RuleDraft.enabled=!p4RuleDraft.enabled;p4RuleRefresh();} }
// user data: +1/-1 threshold, +2/-2 recovery. Tap steps once; holding repeats.
static void p4RuleStep(lv_event_t *e) {
  const intptr_t code=(intptr_t)lv_event_get_user_data(e);
  const auto &info=audible::Sensors[(uint8_t)p4RuleDraft.sensor];const double step=P4SoundSteps[(uint8_t)p4RuleDraft.sensor];
  double &value=(code==1||code==-1)?p4RuleDraft.threshold:p4RuleDraft.hysteresis;
  // Snap to the step, then to 3 decimals so 31.7 is the same double the web form sends.
  double next=round(round((value+(code>0?step:-step))/step)*step*1000.0)/1000.0;
  if(code==1||code==-1){if(next<info.min)next=info.min;if(next>info.max)next=info.max;}
  else {const double most=(info.max-info.min)/2;if(next<step)next=step;if(next>most)next=most;}
  value=next;p4RuleRefresh();
}
static lv_obj_t *p4RuleStepper(lv_obj_t *parent,const char *title,int x,int y,int code) {
  p4Text(parent,title,x,y,&lv_font_montserrat_14,&p4StyleMuted);
  for(int sign:{-1,1}){
    lv_obj_t *b=p4Button(parent,sign<0?LV_SYMBOL_MINUS:LV_SYMBOL_PLUS,sign<0?x:x+388,y+22,72,56,nullptr);
    for(auto ev:{LV_EVENT_SHORT_CLICKED,LV_EVENT_LONG_PRESSED,LV_EVENT_LONG_PRESSED_REPEAT})lv_obj_add_event_cb(b,p4RuleStep,ev,(void*)(intptr_t)(sign*code));
  }
  lv_obj_t *value=p4Text(parent,"",x+80,y+34,&lv_font_montserrat_28);
  lv_obj_set_width(value,300);lv_obj_set_style_text_align(value,LV_TEXT_ALIGN_CENTER,0);
  return value;
}
static void p4RuleOpen(lv_event_t *e) {
  if(!p4SoundOverlay||p4RuleEditor||p4Swiping())return;
  const int slot=(int)(intptr_t)lv_event_get_user_data(e);if(slot<0||slot>=audible::CustomCount)return;
  if(p4Driving()){p4ShowToast("Stop the vehicle to edit alerts");return;}
  p4RuleSlot=uint8_t(slot);p4RuleDraft=p4SoundWant.rules[slot];
  // Opening an alert that is off is almost always to use it.
  if(!p4RuleDraft.enabled)p4RuleDraft.enabled=true;
  p4RuleEditor=p4Card(p4SoundOverlay,0,0,1024,600,&p4StyleScreen);
  lv_obj_add_flag(p4RuleEditor,LV_OBJ_FLAG_CLICKABLE);lv_obj_set_style_border_width(p4RuleEditor,0,0);
  char title[40];snprintf(title,sizeof(title),"Custom alert %d",slot+1);
  p4Text(p4RuleEditor,title,24,16,&lv_font_montserrat_28);
  p4Button(p4RuleEditor,LV_SYMBOL_CLOSE "  Cancel",852,8,152,52,p4RuleClose);
  p4RuleSummary=p4Text(p4RuleEditor,"",24,66,&lv_font_montserrat_20);
  lv_obj_set_width(p4RuleSummary,976);lv_label_set_long_mode(p4RuleSummary,LV_LABEL_LONG_WRAP);
  p4Text(p4RuleEditor,"WATCH",24,128,&lv_font_montserrat_14,&p4StyleMuted);
  for(int s=0;s<(int)audible::Sensor::Count;s++)
    p4RuleSensor[s]=p4Button(p4RuleEditor,P4SoundSensorNames[s],24+(s%3)*162,150+(s/3)*58,154,50,p4RuleSensorClicked,(void*)(intptr_t)s);
  p4Text(p4RuleEditor,"ALERT WHEN IT GOES",24,330,&lv_font_montserrat_14,&p4StyleMuted);
  p4RuleDir[0]=p4Button(p4RuleEditor,LV_SYMBOL_UP "  Above",24,352,235,56,p4RuleDirClicked,(void*)0);
  p4RuleDir[1]=p4Button(p4RuleEditor,LV_SYMBOL_DOWN "  Below",267,352,235,56,p4RuleDirClicked,(void*)1);
  p4RuleThreshold=p4RuleStepper(p4RuleEditor,"THRESHOLD",540,128,1);
  p4RuleMargin=p4RuleStepper(p4RuleEditor,"CLEARS AFTER RECOVERING BY",540,228,2);
  p4Text(p4RuleEditor,"FOR AT LEAST",540,330,&lv_font_montserrat_14,&p4StyleMuted);
  static const char *const delays[4]={"2 s","5 s","10 s","30 s"};
  for(int d=0;d<4;d++)p4RuleDelay[d]=p4Button(p4RuleEditor,delays[d],540+d*117,352,109,56,p4RuleDelayClicked,(void*)(intptr_t)d);
  p4RuleRange=p4Text(p4RuleEditor,"",24,436,&lv_font_montserrat_20,&p4StyleMuted);
  lv_obj_set_width(p4RuleRange,976);lv_label_set_long_mode(p4RuleRange,LV_LABEL_LONG_WRAP);
  p4RuleOn=p4Button(p4RuleEditor,"",24,516,240,68,p4RuleOnClicked);
  p4RuleSave=p4Button(p4RuleEditor,"",664,516,336,68,p4RuleSaveClicked);
  lv_obj_set_style_bg_color(p4RuleSave,lv_color_hex(p4Pal().select),0);
  p4RuleRefresh();
}

// ---- Screen --------------------------------------------------------------------
static void p4SoundRefreshScreen() {
  if(!p4SoundOverlay)return;
  const P4Palette &pal=p4Pal();
  const audible::Settings &w=p4SoundWant;const audible::View &v=p4SoundView;
  const bool ready=v.hardware==audible::HardwareStatus::Ready;
  p4SetText(lv_obj_get_child(p4SoundEnabled,0),w.enabled?"ON":"OFF");p4Check(p4SoundEnabled,w.enabled);
  p4SetText(lv_obj_get_child(p4SoundCustom,0),!w.customMute?"ON":"OFF");p4Check(p4SoundCustom,!w.customMute);
  char text[160];
  snprintf(text,sizeof(text),"%u%%",unsigned(w.volume));p4SetText(p4SoundVolumeValue,text);
  for(int t=0;t<(int)audible::Tone::Count;t++)p4Check(p4SoundTone[t],w.tone==audible::Tone(t));
  for(int i=0;i<audible::CustomCount;i++){
    const auto &r=w.rules[i];const auto &s=v.custom[i];const auto &info=audible::Sensors[(uint8_t)r.sensor];
    p4SoundRuleText(r,text,sizeof(text));p4SetText(p4SoundRowTitle[i],text);p4Tint(p4SoundRowTitle[i],r.enabled?pal.text:pal.muted);
    char now[32]="";if(s.sampleMs){p4SoundNumber(now,sizeof(now),s.value);strncat(now," ",sizeof(now)-strlen(now)-1);strncat(now,p4SoundUnit(r.sensor),sizeof(now)-strlen(now)-1);}
    uint32_t tint=pal.muted;
    if(!r.enabled)snprintf(text,sizeof(text),"Off  -  tap ON to use it");
    else if(s.active){snprintf(text,sizeof(text),"%s  -  %s",s.acknowledged?"ALERT, silenced":"ALERT",now[0]?now:info.label);tint=pal.bad;}
    else if(s.fresh&&now[0]){snprintf(text,sizeof(text),"Watching  -  now %s",now);tint=pal.ok;}
    else snprintf(text,sizeof(text),"On  -  waiting for a %s reading",info.label);
    p4SetText(p4SoundRowState[i],text);p4Tint(p4SoundRowState[i],tint);
    p4SetText(lv_obj_get_child(p4SoundRowOn[i],0),r.enabled?"ON":"OFF");p4Check(p4SoundRowOn[i],r.enabled);
    const bool ack=s.active&&!s.acknowledged;
    p4Show(p4SoundRowAck[i],ack);p4Show(p4SoundRowEdit[i],!ack);
    lv_obj_set_width(p4SoundRowTitle[i],ack?164:290);lv_obj_set_width(p4SoundRowState[i],ack?164:290);
    lv_obj_set_style_border_color(p4SoundRow[i],lv_color_hex(s.active?pal.bad:pal.border),0);
  }
  // Message: what just happened, else why sound may be quiet.
  uint32_t tint=pal.muted;
  if(p4SoundNote[0]&&int32_t(p4SoundNoteUntil-millis())<=0){p4SoundNote[0]=0;p4SoundNoteBad=false;}
  if(p4SoundNote[0]){snprintf(text,sizeof(text),"%s",p4SoundNote);tint=p4SoundNoteBad?pal.bad:pal.ok;}
  else if(p4SoundInflight||p4SoundDirty)snprintf(text,sizeof(text),"Saving...");
  else if(!ready)snprintf(text,sizeof(text),"Speaker unavailable. Warnings still show on screen.");
  else if(!w.enabled)snprintf(text,sizeof(text),"Alert sounds are OFF: nothing will sound, not even critical alerts.");
  else if(w.customMute)snprintf(text,sizeof(text),"Custom alert sound is OFF: only the critical siren will sound.");
  else if(v.saveFailed){snprintf(text,sizeof(text),"Saving to memory failed; tap a setting again to retry.");tint=pal.bad;}
  else snprintf(text,sizeof(text),"Changes save as you tap them.");
  if(!p4SoundNote[0]&&(!w.enabled||w.customMute))tint=pal.warn;
  p4SetText(p4SoundMessage,text);p4Tint(p4SoundMessage,tint);
  p4Show(p4SoundLock,p4Driving());p4Tint(p4SoundLock,pal.warn);
  p4RuleRefresh();
}
static void p4AudibleRefresh() {
  p4SoundPump();
  if(p4SoundButton){
    unsigned on=0,active=0;for(int i=0;i<audible::CustomCount;i++){on+=p4SoundView.settings.rules[i].enabled;active+=p4SoundView.custom[i].active;}
    const auto &s=p4SoundView.settings;
    char text[120];
    snprintf(text,sizeof(text),LV_SYMBOL_BELL "  Alerts and sound   -   %u of 4 custom alerts on   -   %s",on,
      p4SoundView.hardware!=audible::HardwareStatus::Ready?"speaker off":!s.enabled?"sound OFF":s.customMute?"custom sound off":"sound on");
    p4SetText(p4SoundButtonText,text);
    lv_obj_set_style_border_color(p4SoundButton,lv_color_hex(active?0xff856f:0x293e55),0);
  }
  p4SoundRefreshScreen();
}
static void p4SoundClose(lv_event_t *) {
  if(!p4SoundOverlay)return;
  lv_obj_del(p4SoundOverlay);p4SoundOverlay=nullptr;p4RuleEditor=nullptr;
}
static void p4SoundOpen(lv_event_t *) {
  if(p4SoundOverlay)return;
  p4SoundDirty=p4SoundPreviewWanted=false;p4SoundNote[0]=0;p4SoundNoteBad=false;
  p4SoundView=audibleRead();if(!p4SoundInflight)p4SoundWant=p4SoundView.settings;
  p4SoundOverlay=p4Card(lv_scr_act(),0,0,1024,600,&p4StyleScreen);
  lv_obj_add_flag(p4SoundOverlay,LV_OBJ_FLAG_CLICKABLE);lv_obj_set_style_border_width(p4SoundOverlay,0,0);
  p4Text(p4SoundOverlay,"Alerts and sound",24,16,&lv_font_montserrat_28);
  p4Button(p4SoundOverlay,LV_SYMBOL_CLOSE "  Close",864,8,140,52,p4SoundClose);
  p4SoundLock=p4Text(p4SoundOverlay,"Editing alerts is locked while moving",330,22,&lv_font_montserrat_20);
  lv_obj_add_flag(p4SoundLock,LV_OBJ_FLAG_HIDDEN);
  // Sound.
  lv_obj_t *sound=p4Card(p4SoundOverlay,24,72,470,448);
  p4Text(sound,"SOUND",18,14,&lv_font_montserrat_14,&p4StyleMuted);
  p4Text(sound,"Alert sounds",18,50,&lv_font_montserrat_20);
  lv_obj_t *n=p4Text(sound,"OFF silences every alert, even critical ones. Warnings still show.",18,78,&lv_font_montserrat_14,&p4StyleMuted);
  lv_obj_set_width(n,290);lv_label_set_long_mode(n,LV_LABEL_LONG_WRAP);
  p4SoundEnabled=p4Button(sound,"",330,40,122,56,p4SoundToggleEnabled);
  p4Text(sound,"Custom alert sound",18,136,&lv_font_montserrat_20);
  n=p4Text(sound,"The speaker button in the top bar flips this.",18,164,&lv_font_montserrat_14,&p4StyleMuted);
  lv_obj_set_width(n,290);lv_label_set_long_mode(n,LV_LABEL_LONG_WRAP);
  p4SoundCustom=p4Button(sound,"",330,126,122,56,p4SoundToggleCustom);
  p4Text(sound,"VOLUME",18,206,&lv_font_montserrat_14,&p4StyleMuted);
  for(int sign:{-1,1}){
    lv_obj_t *b=p4Button(sound,sign<0?LV_SYMBOL_MINUS:LV_SYMBOL_PLUS,sign<0?18:380,228,72,56,p4SoundVolumeStep,(void*)(intptr_t)(sign*10));
    lv_obj_add_event_cb(b,p4SoundVolumeStep,LV_EVENT_LONG_PRESSED_REPEAT,(void*)(intptr_t)(sign*10));
  }
  p4SoundVolumeValue=p4Text(sound,"",0,0,&lv_font_montserrat_28);lv_obj_align(p4SoundVolumeValue,LV_ALIGN_TOP_MID,0,240);
  p4Text(sound,"CUSTOM ALERT TONE  -  TAP ONE TO HEAR IT",18,302,&lv_font_montserrat_14,&p4StyleMuted);
  for(int t=0;t<(int)audible::Tone::Count;t++){
    char label[32];snprintf(label,sizeof(label),LV_SYMBOL_PLAY "  %s",audible::ToneNames[t]);
    p4SoundTone[t]=p4Button(sound,label,18+(t%2)*221,324+(t/2)*60,213,52,p4SoundToneClicked,(void*)(intptr_t)t);
  }
  // Custom alerts.
  lv_obj_t *custom=p4Card(p4SoundOverlay,510,72,490,448);
  p4Text(custom,"CUSTOM ALERTS",18,14,&lv_font_montserrat_14,&p4StyleMuted);
  for(int i=0;i<audible::CustomCount;i++){
    lv_obj_t *row=p4SoundRow[i]=p4Card(custom,12,40+i*92,466,84,&p4StyleRaised);
    p4SoundRowTitle[i]=p4Text(row,"",14,10,&lv_font_montserrat_20);
    lv_obj_set_width(p4SoundRowTitle[i],290);lv_label_set_long_mode(p4SoundRowTitle[i],LV_LABEL_LONG_DOT);
    p4SoundRowState[i]=p4Text(row,"",14,48,&lv_font_montserrat_14);
    lv_obj_set_width(p4SoundRowState[i],290);lv_label_set_long_mode(p4SoundRowState[i],LV_LABEL_LONG_DOT);
    p4SoundRowOn[i]=p4Button(row,"",314,14,72,54,p4SoundRuleToggle,(void*)(intptr_t)i);
    p4SoundRowEdit[i]=p4Button(row,LV_SYMBOL_EDIT,394,14,58,54,p4RuleOpen,(void*)(intptr_t)i);
    p4SoundRowAck[i]=p4Button(row,LV_SYMBOL_MUTE " Silence",186,14,120,54,p4SoundRuleAck,(void*)(intptr_t)i,&lv_font_montserrat_14);
    lv_obj_add_flag(p4SoundRowAck[i],LV_OBJ_FLAG_HIDDEN);
  }
  n=p4Text(custom,"Coolant, oil and charging alerts are built in and always on; see the Alerts page.",18,412,&lv_font_montserrat_14,&p4StyleMuted);
  lv_obj_set_width(n,454);lv_label_set_long_mode(n,LV_LABEL_LONG_DOT);
  p4SoundMessage=p4Text(p4SoundOverlay,"",24,540,&lv_font_montserrat_20);
  lv_obj_set_width(p4SoundMessage,976);lv_label_set_long_mode(p4SoundMessage,LV_LABEL_LONG_DOT);
  p4AudibleRefresh();
}
static void p4AudibleBuild(lv_obj_t *parent) {
  p4SoundButton=p4Button(parent,"",0,394,992,54,p4SoundOpen);
  p4SoundButtonText=lv_obj_get_child(p4SoundButton,0);
}
