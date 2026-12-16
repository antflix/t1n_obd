#pragma once
// Tire sensors (Sensors -> Wheels -> Tire sensors).
//
// Overview: the four tires laid out like the van, plus the low-tire alert
// settings. Tapping a tire opens that tire's own sensor screen; nothing else
// on the overview changes an assignment.
//
// Sensor screen: one wheel, named in the title. Pick a sensor from the list
// (or type its ID), then press Save. Nothing is saved before Save, and the
// Save button names exactly what will happen ("Move AA:75:00 to front left").
// The list keeps its order while the screen is open, so a row never moves
// under a finger. A sensor whose pressure is falling is flagged, so letting a
// little air out of the tire identifies its sensor.
//
// The loop saves the choice (39_tpms.ino); this page only draws and queues it
// through p4TpmsAsk() / p4TpmsAskAlert().

static lv_obj_t *p4TpmsOverlay,*p4TpmsStatus,*p4TpmsLock,*p4TpmsHint;
static lv_obj_t *p4TpmsCard[tpms::Wheels],*p4TpmsCardPsi[tpms::Wheels],*p4TpmsCardUnit[tpms::Wheels],*p4TpmsCardLevel[tpms::Wheels],
  *p4TpmsCardInfo[tpms::Wheels],*p4TpmsCardId[tpms::Wheels];
// Alert settings on the overview.
static lv_obj_t *p4TpmsAlertOn,*p4TpmsAlertSound,*p4TpmsAlertValue[3],*p4TpmsAlertMinus[3],*p4TpmsAlertPlus[3];
static tpms::AlertSettings p4TpmsAlertDraft;
static uint32_t p4TpmsAlertEditedAt;
// One wheel's sensor screen.
static lv_obj_t *p4TpmsPick,*p4TpmsPickNow,*p4TpmsPickEmpty,*p4TpmsPickSave,*p4TpmsPickSummary,*p4TpmsPickType,*p4TpmsPickClear;
static lv_obj_t *p4TpmsRow[P4_TPMS_NEARBY],*p4TpmsRowId[P4_TPMS_NEARBY],*p4TpmsRowTag[P4_TPMS_NEARBY],*p4TpmsRowInfo[P4_TPMS_NEARBY];
static char p4TpmsRowShown[P4_TPMS_NEARBY][12];  // the list's IDs, in the order first shown
static uint8_t p4TpmsRowCount;
static char p4TpmsChosen[12];                     // the sensor picked on this screen, "" for none
static uint8_t p4TpmsWheel;                       // the wheel the sensor screen is for
static uint32_t p4TpmsClearArmedUntil;
// Typed ID, over the sensor screen.
static lv_obj_t *p4TpmsEntry,*p4TpmsField,*p4TpmsEntryHint;
static char p4TpmsMessage[80];

static void p4TpmsAgo(uint32_t ms,char *out,size_t n) {
  const unsigned long s=ms/1000u;
  if(s<60)snprintf(out,n,"just now"); else if(s<3600)snprintf(out,n,"%lu min ago",s/60u); else snprintf(out,n,"%lu h ago",s/3600u);
}
static uint32_t p4TpmsColor(tpms::Level l) {
  const P4Palette &p=p4Pal();
  return l==tpms::Ok?p.ok:l==tpms::Watch?p.warn:l==tpms::Low?p.bad:p.text;
}
static void p4TpmsLower(const char *in,char *out,size_t n) {
  snprintf(out,n,"%s",in);if(out[0])out[0]=char(tolower((unsigned char)out[0]));
}
// Readings older than this are shown dimmed: the sensor sleeps while parked.
static constexpr uint32_t P4_TPMS_OLD_MS=15u*60u*1000u;

static void p4TpmsRefresh();
static void p4TpmsAssign(uint8_t w,const char *id) {
  p4TpmsAsk(w,id);
  uint8_t b[6];const uint8_t n=id[0]?tpms::parseId(id,b):0;
  char shown[20];tpms::formatId(b,n,shown,sizeof(shown));
  if(n)snprintf(p4TpmsMessage,sizeof(p4TpmsMessage),"%s: sensor %s saved",tpms::wheelName(w),shown);
  else snprintf(p4TpmsMessage,sizeof(p4TpmsMessage),"%s: sensor removed",tpms::wheelName(w));
}

// ---- Typed ID ---------------------------------------------------------------
static void p4TpmsBack(lv_event_t *) {
  if(!p4TpmsEntry)return;
  // Async: Back can come from the keyboard's own READY/CANCEL event.
  lv_obj_del_async(p4TpmsEntry);
  p4TpmsEntry=p4TpmsField=p4TpmsEntryHint=nullptr;
}
static void p4TpmsPickClose(lv_event_t *);
static void p4TpmsSubmit() {
  if(!p4TpmsField||p4Driving())return;
  const char *text=lv_textarea_get_text(p4TpmsField);
  uint8_t b[6];
  if(tpms::parseId(text,b)<3){p4SetText(p4TpmsEntryHint,"Enter at least three pairs, like AA:75:00.");return;}
  p4TpmsAssign(p4TpmsWheel,text);
  p4TpmsBack(nullptr);p4TpmsPickClose(nullptr);
}
static void p4TpmsSaveTyped(lv_event_t *) { p4TpmsSubmit(); }
static void p4TpmsKeyboard(lv_event_t *event) {
  if(lv_event_get_code(event)==LV_EVENT_READY)p4TpmsSubmit();
  else if(lv_event_get_code(event)==LV_EVENT_CANCEL)p4TpmsBack(nullptr);
}
static void p4TpmsTypeClicked(lv_event_t *) {
  if(p4TpmsEntry||!p4TpmsPick||p4Swiping())return;
  if(p4Driving()){p4ShowToast("Stop the vehicle to change tire sensors");return;}
  const P4Palette &pal=p4Pal();
  p4TpmsEntry=p4Card(p4TpmsOverlay,0,0,1024,600,&p4StyleScreen);
  lv_obj_add_flag(p4TpmsEntry,LV_OBJ_FLAG_CLICKABLE);lv_obj_set_style_border_width(p4TpmsEntry,0,0);
  char title[64];snprintf(title,sizeof(title),"%s tire: type its sensor ID",tpms::wheelName(p4TpmsWheel));
  p4Text(p4TpmsEntry,title,24,16,&lv_font_montserrat_28);
  p4TpmsField=lv_textarea_create(p4TpmsEntry);lv_obj_set_pos(p4TpmsField,24,72);lv_obj_set_size(p4TpmsField,400,60);
  lv_textarea_set_one_line(p4TpmsField,true);lv_textarea_set_accepted_chars(p4TpmsField,"0123456789ABCDEFabcdef: -");
  lv_textarea_set_max_length(p4TpmsField,17);lv_obj_set_style_text_font(p4TpmsField,&lv_font_montserrat_24,0);
  lv_textarea_set_placeholder_text(p4TpmsField,"AA:75:00");lv_obj_add_state(p4TpmsField,LV_STATE_FOCUSED);
  lv_obj_set_style_bg_color(p4TpmsField,lv_color_hex(pal.raised),0);lv_obj_set_style_text_color(p4TpmsField,lv_color_hex(pal.text),0);
  lv_obj_set_style_border_color(p4TpmsField,lv_color_hex(pal.accent),0);
  p4TpmsEntryHint=p4Text(p4TpmsEntry,"Type the ID the tire app shows for this wheel.",444,90,&lv_font_montserrat_20,&p4StyleMuted);
  lv_label_set_long_mode(p4TpmsEntryHint,LV_LABEL_LONG_WRAP);lv_obj_set_width(p4TpmsEntryHint,556);
  // IDs are hex pairs, so a keypad of just those keys.
  static const char *keys[]={"1","2","3","A","B",LV_SYMBOL_BACKSPACE,"\n","4","5","6","C","D",":","\n","7","8","9","E","F","0",""};
  static const lv_btnmatrix_ctrl_t widths[]={1,1,1,1,1,LV_BTNMATRIX_CTRL_CHECKED|1,1,1,1,1,1,1,1,1,1,1,1,1};
  lv_obj_t *keyboard=lv_keyboard_create(p4TpmsEntry);
  lv_keyboard_set_map(keyboard,LV_KEYBOARD_MODE_USER_1,keys,widths);lv_keyboard_set_mode(keyboard,LV_KEYBOARD_MODE_USER_1);
  lv_obj_set_size(keyboard,1024,300);lv_obj_align(keyboard,LV_ALIGN_TOP_LEFT,0,146);
  lv_obj_set_style_text_font(keyboard,&lv_font_montserrat_24,LV_PART_ITEMS);
  lv_obj_set_style_bg_color(keyboard,lv_color_hex(pal.card),0);
  lv_obj_set_style_bg_color(keyboard,lv_color_hex(pal.raised),LV_PART_ITEMS);
  lv_obj_set_style_bg_color(keyboard,lv_color_hex(pal.border),LV_PART_ITEMS|LV_STATE_CHECKED);
  lv_obj_set_style_bg_color(keyboard,lv_color_hex(pal.accent),LV_PART_ITEMS|LV_STATE_PRESSED);
  lv_obj_set_style_text_color(keyboard,lv_color_hex(pal.text),LV_PART_ITEMS);
  lv_obj_set_style_text_color(keyboard,lv_color_hex(pal.text),LV_PART_ITEMS|LV_STATE_CHECKED);
  lv_keyboard_set_textarea(keyboard,p4TpmsField);
  lv_obj_add_event_cb(keyboard,p4TpmsKeyboard,LV_EVENT_READY,nullptr);
  lv_obj_add_event_cb(keyboard,p4TpmsKeyboard,LV_EVENT_CANCEL,nullptr);
  lv_obj_add_event_cb(p4TpmsField,p4TpmsKeyboard,LV_EVENT_READY,nullptr);
  p4Button(p4TpmsEntry,LV_SYMBOL_LEFT "  Back",24,516,240,68,p4TpmsBack);
  char save[48];snprintf(save,sizeof(save),LV_SYMBOL_OK "  Save to %s",tpms::wheelName(p4TpmsWheel));
  p4TpmsLower(save+strlen(LV_SYMBOL_OK "  Save to "),save+strlen(LV_SYMBOL_OK "  Save to "),sizeof(save)-strlen(LV_SYMBOL_OK "  Save to "));
  p4Button(p4TpmsEntry,save,664,516,336,68,p4TpmsSaveTyped);
}

// ---- One wheel's sensor screen ---------------------------------------------
static void p4TpmsPickClose(lv_event_t *) {
  if(!p4TpmsPick)return;
  lv_obj_del_async(p4TpmsPick);
  p4TpmsPick=p4TpmsPickNow=p4TpmsPickEmpty=p4TpmsPickSave=p4TpmsPickSummary=p4TpmsPickType=p4TpmsPickClear=nullptr;
  memset(p4TpmsRow,0,sizeof(p4TpmsRow));
  p4TpmsRefresh();
}
static void p4TpmsRowClicked(lv_event_t *event) {
  const int i=(int)(intptr_t)lv_event_get_user_data(event);
  if(p4Swiping()||i<0||i>=p4TpmsRowCount)return;
  if(p4Driving()){p4ShowToast("Stop the vehicle to change tire sensors");return;}
  // Tapping the chosen row again un-chooses it.
  if(!strcmp(p4TpmsChosen,p4TpmsRowShown[i]))p4TpmsChosen[0]=0;
  else snprintf(p4TpmsChosen,sizeof(p4TpmsChosen),"%s",p4TpmsRowShown[i]);
  p4TpmsRefresh();
}
static void p4TpmsSaveClicked(lv_event_t *) {
  if(!p4TpmsPick||!p4TpmsChosen[0]||p4Swiping()||p4Driving())return;
  p4TpmsAssign(p4TpmsWheel,p4TpmsChosen);p4TpmsPickClose(nullptr);
}
static void p4TpmsClearClicked(lv_event_t *) {
  if(!p4TpmsPick||p4Swiping()||p4Driving())return;
  const uint32_t now=millis();
  if(p4TpmsClearArmedUntil&&int32_t(p4TpmsClearArmedUntil-now)>0){
    p4TpmsClearArmedUntil=0;p4TpmsAssign(p4TpmsWheel,"");p4TpmsPickClose(nullptr);
  } else {p4TpmsClearArmedUntil=now+4000;if(!p4TpmsClearArmedUntil)p4TpmsClearArmedUntil=1;p4TpmsRefresh();}
}
static void p4TpmsPickOpen(uint8_t w) {
  if(p4TpmsPick||!p4TpmsOverlay||w>=tpms::Wheels)return;
  p4TpmsWheel=w;p4TpmsChosen[0]=0;p4TpmsRowCount=0;p4TpmsClearArmedUntil=0;p4TpmsMessage[0]=0;
  memset(p4TpmsRowShown,0,sizeof(p4TpmsRowShown));
  char lower[24];p4TpmsLower(tpms::wheelName(w),lower,sizeof(lower));
  p4TpmsPick=p4Card(p4TpmsOverlay,0,0,1024,600,&p4StyleScreen);
  lv_obj_add_flag(p4TpmsPick,LV_OBJ_FLAG_CLICKABLE);lv_obj_set_style_border_width(p4TpmsPick,0,0);
  char text[160];snprintf(text,sizeof(text),"%s tire: choose its sensor",tpms::wheelName(w));
  p4Text(p4TpmsPick,text,24,16,&lv_font_montserrat_28);
  p4Button(p4TpmsPick,LV_SYMBOL_CLOSE "  Cancel",852,8,152,52,p4TpmsPickClose);
  p4TpmsPickNow=p4Text(p4TpmsPick,"",24,64,&lv_font_montserrat_20,&p4StyleMuted);
  p4Text(p4TpmsPick,"SENSORS HEARD NEARBY  -  TAP ONE",24,104,&lv_font_montserrat_14,&p4StyleMuted);
  for(uint8_t i=0;i<P4_TPMS_NEARBY;i++){
    p4TpmsRow[i]=p4Button(p4TpmsPick,"",24,126+i*48,600,44,p4TpmsRowClicked,(void*)(intptr_t)i);
    lv_obj_t *label=lv_obj_get_child(p4TpmsRow[i],0);lv_label_set_text(label,"");  // the button's own label stays unused
    p4TpmsRowId[i]=p4Text(p4TpmsRow[i],"",0,0,&lv_font_montserrat_20);lv_obj_align(p4TpmsRowId[i],LV_ALIGN_LEFT_MID,16,0);
    p4TpmsRowTag[i]=p4Text(p4TpmsRow[i],"",0,0,&lv_font_montserrat_20);lv_obj_align(p4TpmsRowTag[i],LV_ALIGN_LEFT_MID,176,0);
    p4TpmsRowInfo[i]=p4Text(p4TpmsRow[i],"",0,0,&lv_font_montserrat_20,&p4StyleMuted);lv_obj_align(p4TpmsRowInfo[i],LV_ALIGN_RIGHT_MID,-16,0);
    lv_obj_add_flag(p4TpmsRow[i],LV_OBJ_FLAG_HIDDEN);
  }
  p4TpmsPickEmpty=p4Text(p4TpmsPick,"No sensors heard yet. A sensor broadcasts when its wheel turns or its pressure changes, so drive a short way or let a little air out of this tire to wake it.",24,132,&lv_font_montserrat_20,&p4StyleMuted);
  lv_obj_set_width(p4TpmsPickEmpty,600);lv_label_set_long_mode(p4TpmsPickEmpty,LV_LABEL_LONG_WRAP);
  lv_obj_t *help=p4Card(p4TpmsPick,648,100,352,196);
  p4Text(help,"WHICH ONE IS IT?",18,14,&lv_font_montserrat_14,&p4StyleMuted);
  snprintf(text,sizeof(text),"Let a little air out of the %s tire. Its sensor reports within seconds and is marked " LV_SYMBOL_DOWN " Falling.",lower);
  lv_obj_t *how=p4Text(help,text,18,40,&lv_font_montserrat_20);lv_obj_set_width(how,316);lv_label_set_long_mode(how,LV_LABEL_LONG_WRAP);
  p4TpmsPickType=p4Button(p4TpmsPick,LV_SYMBOL_KEYBOARD "  Type the ID",648,308,352,56,p4TpmsTypeClicked);
  p4TpmsPickClear=p4Button(p4TpmsPick,"",648,374,352,56,p4TpmsClearClicked);
  p4TpmsPickSummary=p4Text(p4TpmsPick,"",648,446,&lv_font_montserrat_14,&p4StyleMuted);
  lv_obj_set_width(p4TpmsPickSummary,352);lv_label_set_long_mode(p4TpmsPickSummary,LV_LABEL_LONG_WRAP);
  p4TpmsPickSave=p4Button(p4TpmsPick,"",648,516,352,68,p4TpmsSaveClicked);
  lv_obj_set_style_bg_color(p4TpmsPickSave,lv_color_hex(p4Pal().select),0);
  p4TpmsRefresh();
}
static void p4TpmsCardClicked(lv_event_t *event) {
  const int w=(int)(intptr_t)lv_event_get_user_data(event);
  if(p4Swiping()||w<0||w>=tpms::Wheels)return;
  if(p4Driving()){p4ShowToast("Stop the vehicle to change tire sensors");return;}
  p4TpmsPickOpen(uint8_t(w));
}

// ---- Low-tire alert settings -------------------------------------------------
// Minimums are 0 (off) or 20-150 psi; the difference 2-30 psi.
static float &p4TpmsAlertField(int f) {
  return f==0?p4TpmsAlertDraft.frontMin:f==1?p4TpmsAlertDraft.rearMin:p4TpmsAlertDraft.diff;
}
static void p4TpmsAlertSend() {
  p4TpmsAskAlert(p4TpmsAlertDraft);p4TpmsAlertEditedAt=millis();if(!p4TpmsAlertEditedAt)p4TpmsAlertEditedAt=1;
  p4TpmsRefresh();
}
static void p4TpmsAlertStep(lv_event_t *event) {
  if(p4Swiping())return;
  const int code=(int)(intptr_t)lv_event_get_user_data(event);  // field*2 + (1 for plus)
  const int f=code>>1;const bool up=code&1;
  float &v=p4TpmsAlertField(f);
  if(f<2){
    if(up)v=v<20?20:v+1>tpms::MaxPsi?tpms::MaxPsi:v+1;
    else v=v<=20?0:v-1;
  } else v=up?(v+1>tpms::MaxDiff?tpms::MaxDiff:v+1):(v-1<tpms::MinDiff?tpms::MinDiff:v-1);
  v=roundf(v);
  p4TpmsAlertSend();
}
static void p4TpmsAlertToggle(lv_event_t *event) {
  if(p4Swiping())return;
  if(lv_event_get_user_data(event))p4TpmsAlertDraft.sound=!p4TpmsAlertDraft.sound;
  else p4TpmsAlertDraft.enabled=!p4TpmsAlertDraft.enabled;
  p4TpmsAlertSend();
}

// ---- Refresh -----------------------------------------------------------------
static void p4TpmsPickRefresh(const P4TpmsView &t,bool locked) {
  const P4Palette &pal=p4Pal();
  char text[120],ago[24],lower[24];
  p4TpmsLower(tpms::wheelName(p4TpmsWheel),lower,sizeof(lower));
  const P4TpmsWheel &mine=t.wheel[p4TpmsWheel];
  if(mine.sensor[0])snprintf(text,sizeof(text),"Now: sensor %s.  Pick a different one and press Save, or Cancel to keep it.",mine.sensor);
  else snprintf(text,sizeof(text),"No sensor yet.  Pick one and press Save.");
  p4SetText(p4TpmsPickNow,text);
  // Keep the list's order: new sensors are added at the end.
  for(uint8_t i=0;i<t.nearbyCount&&p4TpmsRowCount<P4_TPMS_NEARBY;i++){
    bool known=false;for(uint8_t r=0;r<p4TpmsRowCount;r++)known|=!strcmp(p4TpmsRowShown[r],t.nearby[i].id);
    if(!known)snprintf(p4TpmsRowShown[p4TpmsRowCount++],sizeof(p4TpmsRowShown[0]),"%s",t.nearby[i].id);
  }
  int8_t chosenWheel=-1;
  for(uint8_t r=0;r<P4_TPMS_NEARBY;r++){
    const bool show=r<p4TpmsRowCount;
    p4Show(p4TpmsRow[r],show);
    if(!show)continue;
    const P4TpmsNearby *n=nullptr;
    for(uint8_t i=0;i<t.nearbyCount;i++)if(!strcmp(t.nearby[i].id,p4TpmsRowShown[r]))n=&t.nearby[i];
    p4SetText(p4TpmsRowId[r],p4TpmsRowShown[r]);
    const bool chosen=!strcmp(p4TpmsChosen,p4TpmsRowShown[r]);
    p4Check(p4TpmsRow[r],chosen);p4Enable(p4TpmsRow[r],!locked);
    if(!n){p4SetText(p4TpmsRowTag[r],"");p4SetText(p4TpmsRowInfo[r],"not heard now");continue;}
    if(chosen)chosenWheel=n->wheel;
    // Tag: what matters for this choice, most useful first.
    uint32_t tint=pal.muted;
    if(n->trend==tpms::Falling){snprintf(text,sizeof(text),LV_SYMBOL_DOWN " Falling");tint=pal.accent;}
    else if(n->wheel==int8_t(p4TpmsWheel)){snprintf(text,sizeof(text),LV_SYMBOL_OK " This tire");tint=pal.ok;}
    else if(n->wheel>=0){char other[24];p4TpmsLower(tpms::wheelName(uint8_t(n->wheel)),other,sizeof(other));snprintf(text,sizeof(text),"On %s",other);tint=pal.warn;}
    else if(n->trend==tpms::Rising){snprintf(text,sizeof(text),LV_SYMBOL_UP " Rising");tint=pal.accent;}
    else text[0]=0;
    p4SetText(p4TpmsRowTag[r],text);p4Tint(p4TpmsRowTag[r],tint);
    p4TpmsAgo(n->ageMs,ago,sizeof(ago));
    if(n->pressure)snprintf(text,sizeof(text),"%.1f psi  -  %s",n->psi,ago);else snprintf(text,sizeof(text),"0 psi  -  %s",ago);
    p4SetText(p4TpmsRowInfo[r],text);
  }
  p4Show(p4TpmsPickEmpty,!p4TpmsRowCount);
  // Save names the exact change.
  const bool same=p4TpmsChosen[0]&&chosenWheel==int8_t(p4TpmsWheel);
  if(!p4TpmsChosen[0])snprintf(text,sizeof(text),"Pick a sensor first");
  else if(same)snprintf(text,sizeof(text),"Already on this tire");
  else if(chosenWheel>=0)snprintf(text,sizeof(text),LV_SYMBOL_OK "  Move to %s",lower);
  else snprintf(text,sizeof(text),LV_SYMBOL_OK "  Save to %s",lower);
  p4SetText(lv_obj_get_child(p4TpmsPickSave,0),text);
  p4Enable(p4TpmsPickSave,!locked&&p4TpmsChosen[0]&&!same);
  if(locked)snprintf(text,sizeof(text),"Stop the vehicle to change sensors.");
  else if(p4TpmsChosen[0]&&chosenWheel>=0&&!same){
    char other[24];p4TpmsLower(tpms::wheelName(uint8_t(chosenWheel)),other,sizeof(other));
    snprintf(text,sizeof(text),"%s is on the %s tire now. Saving moves it here and leaves the %s tire without a sensor.",p4TpmsChosen,other,other);
  } else if(p4TpmsChosen[0]&&!same)snprintf(text,sizeof(text),"Save puts sensor %s on the %s tire.",p4TpmsChosen,lower);
  else text[0]=0;
  p4SetText(p4TpmsPickSummary,text);p4Tint(p4TpmsPickSummary,locked?pal.warn:pal.muted);
  const bool armed=p4TpmsClearArmedUntil&&int32_t(p4TpmsClearArmedUntil-millis())>0;
  if(!armed)p4TpmsClearArmedUntil=0;
  p4SetText(lv_obj_get_child(p4TpmsPickClear,0),armed?"Tap again to remove":LV_SYMBOL_TRASH "  Remove this tire's sensor");
  p4Tint(lv_obj_get_child(p4TpmsPickClear,0),armed?pal.bad:pal.text);
  p4Enable(p4TpmsPickClear,!locked&&mine.sensor[0]);p4Enable(p4TpmsPickType,!locked);
}

static void p4TpmsRefresh() {
  if(!p4TpmsOverlay)return;
  const P4VehicleView v=p4ReadVehicle();const P4TpmsView &t=v.tpms;
  const P4Palette &pal=p4Pal();
  const bool locked=p4Driving();
  char text[120],ago[24];
  if(t.failed){snprintf(text,sizeof(text),LV_SYMBOL_WARNING "  Bluetooth did not start");p4Tint(p4TpmsStatus,pal.bad);}
  else if(!t.started){snprintf(text,sizeof(text),"Bluetooth starting...");p4Tint(p4TpmsStatus,pal.muted);}
  else{snprintf(text,sizeof(text),LV_SYMBOL_BLUETOOTH "  Listening, %u heard",unsigned(t.nearbyCount));p4Tint(p4TpmsStatus,pal.ok);}
  p4SetText(p4TpmsStatus,text);
  for(uint8_t w=0;w<tpms::Wheels;w++){
    const P4TpmsWheel &x=t.wheel[w];
    const bool old=x.heard&&x.ageMs>P4_TPMS_OLD_MS;
    if(!x.sensor[0]||!x.heard)snprintf(text,sizeof(text),"--");
    else if(!x.pressure)snprintf(text,sizeof(text),"0");
    else snprintf(text,sizeof(text),"%.1f",x.psi);
    p4SetText(p4TpmsCardPsi[w],text);p4Tint(p4TpmsCardPsi[w],old||!x.heard?pal.dim:p4TpmsColor(x.level));
    lv_obj_align_to(p4TpmsCardUnit[w],p4TpmsCardPsi[w],LV_ALIGN_OUT_RIGHT_BOTTOM,8,-6);
    const char *level=!x.heard||old?"":x.level==tpms::Low?"LOW":x.level==tpms::Watch?"CHECK":x.level==tpms::Ok?"OK":"";
    p4SetText(p4TpmsCardLevel[w],level);p4Tint(p4TpmsCardLevel[w],p4TpmsColor(x.level));
    if(!x.sensor[0])text[0]=0;
    else if(!x.heard)snprintf(text,sizeof(text),"Not heard yet");
    else{p4TpmsAgo(x.ageMs,ago,sizeof(ago));snprintf(text,sizeof(text),"%.0f °F  -  %.2f V  -  %s",x.tempC*1.8f+32.0f,x.volts,ago);}
    p4SetText(p4TpmsCardInfo[w],text);
    if(x.sensor[0])snprintf(text,sizeof(text),"Sensor %s   " LV_SYMBOL_RIGHT,x.sensor);
    else snprintf(text,sizeof(text),LV_SYMBOL_PLUS "  Tap to choose a sensor");
    p4SetText(p4TpmsCardId[w],text);p4Tint(p4TpmsCardId[w],x.sensor[0]?pal.muted:pal.accent);
    p4Enable(p4TpmsCard[w],!locked);
  }
  // Alert settings: show the saved values unless edited here in the last few seconds.
  if(!p4TpmsAlertEditedAt||uint32_t(millis()-p4TpmsAlertEditedAt)>3000u){p4TpmsAlertDraft=t.alert;p4TpmsAlertEditedAt=0;}
  const tpms::AlertSettings &a=p4TpmsAlertDraft;
  p4SetText(lv_obj_get_child(p4TpmsAlertOn,0),a.enabled?"Alert: ON":"Alert: OFF");p4Check(p4TpmsAlertOn,a.enabled);
  p4SetText(lv_obj_get_child(p4TpmsAlertSound,0),a.sound?LV_SYMBOL_VOLUME_MAX "  Sound: ON":LV_SYMBOL_MUTE "  Sound: OFF");
  p4Check(p4TpmsAlertSound,a.enabled&&a.sound);p4Enable(p4TpmsAlertSound,a.enabled);
  for(int f=0;f<3;f++){
    const float value=f==0?a.frontMin:f==1?a.rearMin:a.diff;
    if(f<2&&value<=0)snprintf(text,sizeof(text),"Off");else snprintf(text,sizeof(text),"%.0f psi",value);
    p4SetText(p4TpmsAlertValue[f],text);p4Tint(p4TpmsAlertValue[f],a.enabled?pal.text:pal.dim);
    p4Enable(p4TpmsAlertMinus[f],a.enabled);p4Enable(p4TpmsAlertPlus[f],a.enabled);
  }
  // Bottom line: a low tire first, then the last change, then guidance.
  uint32_t tint=pal.muted;
  if(locked){snprintf(text,sizeof(text),"Stop the vehicle to change sensors.");tint=pal.warn;}
  else if(t.lowMask&&t.lowText[0]){snprintf(text,sizeof(text),LV_SYMBOL_WARNING "  %s",t.lowText);tint=pal.bad;}
  else if(p4TpmsMessage[0]){snprintf(text,sizeof(text),"%s",p4TpmsMessage);tint=pal.ok;}
  else snprintf(text,sizeof(text),"Tap a tire to choose or change its sensor.");
  p4SetText(p4TpmsHint,text);p4Tint(p4TpmsHint,tint);
  p4Show(p4TpmsLock,locked);p4Tint(p4TpmsLock,pal.warn);
  if(p4TpmsPick)p4TpmsPickRefresh(t,locked);
}

static void p4TpmsClose(lv_event_t *) {
  if(!p4TpmsOverlay)return;
  lv_obj_del(p4TpmsOverlay);
  p4TpmsOverlay=p4TpmsStatus=p4TpmsLock=p4TpmsHint=nullptr;
  p4TpmsPick=p4TpmsPickNow=p4TpmsPickEmpty=p4TpmsPickSave=p4TpmsPickSummary=p4TpmsPickType=p4TpmsPickClear=nullptr;
  p4TpmsEntry=p4TpmsField=p4TpmsEntryHint=nullptr;p4TpmsAlertOn=p4TpmsAlertSound=nullptr;
  memset(p4TpmsCard,0,sizeof(p4TpmsCard));memset(p4TpmsRow,0,sizeof(p4TpmsRow));
}
static void p4TpmsOpen(lv_event_t *) {
  if(p4TpmsOverlay||p4Swiping())return;
  p4TpmsOverlay=p4Card(lv_scr_act(),0,0,1024,600,&p4StyleScreen);
  lv_obj_add_flag(p4TpmsOverlay,LV_OBJ_FLAG_CLICKABLE);lv_obj_set_style_radius(p4TpmsOverlay,0,0);
  lv_obj_set_style_border_width(p4TpmsOverlay,0,0);lv_obj_set_style_pad_all(p4TpmsOverlay,0,0);
  p4Text(p4TpmsOverlay,"Tire sensors",24,16,&lv_font_montserrat_28);
  p4Button(p4TpmsOverlay,LV_SYMBOL_CLOSE "  Close",864,8,140,52,p4TpmsClose);
  p4TpmsStatus=p4Text(p4TpmsOverlay,"",260,22,&lv_font_montserrat_20);
  p4TpmsLock=p4Text(p4TpmsOverlay,"Locked while moving",600,22,&lv_font_montserrat_20);lv_obj_add_flag(p4TpmsLock,LV_OBJ_FLAG_HIDDEN);
  // The four tires where they sit on the van, front at the top.
  p4Text(p4TpmsOverlay,LV_SYMBOL_UP "  FRONT OF VAN",292,70,&lv_font_montserrat_14,&p4StyleMuted);
  for(uint8_t w=0;w<tpms::Wheels;w++){
    const int x=24+(w&1)*332,y=96+(w>>1)*208;
    p4TpmsCard[w]=p4Button(p4TpmsOverlay,"",x,y,316,196,p4TpmsCardClicked,(void*)(intptr_t)w);
    char name[24];snprintf(name,sizeof(name),"%s",tpms::wheelName(w));for(char *c=name;*c;c++)*c=char(toupper(*c));
    p4Text(p4TpmsCard[w],name,18,14,&lv_font_montserrat_20,&p4StyleMuted);
    p4TpmsCardLevel[w]=p4Text(p4TpmsCard[w],"",0,0,&lv_font_montserrat_20);lv_obj_align(p4TpmsCardLevel[w],LV_ALIGN_TOP_RIGHT,-18,14);
    p4TpmsCardPsi[w]=p4Text(p4TpmsCard[w],"",18,44,&p4_font_dash_44);
    p4TpmsCardUnit[w]=p4Text(p4TpmsCard[w],"psi",0,0,&lv_font_montserrat_20,&p4StyleMuted);
    p4TpmsCardInfo[w]=p4Text(p4TpmsCard[w],"",18,106,&lv_font_montserrat_14,&p4StyleMuted);
    lv_obj_set_width(p4TpmsCardInfo[w],280);lv_label_set_long_mode(p4TpmsCardInfo[w],LV_LABEL_LONG_CLIP);
    p4TpmsCardId[w]=p4Text(p4TpmsCard[w],"",18,150,&lv_font_montserrat_20);
    lv_obj_set_width(p4TpmsCardId[w],280);lv_label_set_long_mode(p4TpmsCardId[w],LV_LABEL_LONG_CLIP);
  }
  // Low-tire alert.
  lv_obj_t *alert=p4Card(p4TpmsOverlay,688,96,316,404);
  p4Text(alert,"LOW-TIRE ALERT",18,14,&lv_font_montserrat_14,&p4StyleMuted);
  p4TpmsAlertOn=p4Button(alert,"",16,40,136,48,p4TpmsAlertToggle,nullptr);
  p4TpmsAlertSound=p4Button(alert,"",160,40,140,48,p4TpmsAlertToggle,(void*)1,&lv_font_montserrat_14);
  static const char *const captions[3]={"Front minimum","Rear minimum","Below the tire across"};
  for(int f=0;f<3;f++){
    const int y=100+f*86;
    p4Text(alert,captions[f],18,y,&lv_font_montserrat_14,&p4StyleMuted);
    p4TpmsAlertMinus[f]=p4Button(alert,LV_SYMBOL_MINUS,16,y+22,64,52,p4TpmsAlertStep,(void*)(intptr_t)(f*2));
    p4TpmsAlertValue[f]=p4Text(alert,"",0,0,&lv_font_montserrat_28);lv_obj_align(p4TpmsAlertValue[f],LV_ALIGN_TOP_MID,0,y+32);
    p4TpmsAlertPlus[f]=p4Button(alert,LV_SYMBOL_PLUS,236,y+22,64,52,p4TpmsAlertStep,(void*)(intptr_t)(f*2+1));
    // Hold to repeat.
    lv_obj_add_event_cb(p4TpmsAlertMinus[f],p4TpmsAlertStep,LV_EVENT_LONG_PRESSED_REPEAT,(void*)(intptr_t)(f*2));
    lv_obj_add_event_cb(p4TpmsAlertPlus[f],p4TpmsAlertStep,LV_EVENT_LONG_PRESSED_REPEAT,(void*)(intptr_t)(f*2+1));
  }
  lv_obj_t *note=p4Text(alert,"Corrected to 68 °F. Amber at half the difference.",18,360,&lv_font_montserrat_14,&p4StyleMuted);
  lv_obj_set_width(note,284);lv_label_set_long_mode(note,LV_LABEL_LONG_WRAP);
  p4TpmsHint=p4Text(p4TpmsOverlay,"",24,536,&lv_font_montserrat_20,&p4StyleMuted);
  lv_obj_set_width(p4TpmsHint,976);lv_label_set_long_mode(p4TpmsHint,LV_LABEL_LONG_DOT);
  p4TpmsMessage[0]=0;p4TpmsAlertEditedAt=0;
  p4TpmsRefresh();
}
