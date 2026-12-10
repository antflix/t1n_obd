// Display-task only. Trip -> Fill-up: enter the gallons pumped to fill the tank
// to full. The first entry marks a full tank; later ones calibrate the fuel
// estimate (p4_fuel_cal.h) that MPG, fuel flow and gallons use.
static lv_obj_t *p4FillOverlay,*p4FillField,*p4FillInfo,*p4FillMessage,*p4FillSave,*p4FillClear,*p4FillLock;
static uint32_t p4FillClearArmedUntil=0;

static void p4FillDescribe(char *out,size_t n) {
  char tank[120],cal[96];
  if(!p4Tank.baseline)snprintf(tank,sizeof(tank),"No full tank marked yet. Your first entry starts the measurement.");
  else {
    const double gal=p4Tank.tankGallons(),mi=p4Tank.tankMiles();
    if(gal>0.05)snprintf(tank,sizeof(tank),"Since the last fill-up: %.1f mi on %.2f gal estimated (%.1f mpg).",mi,gal,mi/gal);
    else snprintf(tank,sizeof(tank),"Since the last fill-up: %.1f mi, no fuel counted yet.",mi);
  }
  if(p4Tank.fills)snprintf(cal,sizeof(cal),"Calibration: estimate x %.3f, from %u fill-up%s.",double(p4Tank.factor),unsigned(p4Tank.fills),p4Tank.fills==1?"":"s");
  else snprintf(cal,sizeof(cal),"Not calibrated yet. MPG uses the ECU estimate as is.");
  snprintf(out,n,"%s\n%s",tank,cal);
}
static void p4FillRefresh() {
  if(!p4FillOverlay)return;
  char info[240];p4FillDescribe(info,sizeof(info));p4SetText(p4FillInfo,info);
  const bool locked=p4Driving();
  p4Show(p4FillLock,locked);p4Tint(p4FillLock,p4Pal().warn);
  p4Enable(p4FillSave,!locked);p4Enable(p4FillClear,!locked&&(p4Tank.fills||p4Tank.baseline));
  const bool armed=p4FillClearArmedUntil&&int32_t(p4FillClearArmedUntil-millis())>0;
  if(!armed)p4FillClearArmedUntil=0;
  p4SetText(lv_obj_get_child(p4FillClear,0),armed?"Tap again to clear":"Clear calibration");
}
static void p4FillClose(lv_event_t *) {
  if(!p4FillOverlay)return;
  lv_obj_del_async(p4FillOverlay);p4FillOverlay=nullptr;p4FillField=nullptr;
}
static void p4FillSaveClicked(lv_event_t *) {
  if(!p4FillOverlay||p4Driving())return;
  const char *text=lv_textarea_get_text(p4FillField);
  char *end=nullptr;const double gallons=strtod(text,&end);
  const bool number=text[0]&&end&&*end==0;
  const P4FuelCal::Result r=number?p4Tank.fillUp(gallons):P4FuelCal::Result::Invalid;
  const char *message="";
  switch(r){
    case P4FuelCal::Result::Started:message="Full tank marked. Enter the gallons at your next full fill-up.";break;
    case P4FuelCal::Result::Calibrated:message="Calibration updated. MPG now uses it.";break;
    case P4FuelCal::Result::TooSoon:message="Too little fuel used to calibrate. This fill-up starts a new measurement.";break;
    case P4FuelCal::Result::Rejected:message="That amount is far from the estimate, so it was not used. Measuring from this fill-up.";break;
    default:message="Enter the gallons pumped, for example 18.4.";break;
  }
  if(r!=P4FuelCal::Result::Invalid){p4FuelCal=p4Tank.factor;p4TripSave(millis());lv_textarea_set_text(p4FillField,"");}
  p4SetText(p4FillMessage,message);
  p4FillRefresh();
}
static void p4FillKeyboard(lv_event_t *event) {
  if(lv_event_get_code(event)==LV_EVENT_READY)p4FillSaveClicked(event);
  else p4FillClose(event);
}
static void p4FillClearClicked(lv_event_t *) {
  if(!p4FillOverlay||p4Driving())return;
  const uint32_t now=millis();
  if(p4FillClearArmedUntil&&int32_t(p4FillClearArmedUntil-now)>0){
    p4Tank.clear();p4FuelCal=1.0f;p4TripSave(now);p4FillClearArmedUntil=0;
    p4SetText(p4FillMessage,"Calibration cleared. Your next entry marks a full tank.");
  } else {p4FillClearArmedUntil=now+4000;if(!p4FillClearArmedUntil)p4FillClearArmedUntil=1;}
  p4FillRefresh();
}
static void p4FillOpen(lv_event_t *) {
  if(p4FillOverlay||p4Swiping())return;
  if(p4Driving()){p4ShowToast("Stop the vehicle to enter a fill-up");return;}
  const P4Palette &pal=p4Pal();
  p4FillOverlay=p4Card(lv_scr_act(),0,0,1024,600,&p4StyleScreen);
  lv_obj_add_flag(p4FillOverlay,LV_OBJ_FLAG_CLICKABLE);lv_obj_set_style_radius(p4FillOverlay,0,0);
  lv_obj_set_style_border_width(p4FillOverlay,0,0);lv_obj_set_style_pad_all(p4FillOverlay,0,0);
  p4Text(p4FillOverlay,LV_SYMBOL_CHARGE "  Fill-up",24,16,&lv_font_montserrat_28);
  p4Button(p4FillOverlay,LV_SYMBOL_CLOSE "  Close",864,8,140,52,p4FillClose);
  p4FillLock=p4Text(p4FillOverlay,"Locked while moving",560,20,&lv_font_montserrat_20);lv_obj_add_flag(p4FillLock,LV_OBJ_FLAG_HIDDEN);
  p4Text(p4FillOverlay,"Fill the tank to full, then enter the gallons pumped.",24,70,&lv_font_montserrat_20);
  p4FillInfo=p4Text(p4FillOverlay,"",24,100,&lv_font_montserrat_20,&p4StyleMuted);
  p4FillField=lv_textarea_create(p4FillOverlay);lv_obj_set_pos(p4FillField,24,160);lv_obj_set_size(p4FillField,300,60);
  lv_textarea_set_one_line(p4FillField,true);lv_textarea_set_accepted_chars(p4FillField,"0123456789.");
  lv_textarea_set_max_length(p4FillField,5);lv_obj_set_style_text_font(p4FillField,&lv_font_montserrat_24,0);
  lv_textarea_set_placeholder_text(p4FillField,"Gallons");lv_obj_add_state(p4FillField,LV_STATE_FOCUSED);
  lv_obj_set_style_bg_color(p4FillField,lv_color_hex(pal.raised),0);lv_obj_set_style_text_color(p4FillField,lv_color_hex(pal.text),0);
  lv_obj_set_style_border_color(p4FillField,lv_color_hex(pal.accent),0);
  p4Text(p4FillOverlay,"gal",336,176,&lv_font_montserrat_24,&p4StyleMuted);
  p4FillMessage=p4Text(p4FillOverlay,"",400,168,&lv_font_montserrat_20,&p4StyleMuted);
  lv_label_set_long_mode(p4FillMessage,LV_LABEL_LONG_WRAP);lv_obj_set_width(p4FillMessage,600);
  lv_obj_t *keyboard=lv_keyboard_create(p4FillOverlay);lv_keyboard_set_mode(keyboard,LV_KEYBOARD_MODE_NUMBER);
  lv_obj_set_size(keyboard,1024,240);lv_obj_align(keyboard,LV_ALIGN_TOP_LEFT,0,232);
  lv_obj_set_style_text_font(keyboard,&lv_font_montserrat_24,LV_PART_ITEMS);
  lv_obj_set_style_bg_color(keyboard,lv_color_hex(pal.card),0);
  lv_obj_set_style_bg_color(keyboard,lv_color_hex(pal.raised),LV_PART_ITEMS);
  lv_obj_set_style_bg_color(keyboard,lv_color_hex(pal.border),LV_PART_ITEMS|LV_STATE_CHECKED);
  lv_obj_set_style_bg_color(keyboard,lv_color_hex(pal.accent),LV_PART_ITEMS|LV_STATE_PRESSED);
  lv_obj_set_style_text_color(keyboard,lv_color_hex(pal.text),LV_PART_ITEMS);
  lv_obj_set_style_text_color(keyboard,lv_color_hex(pal.text),LV_PART_ITEMS|LV_STATE_CHECKED);
  lv_keyboard_set_textarea(keyboard,p4FillField);
  lv_obj_add_event_cb(keyboard,p4FillKeyboard,LV_EVENT_READY,nullptr);
  lv_obj_add_event_cb(keyboard,p4FillKeyboard,LV_EVENT_CANCEL,nullptr);
  lv_obj_add_event_cb(p4FillField,p4FillKeyboard,LV_EVENT_READY,nullptr);
  p4Button(p4FillOverlay,LV_SYMBOL_LEFT "  Back",24,500,240,72,p4FillClose);
  p4FillClear=p4Button(p4FillOverlay,"Clear calibration",392,500,240,72,p4FillClearClicked);
  p4FillSave=p4Button(p4FillOverlay,LV_SYMBOL_OK "  Save fill-up",760,500,240,72,p4FillSaveClicked);
  p4FillRefresh();
}
