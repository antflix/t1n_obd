#pragma once
// Tire sensors (Sensors -> Wheels -> Tire sensors): pick a wheel, then tap the
// sensor heard nearby or type the ID the tire app shows. The loop saves the
// choice (39_tpms.ino); this page only draws and queues it through
// p4TpmsAsk().

static lv_obj_t *p4TpmsOverlay,*p4TpmsStatus,*p4TpmsLock,*p4TpmsHint,*p4TpmsType,*p4TpmsClear,*p4TpmsEmpty;
static lv_obj_t *p4TpmsRow[tpms::Wheels],*p4TpmsRowId[tpms::Wheels],*p4TpmsRowPsi[tpms::Wheels],*p4TpmsRowInfo[tpms::Wheels];
static lv_obj_t *p4TpmsNear[P4_TPMS_NEARBY],*p4TpmsNearId[P4_TPMS_NEARBY],*p4TpmsNearInfo[P4_TPMS_NEARBY];
static lv_obj_t *p4TpmsEntry,*p4TpmsField,*p4TpmsEntryHint;
static char p4TpmsNearShown[P4_TPMS_NEARBY][12];
static uint8_t p4TpmsSelected;
static char p4TpmsMessage[80];

static void p4TpmsAgo(uint32_t ms,char *out,size_t n) {
  const unsigned long s=ms/1000u;
  if(s<60)snprintf(out,n,"just now"); else if(s<3600)snprintf(out,n,"%lu min ago",s/60u); else snprintf(out,n,"%lu h ago",s/3600u);
}
static uint32_t p4TpmsColor(tpms::Level l) {
  const P4Palette &p=p4Pal();
  return l==tpms::Ok?p.ok:l==tpms::Watch?p.warn:l==tpms::Low?p.bad:p.text;
}
// Readings older than this are shown dimmed: the sensor sleeps while parked.
static constexpr uint32_t P4_TPMS_OLD_MS=15u*60u*1000u;

static void p4TpmsClose(lv_event_t *) {
  if(!p4TpmsOverlay)return;
  lv_obj_del(p4TpmsOverlay);
  p4TpmsOverlay=p4TpmsStatus=p4TpmsLock=p4TpmsHint=p4TpmsType=p4TpmsClear=p4TpmsEmpty=nullptr;
  p4TpmsEntry=p4TpmsField=p4TpmsEntryHint=nullptr;
  memset(p4TpmsRow,0,sizeof(p4TpmsRow));memset(p4TpmsNear,0,sizeof(p4TpmsNear));
}
static void p4TpmsRefresh();
static void p4TpmsAssign(uint8_t w,const char *id) {
  p4TpmsAsk(w,id);
  uint8_t b[6];const uint8_t n=id[0]?tpms::parseId(id,b):0;
  char shown[20];tpms::formatId(b,n,shown,sizeof(shown));
  if(n)snprintf(p4TpmsMessage,sizeof(p4TpmsMessage),"%s: %s saved",tpms::wheelName(w),shown);
  else snprintf(p4TpmsMessage,sizeof(p4TpmsMessage),"%s: sensor removed",tpms::wheelName(w));
}
static void p4TpmsSelect(lv_event_t *event) {
  const int w=(int)(intptr_t)lv_event_get_user_data(event);
  if(p4Swiping()||w<0||w>=tpms::Wheels)return;
  p4TpmsSelected=uint8_t(w);p4TpmsMessage[0]=0;p4TpmsRefresh();
}
static void p4TpmsNearClicked(lv_event_t *event) {
  const int i=(int)(intptr_t)lv_event_get_user_data(event);
  if(p4Swiping()||i<0||i>=P4_TPMS_NEARBY||!p4TpmsNearShown[i][0])return;
  if(p4Driving()){p4ShowToast("Stop the vehicle to change tire sensors");return;}
  p4TpmsAssign(p4TpmsSelected,p4TpmsNearShown[i]);p4TpmsRefresh();
}
static void p4TpmsClearClicked(lv_event_t *) {
  if(p4Driving())return;
  p4TpmsAssign(p4TpmsSelected,"");p4TpmsRefresh();
}
static void p4TpmsBack(lv_event_t *) {
  if(!p4TpmsEntry)return;
  // Async: Back can come from the keyboard's own READY/CANCEL event.
  lv_obj_del_async(p4TpmsEntry);
  p4TpmsEntry=p4TpmsField=p4TpmsEntryHint=nullptr;
}
static void p4TpmsSubmit() {
  if(!p4TpmsField||p4Driving())return;
  const char *text=lv_textarea_get_text(p4TpmsField);
  uint8_t b[6];
  if(tpms::parseId(text,b)<3){p4SetText(p4TpmsEntryHint,"Enter at least three pairs, like AA:75:00.");return;}
  p4TpmsAssign(p4TpmsSelected,text);
  p4TpmsBack(nullptr);p4TpmsRefresh();
}
static void p4TpmsSaveClicked(lv_event_t *) { p4TpmsSubmit(); }
static void p4TpmsKeyboard(lv_event_t *event) {
  if(lv_event_get_code(event)==LV_EVENT_READY)p4TpmsSubmit();
  else if(lv_event_get_code(event)==LV_EVENT_CANCEL)p4TpmsBack(nullptr);
}
static void p4TpmsTypeClicked(lv_event_t *) {
  if(p4TpmsEntry||p4Swiping())return;
  if(p4Driving()){p4ShowToast("Stop the vehicle to change tire sensors");return;}
  const P4Palette &pal=p4Pal();
  p4TpmsEntry=p4Card(p4TpmsOverlay,0,64,1024,536,&p4StyleScreen);
  lv_obj_add_flag(p4TpmsEntry,LV_OBJ_FLAG_CLICKABLE);lv_obj_set_style_border_width(p4TpmsEntry,0,0);
  char title[64];snprintf(title,sizeof(title),"Sensor ID for %s",tpms::wheelName(p4TpmsSelected));
  p4Text(p4TpmsEntry,title,24,8,&lv_font_montserrat_24);
  p4TpmsField=lv_textarea_create(p4TpmsEntry);lv_obj_set_pos(p4TpmsField,24,48);lv_obj_set_size(p4TpmsField,400,60);
  lv_textarea_set_one_line(p4TpmsField,true);lv_textarea_set_accepted_chars(p4TpmsField,"0123456789ABCDEFabcdef: -");
  lv_textarea_set_max_length(p4TpmsField,17);lv_obj_set_style_text_font(p4TpmsField,&lv_font_montserrat_24,0);
  lv_textarea_set_placeholder_text(p4TpmsField,"AA:75:00");lv_obj_add_state(p4TpmsField,LV_STATE_FOCUSED);
  lv_obj_set_style_bg_color(p4TpmsField,lv_color_hex(pal.raised),0);lv_obj_set_style_text_color(p4TpmsField,lv_color_hex(pal.text),0);
  lv_obj_set_style_border_color(p4TpmsField,lv_color_hex(pal.accent),0);
  p4TpmsEntryHint=p4Text(p4TpmsEntry,"Type the ID the tire app shows for this wheel.",444,66,&lv_font_montserrat_20,&p4StyleMuted);
  lv_label_set_long_mode(p4TpmsEntryHint,LV_LABEL_LONG_WRAP);lv_obj_set_width(p4TpmsEntryHint,556);
  // IDs are hex pairs, so a keypad of just those keys.
  static const char *keys[]={"1","2","3","A","B",LV_SYMBOL_BACKSPACE,"\n","4","5","6","C","D",":","\n","7","8","9","E","F","0",""};
  static const lv_btnmatrix_ctrl_t widths[]={1,1,1,1,1,LV_BTNMATRIX_CTRL_CHECKED|1,1,1,1,1,1,1,1,1,1,1,1,1};
  lv_obj_t *keyboard=lv_keyboard_create(p4TpmsEntry);
  lv_keyboard_set_map(keyboard,LV_KEYBOARD_MODE_USER_1,keys,widths);lv_keyboard_set_mode(keyboard,LV_KEYBOARD_MODE_USER_1);
  lv_obj_set_size(keyboard,1024,300);lv_obj_align(keyboard,LV_ALIGN_TOP_LEFT,0,120);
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
  p4Button(p4TpmsEntry,LV_SYMBOL_LEFT "  Back",24,456,240,64,p4TpmsBack);
  p4Button(p4TpmsEntry,LV_SYMBOL_OK "  Save",760,456,240,64,p4TpmsSaveClicked);
}

static void p4TpmsRefresh() {
  if(!p4TpmsOverlay)return;
  const P4VehicleView v=p4ReadVehicle();const P4TpmsView &t=v.tpms;
  const P4Palette &pal=p4Pal();
  const bool locked=p4Driving();
  char text[96],ago[24];
  if(t.failed){snprintf(text,sizeof(text),LV_SYMBOL_WARNING "  Bluetooth did not start");p4Tint(p4TpmsStatus,pal.bad);}
  else if(!t.started){snprintf(text,sizeof(text),"Bluetooth starting...");p4Tint(p4TpmsStatus,pal.muted);}
  else{snprintf(text,sizeof(text),LV_SYMBOL_BLUETOOTH "  Listening, %u heard",unsigned(t.nearbyCount));p4Tint(p4TpmsStatus,pal.ok);}
  p4SetText(p4TpmsStatus,text);
  for(uint8_t w=0;w<tpms::Wheels;w++){
    const P4TpmsWheel &x=t.wheel[w];
    p4Check(p4TpmsRow[w],w==p4TpmsSelected);
    p4SetText(p4TpmsRowId[w],x.sensor[0]?x.sensor:"Not set");
    p4Tint(p4TpmsRowId[w],x.sensor[0]?pal.text:pal.dim);
    const bool old=x.heard&&x.ageMs>P4_TPMS_OLD_MS;
    if(!x.sensor[0])text[0]=0;
    else if(!x.heard)snprintf(text,sizeof(text),"--");
    else if(!x.pressure)snprintf(text,sizeof(text),"0 psi");
    else snprintf(text,sizeof(text),"%.1f psi",x.psi);
    p4SetText(p4TpmsRowPsi[w],text);p4Tint(p4TpmsRowPsi[w],old?pal.dim:p4TpmsColor(x.level));
    if(!x.sensor[0])snprintf(text,sizeof(text),"Tap here, then pick its sensor");
    else if(!x.heard)snprintf(text,sizeof(text),"Not heard yet");
    else{p4TpmsAgo(x.ageMs,ago,sizeof(ago));snprintf(text,sizeof(text),"%.0f °F  •  %.2f V  •  %s",x.tempC*1.8f+32.0f,x.volts,ago);}
    p4SetText(p4TpmsRowInfo[w],text);
  }
  for(uint8_t i=0;i<P4_TPMS_NEARBY;i++){
    const bool show=i<t.nearbyCount;
    p4Show(p4TpmsNear[i],show);
    if(!show){p4TpmsNearShown[i][0]=0;continue;}
    const P4TpmsNearby &n=t.nearby[i];
    snprintf(p4TpmsNearShown[i],sizeof(p4TpmsNearShown[i]),"%s",n.id);
    p4SetText(p4TpmsNearId[i],n.id);
    p4TpmsAgo(n.ageMs,ago,sizeof(ago));
    char psi[16];if(n.pressure)snprintf(psi,sizeof(psi),"%.1f psi",n.psi);else snprintf(psi,sizeof(psi),"0 psi");
    if(n.wheel>=0)snprintf(text,sizeof(text),"%s  •  %s  •  %s",psi,ago,tpms::wheelId(uint8_t(n.wheel)));
    else snprintf(text,sizeof(text),"%s  •  %s",psi,ago);
    p4SetText(p4TpmsNearInfo[i],text);
    p4Check(p4TpmsNear[i],n.wheel==int8_t(p4TpmsSelected));
    p4Enable(p4TpmsNear[i],!locked);
  }
  p4Show(p4TpmsEmpty,!t.nearbyCount);
  if(locked)snprintf(text,sizeof(text),"Stop the vehicle to change sensors.");
  else if(p4TpmsMessage[0])snprintf(text,sizeof(text),"%s",p4TpmsMessage);
  else snprintf(text,sizeof(text),"Tap a sensor on the right for %s.",tpms::wheelName(p4TpmsSelected));
  p4SetText(p4TpmsHint,text);
  p4Enable(p4TpmsType,!locked);p4Enable(p4TpmsClear,!locked&&t.wheel[p4TpmsSelected].sensor[0]);
  p4Show(p4TpmsLock,locked);p4Tint(p4TpmsLock,pal.warn);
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
  p4Text(p4TpmsOverlay,"Pick a wheel, then tap its sensor or type the ID your tire app shows.",24,70,&lv_font_montserrat_20,&p4StyleMuted);
  for(uint8_t w=0;w<tpms::Wheels;w++){
    p4TpmsRow[w]=p4Button(p4TpmsOverlay,"",24,108+w*100,476,90,p4TpmsSelect,(void*)(intptr_t)w);
    char name[24];snprintf(name,sizeof(name),"%s",tpms::wheelName(w));for(char *c=name;*c;c++)*c=char(toupper(*c));
    p4Text(p4TpmsRow[w],name,18,10,&lv_font_montserrat_14,&p4StyleMuted);
    p4TpmsRowId[w]=p4Text(p4TpmsRow[w],"",18,30,&lv_font_montserrat_24);
    p4TpmsRowPsi[w]=p4Text(p4TpmsRow[w],"",0,0,&lv_font_montserrat_28);lv_obj_align(p4TpmsRowPsi[w],LV_ALIGN_TOP_RIGHT,-18,10);
    p4TpmsRowInfo[w]=p4Text(p4TpmsRow[w],"",18,62,&lv_font_montserrat_14,&p4StyleMuted);
    lv_obj_set_width(p4TpmsRowInfo[w],440);lv_label_set_long_mode(p4TpmsRowInfo[w],LV_LABEL_LONG_CLIP);
  }
  p4Text(p4TpmsOverlay,"HEARD NEARBY, NEWEST FIRST",524,108,&lv_font_montserrat_14,&p4StyleMuted);
  for(uint8_t i=0;i<P4_TPMS_NEARBY;i++){
    p4TpmsNear[i]=p4Button(p4TpmsOverlay,"",524,130+i*47,476,42,p4TpmsNearClicked,(void*)(intptr_t)i);
    p4TpmsNearId[i]=p4Text(p4TpmsNear[i],"",0,0,&lv_font_montserrat_20);lv_obj_align(p4TpmsNearId[i],LV_ALIGN_LEFT_MID,16,0);
    p4TpmsNearInfo[i]=p4Text(p4TpmsNear[i],"",0,0,&lv_font_montserrat_20,&p4StyleMuted);lv_obj_align(p4TpmsNearInfo[i],LV_ALIGN_RIGHT_MID,-16,0);
    lv_obj_add_flag(p4TpmsNear[i],LV_OBJ_FLAG_HIDDEN);
  }
  p4TpmsEmpty=p4Text(p4TpmsOverlay,"No sensors heard yet. A sensor broadcasts when its wheel turns or its pressure changes, so drive a short way or let a little air out to wake it.",524,136,&lv_font_montserrat_20,&p4StyleMuted);
  lv_obj_set_width(p4TpmsEmpty,476);lv_label_set_long_mode(p4TpmsEmpty,LV_LABEL_LONG_WRAP);
  p4TpmsType=p4Button(p4TpmsOverlay,LV_SYMBOL_KEYBOARD "  Type ID",24,520,228,64,p4TpmsTypeClicked);
  p4TpmsClear=p4Button(p4TpmsOverlay,LV_SYMBOL_TRASH "  Remove",268,520,232,64,p4TpmsClearClicked);
  p4TpmsHint=p4Text(p4TpmsOverlay,"",524,540,&lv_font_montserrat_20,&p4StyleMuted);
  lv_obj_set_width(p4TpmsHint,476);lv_label_set_long_mode(p4TpmsHint,LV_LABEL_LONG_DOT);
  p4TpmsMessage[0]=0;
  p4TpmsRefresh();
}
