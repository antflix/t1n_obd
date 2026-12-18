#pragma once
// Touchscreen: the start-up check overlay and the Wheels sensor tab. Display
// task only; both read P4VehicleView copies published by the diagnostic task.
// Included after the critical-alert takeover, which has the screen first.
static bool p4ModalOpen();

// ---------------------------------------------------------------------------
// Value text in the dashboard's units (psi, mph).
static void p4StartupDetail(uint8_t c,const startup::Item &i,char *out,size_t n) {
  using namespace startup;
  const float psi=14.5038f;
  if(i.state==State::Waiting){snprintf(out,n,"Checking...");return;}
  if(i.state==State::Skipped){snprintf(out,n,i.note==Moved?"Not checked: the van moved before idling":"Not checked: no reading");return;}
  switch(c){
    case Idle: snprintf(out,n,"%.0f rpm  /  target %.0f rpm",i.value,i.reference); break;
    case Rail: snprintf(out,n,"%.0f psi  /  target %.0f psi",i.value*psi,i.reference*psi); break;
    case BoostSensor: snprintf(out,n,"%.1f psi  /  barometer %.1f psi",i.value*psi/1000,i.reference*psi/1000); break;
    case Air: snprintf(out,n,"%.0f kg/h  /  target %.0f kg/h",i.value,i.reference); break;
    case FuelSupply: snprintf(out,n,"%.1f psi  /  ECU minimum %.1f psi",i.value*psi,i.reference*psi); break;
    case Charging: snprintf(out,n,"%.1f V%s",i.value,i.note==LowSide?"  /  low":i.note==HighSide?"  /  high":""); break;
    case SensorSupply: snprintf(out,n,"%.2f V  /  should be 5.00 V",i.value); break;
    case Transmission: snprintf(out,n,i.note==Limp?"Limp mode active":"Answering, not in limp mode"); break;
    case Faults: {
      const int count=int(i.value);
      if(i.note==Unread)snprintf(out,n,"%d new code%s since the last start",count,count==1?"":"s");
      else if(i.note==ActiveCodes)snprintf(out,n,"%d code%s, at least one active",count,count==1?"":"s");
      else if(i.note==StoredCodes)snprintf(out,n,"%d stored code%s, none active",count,count==1?"":"s");
      else snprintf(out,n,"No fault codes");
      break;
    }
    default: out[0]=0;
  }
}
static uint32_t p4StartupColor(startup::State s) {
  const P4Palette &p=p4Pal();
  return s==startup::State::Pass?p.ok:s==startup::State::Warn?p.warn:s==startup::State::Fail?p.bad:p.dim;
}
static const char *p4StartupIcon(startup::State s) {
  return s==startup::State::Pass?LV_SYMBOL_OK:s==startup::State::Warn?LV_SYMBOL_WARNING:s==startup::State::Fail?LV_SYMBOL_CLOSE:
    s==startup::State::Skipped?LV_SYMBOL_MINUS:LV_SYMBOL_REFRESH;
}

// ---------------------------------------------------------------------------
// Start-up check overlay. Opens on its own after each engine start; a clean or
// amber result closes itself after a short countdown, a failure stays until
// closed. Driving off closes it (a failure is then repeated as a toast).
static constexpr uint32_t P4_STARTUP_COUNTDOWN=8000;
static lv_obj_t *p4Startup,*p4StartupTitle,*p4StartupClock,*p4StartupBar,*p4StartupDetails,*p4StartupClose;
static lv_obj_t *p4StartupRow[startup::Count],*p4StartupRowIcon[startup::Count],*p4StartupRowText[startup::Count];
static uint32_t p4StartupShown=0,p4StartupDismissed=0,p4StartupDoneAt=0;
static bool p4StartupExpanded=false;
static bool p4StartupOpen() { return p4Startup&&!lv_obj_has_flag(p4Startup,LV_OBJ_FLAG_HIDDEN); }
static void p4StartupHide() {
  if(!p4Startup)return;
  p4StartupDismissed=p4StartupShown;p4StartupExpanded=false;p4Show(p4Startup,false);
}
static void p4StartupCloseClicked(lv_event_t *) { p4StartupHide(); }
static void p4StartupRefresh();
static void p4StartupDetailsClicked(lv_event_t *) { p4StartupExpanded=!p4StartupExpanded; p4StartupRefresh(); }
// From the More page: the latest result, with values.
static void p4StartupOpenLatest(lv_event_t *) {
  const P4VehicleView v=p4ReadVehicle();
  if(!v.startup.active){p4ShowToast("No start-up check since the scanner powered up");return;}
  p4StartupShown=v.startup.generation;p4StartupExpanded=true;p4Show(p4Startup,true);p4StartupRefresh();
}
static void p4BuildStartup() {
  p4Startup=p4Card(lv_layer_top(),0,0,1024,600,&p4StyleScreen);
  lv_obj_set_style_border_width(p4Startup,4,0); lv_obj_add_flag(p4Startup,LV_OBJ_FLAG_CLICKABLE);
  p4Text(p4Startup,"START-UP CHECK",36,24,&lv_font_montserrat_20,&p4StyleMuted);
  p4StartupTitle=p4Text(p4Startup,"",36,52,&lv_font_montserrat_36);
  p4StartupClock=p4Text(p4Startup,"",0,0,&lv_font_montserrat_28,&p4StyleMuted); lv_obj_align(p4StartupClock,LV_ALIGN_TOP_RIGHT,-36,60);
  p4StartupBar=lv_bar_create(p4Startup); lv_obj_set_pos(p4StartupBar,36,108); lv_obj_set_size(p4StartupBar,944,6);
  lv_bar_set_range(p4StartupBar,0,1000);
  lv_obj_set_style_bg_color(p4StartupBar,lv_color_hex(p4Pal().raised),LV_PART_MAIN);
  for(uint8_t c=0;c<startup::Count;c++){
    const int col=c<5?0:1,row=c<5?c:c-5;
    lv_obj_t *r=p4Card(p4Startup,36+col*480,128+row*76,464,68,&p4StyleRaised);
    lv_obj_set_style_border_width(r,0,0);
    p4StartupRow[c]=r;
    p4StartupRowIcon[c]=p4Text(r,LV_SYMBOL_REFRESH,14,0,&lv_font_montserrat_28); lv_obj_align(p4StartupRowIcon[c],LV_ALIGN_LEFT_MID,14,0);
    p4Text(r,startup::checkTitle(c),62,8,&lv_font_montserrat_20);
    p4StartupRowText[c]=p4Text(r,"",62,38,&lv_font_montserrat_14,&p4StyleMuted);
  }
  p4StartupDetails=p4Button(p4Startup,"Details",36,520,300,64,p4StartupDetailsClicked);
  p4StartupClose=p4Button(p4Startup,"Close",680,520,300,64,p4StartupCloseClicked);
  lv_obj_add_flag(p4Startup,LV_OBJ_FLAG_HIDDEN);
}
static void p4StartupRefresh() {
  if(!p4Startup)return;
  const P4VehicleView v=p4ReadVehicle();const P4StartupView &s=v.startup;
  const uint32_t now=millis();
  // A new start opens the check once, unless it was opened late (scanner just
  // started) or a critical alert has the screen.
  if(s.active&&s.generation!=p4StartupShown&&s.elapsedMs<60000){
    p4StartupShown=s.generation;p4StartupExpanded=false;p4StartupDoneAt=0;
    if(!p4Driving())p4Show(p4Startup,true);
  }
  if(!p4StartupOpen())return;
  const bool takeover=p4Takeover&&!lv_obj_has_flag(p4Takeover,LV_OBJ_FLAG_HIDDEN);
  if(takeover){p4Show(p4Startup,false);return;}
  const P4Palette &p=p4Pal();
  if(s.finished&&!p4StartupDoneAt)p4StartupDoneAt=now?now:1;
  // Driving off: get out of the way. A problem is repeated once as a toast.
  if(p4Driving()){
    if(s.finished&&s.overall==startup::State::Fail)p4ShowToast(LV_SYMBOL_WARNING "  Start-up check found a problem: More");
    p4StartupHide();return;
  }
  const startup::State o=s.finished?s.overall:startup::State::Waiting;
  p4SetText(p4StartupTitle,o==startup::State::Pass?"All clear":o==startup::State::Warn?"Mostly good: check the amber item":
    o==startup::State::Fail?"Problem found":"Checking the van...");
  lv_obj_set_style_text_color(p4StartupTitle,lv_color_hex(o==startup::State::Waiting?p.text:p4StartupColor(o)),0);
  lv_obj_set_style_border_color(p4Startup,lv_color_hex(o==startup::State::Waiting?p.accent:p4StartupColor(o)),0);
  for(uint8_t c=0;c<startup::Count;c++){
    const startup::Item &i=s.item[c];
    p4SetText(p4StartupRowIcon[c],p4StartupIcon(i.state));p4Tint(p4StartupRowIcon[c],p4StartupColor(i.state));
    char text[64];
    const bool show=p4StartupExpanded||i.state==startup::State::Warn||i.state==startup::State::Fail||i.state==startup::State::Skipped;
    if(show)p4StartupDetail(c,i,text,sizeof(text));
    else snprintf(text,sizeof(text),"%s",i.state==startup::State::Pass?"OK":i.state==startup::State::Waiting?"Checking...":"");
    p4SetText(p4StartupRowText[c],text);
    p4Tint(p4StartupRowText[c],i.state==startup::State::Fail?p.bad:i.state==startup::State::Warn?p.warn:p.muted);
  }
  // The countdown runs only on a result without failures and while the
  // details are closed; tapping Details holds the screen.
  const bool counting=s.finished&&o!=startup::State::Fail&&!p4StartupExpanded;
  char clock[32]="";
  if(counting){
    const uint32_t gone=now-p4StartupDoneAt;
    if(gone>=P4_STARTUP_COUNTDOWN){p4StartupHide();return;}
    const uint32_t left=P4_STARTUP_COUNTDOWN-gone;
    snprintf(clock,sizeof(clock),"Continuing in %u s",unsigned((left+999)/1000));
    lv_bar_set_value(p4StartupBar,int32_t(left*1000/P4_STARTUP_COUNTDOWN),LV_ANIM_OFF);
  } else if(!s.finished) {
    snprintf(clock,sizeof(clock),"%u s",unsigned(s.elapsedMs/1000));
    lv_bar_set_value(p4StartupBar,int32_t(s.elapsedMs>=startup::TimeoutMs?1000:s.elapsedMs*1000/startup::TimeoutMs),LV_ANIM_OFF);
  } else lv_bar_set_value(p4StartupBar,0,LV_ANIM_OFF);
  p4SetText(p4StartupClock,clock);
  lv_obj_set_style_bg_color(p4StartupBar,lv_color_hex(counting?p4StartupColor(o):p.accent),LV_PART_INDICATOR);
  p4SetText(lv_obj_get_child(p4StartupDetails,0),p4StartupExpanded?"Fewer details":"Details");
  p4SetText(lv_obj_get_child(p4StartupClose,0),s.finished?"Close":"Hide");
}

#include "p4_tpms_page.h"
// ---------------------------------------------------------------------------
// Wheels tab on the Sensors page: an overhead view of the van, each wheel
// coloured by how far its speed is from the others, with each tire's
// pressure once its Bluetooth sensor is assigned.
static lv_obj_t *p4WheelPress[4],*p4WheelWhy[4],*p4WheelPanel,*p4WheelTyre[4],*p4WheelSpeed[4],*p4WheelShare[4],*p4WheelTitle,*p4WheelExplain,*p4WheelAvg[4],*p4WheelAvgNote,*p4WheelSource;
static void p4BuildWheels(lv_obj_t *page) {
  p4WheelPanel=p4Card(page,0,64,992,384);
  // Van body seen from above, front at the top.
  p4Text(p4WheelPanel,LV_SYMBOL_UP " FRONT",196,8,&lv_font_montserrat_14,&p4StyleMuted);
  lv_obj_t *body=p4Card(p4WheelPanel,175,32,120,330,&p4StyleRaised); lv_obj_set_style_radius(body,22,0);
  lv_obj_t *glass=p4Card(body,14,52,92,34,&p4StyleCard); lv_obj_set_style_radius(glass,8,0);
  static const int tx[4]={151,279,151,279},ty[4]={66,66,250,250};
  static const char *const name[4]={"FRONT LEFT","FRONT RIGHT","REAR LEFT","REAR RIGHT"};
  for(int w=0;w<4;w++){
    p4WheelTyre[w]=p4Card(p4WheelPanel,tx[w],ty[w],40,86); lv_obj_set_style_radius(p4WheelTyre[w],8,0); lv_obj_set_style_border_width(p4WheelTyre[w],0,0);
    const bool left=w==0||w==2;const int x=left?8:340,y=ty[w]-8;
    lv_obj_t *n=p4Text(p4WheelPanel,name[w],x,y,&lv_font_montserrat_14,&p4StyleMuted);
    p4WheelSpeed[w]=p4Text(p4WheelPanel,"--",x,y+20,&lv_font_montserrat_28);
    p4WheelShare[w]=p4Text(p4WheelPanel,"",x,y+56,&lv_font_montserrat_20);
    p4WheelPress[w]=p4Text(p4WheelPanel,"",x,y+84,&lv_font_montserrat_20);
    // Why the pressure is amber or red: the gap the colour is judged on.
    p4WheelWhy[w]=p4Text(p4WheelPanel,"",x,y+108,&lv_font_montserrat_14);
    if(left)for(lv_obj_t *o:{n,p4WheelSpeed[w],p4WheelShare[w],p4WheelPress[w],p4WheelWhy[w]}){lv_obj_set_width(o,132);lv_obj_set_style_text_align(o,LV_TEXT_ALIGN_RIGHT,0);}
  }
  p4WheelTitle=p4Text(p4WheelPanel,"",500,20,&lv_font_montserrat_28); lv_obj_set_width(p4WheelTitle,470);
  lv_label_set_long_mode(p4WheelTitle,LV_LABEL_LONG_WRAP);
  p4WheelExplain=p4Text(p4WheelPanel,"",500,96,&lv_font_montserrat_20,&p4StyleMuted); lv_obj_set_width(p4WheelExplain,470);
  lv_label_set_long_mode(p4WheelExplain,LV_LABEL_LONG_WRAP);
  p4Text(p4WheelPanel,"THIS DRIVE, AVERAGE DIFFERENCE",500,200,&lv_font_montserrat_14,&p4StyleMuted);
  static const char *const shortName[4]={"FL","FR","RL","RR"};
  for(int w=0;w<4;w++){
    p4Text(p4WheelPanel,shortName[w],500+w*118,222,&lv_font_montserrat_14,&p4StyleMuted);
    p4WheelAvg[w]=p4Text(p4WheelPanel,"--",500+w*118,242,&lv_font_montserrat_24);
  }
  p4WheelAvgNote=p4Text(p4WheelPanel,"",500,276,&lv_font_montserrat_14,&p4StyleMuted);
  p4WheelSource=p4Text(p4WheelPanel,"",500,296,&lv_font_montserrat_14,&p4StyleMuted);
  p4Button(p4WheelPanel,LV_SYMBOL_BLUETOOTH "  Tire sensors",500,322,470,48,p4TpmsOpen);
  lv_obj_add_flag(p4WheelPanel,LV_OBJ_FLAG_HIDDEN);
}
static uint32_t p4WheelColor(wheels::Level l) {
  const P4Palette &p=p4Pal();
  return l==wheels::Ok?p.ok:l==wheels::Watch?p.warn:l==wheels::Off?p.bad:p.dim;
}
static void p4WheelsRefresh() {
  const P4VehicleView v=p4ReadVehicle();const P4WheelView &w=v.wheels;
  static const char *const names[4]={"Front left","Front right","Rear left","Rear right"};
  for(int i=0;i<4;i++){
    const P4TpmsWheel &t=v.tpms.wheel[i];
    char text[24]="";
    if(t.heard&&!t.pressure)snprintf(text,sizeof(text),"0 psi");
    else if(t.heard)snprintf(text,sizeof(text),"%.1f psi",t.psi);
    else if(t.sensor[0])snprintf(text,sizeof(text),"-- psi");
    p4SetText(p4WheelPress[i],text);
    const bool old=t.heard&&t.ageMs>P4_TPMS_OLD_MS;
    p4Tint(p4WheelPress[i],old?p4Pal().dim:p4TpmsColor(t.level));
    // The colour compares pressures corrected to 68 F (a warm tire reads high),
    // with the tire across the axle; say so, since the shown psi is uncorrected.
    static const char *const shortName[4]={"FL","FR","RL","RR"};
    char why[48]="";
    const P4TpmsWheel &o=v.tpms.wheel[i^1];
    if(t.heard&&!old&&(t.level==tpms::Watch||t.level==tpms::Low)){
      const float min=tpms::minimumFor(v.tpms.alert,i);
      if(!t.pressure)snprintf(why,sizeof(why),"reads 0 psi");
      else if(o.heard&&o.pressure&&isfinite(o.adjusted)&&isfinite(t.adjusted)&&o.adjusted>t.adjusted&&
              (t.level==tpms::Watch||o.adjusted-t.adjusted>=v.tpms.alert.diff-tpms::ClearMarginPsi-0.05f))
        snprintf(why,sizeof(why),"%.1f psi below %s\nat 68 \xC2\xB0""F",double(o.adjusted-t.adjusted),shortName[i^1]);
      else if(min>0)snprintf(why,sizeof(why),"under %.0f psi minimum",double(min));
    }
    p4SetText(p4WheelWhy[i],why);p4Tint(p4WheelWhy[i],p4TpmsColor(t.level));
  }
  const bool live=w.source&&w.fresh;
  int worst=-1;wheels::Level top=wheels::Unknown;
  for(int i=0;i<4;i++){
    const wheels::Level l=live&&w.moving?w.level[i]:wheels::Unknown;
    p4Fill(p4WheelTyre[i],p4WheelColor(l));
    if(l>top){top=l;}
    if(l>=wheels::Watch&&(worst<0||fabsf(w.share[i])>fabsf(w.share[worst])))worst=i;
    char text[24]="--";
    if(live&&w.hasKmh&&isfinite(w.kmh[i]))snprintf(text,sizeof(text),"%.0f mph",w.kmh[i]*0.621371f);
    else if(live&&isfinite(w.value[i]))snprintf(text,sizeof(text),w.source==1?"%.0f rpm":"%.0f km/h",w.value[i]);
    p4SetText(p4WheelSpeed[i],text);
    text[0]=0;
    if(live&&w.moving)snprintf(text,sizeof(text),"%+.1f%%",w.share[i]*100);
    p4SetText(p4WheelShare[i],text);p4Tint(p4WheelShare[i],p4WheelColor(l));
    if(w.averageReady)snprintf(text,sizeof(text),"%+.1f%%",w.average[i]*100);else snprintf(text,sizeof(text),"--");
    p4SetText(p4WheelAvg[i],text);
    p4Tint(p4WheelAvg[i],w.averageReady?p4WheelColor(wheels::levelOf(w.average[i])):p4Pal().dim);
  }
  char title[64],explain[200],note[64],source[80];
  if(!w.source){snprintf(title,sizeof(title),"No wheel speeds yet");snprintf(explain,sizeof(explain),"Wheel speeds come from the transmission once it is connected.");}
  else if(!live){snprintf(title,sizeof(title),"Wheel speeds paused");snprintf(explain,sizeof(explain),"The scanner is reading another module. The picture updates when the transmission answers again.");}
  else if(!w.moving){snprintf(title,sizeof(title),"Drive to compare wheels");snprintf(explain,sizeof(explain),"Above about 8 mph each wheel is compared with the one across its axle and the one on its own side.");}
  else if(worst<0){snprintf(title,sizeof(title),"All four wheels match");snprintf(explain,sizeof(explain),"%s",w.turning?"Turning: the outside wheels run faster, which is normal and not flagged.":"Each wheel is within 2%% of its neighbours. Turning and drive-wheel slip are not flagged.");}
  else{
    snprintf(title,sizeof(title),"%s is %.0f%% %s",names[worst],fabsf(w.share[worst])*100,w.share[worst]>0?"fast":"slow");
    if(w.share[worst]<=-0.5f)snprintf(title,sizeof(title),"%s: no speed signal",names[worst]);
    snprintf(explain,sizeof(explain),"It differs from both the wheel across its axle and the one on its side. Check that tyre's size and pressure, then the wheel-speed sensor and its wiring.");
  }
  p4SetText(p4WheelTitle,title);p4Tint(p4WheelTitle,live&&w.moving&&worst>=0?p4WheelColor(w.level[worst]):p4Pal().text);
  p4SetText(p4WheelExplain,explain);
  if(w.averageReady)snprintf(note,sizeof(note),"Average of %u moving readings since the engine started",unsigned(w.samples));
  else snprintf(note,sizeof(note),"Builds up after about a minute of driving");
  p4SetText(p4WheelAvgNote,note);
  if(w.source)snprintf(source,sizeof(source),"From the %s, updated %u s ago",w.source==1?"transmission":"ABS module",unsigned(w.ageMs/1000));
  else source[0]=0;
  p4SetText(p4WheelSource,source);
}
