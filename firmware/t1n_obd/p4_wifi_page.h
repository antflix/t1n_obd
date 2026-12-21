#pragma once
// Touchscreen Wi-Fi setup (More -> Wi-Fi network). The loop scans and saves
// through p4_wifi_bridge.h; this page only draws and queues requests.
#include "p4_wifi_bridge.h"

static lv_obj_t *p4WifiOverlay,*p4WifiStatus,*p4WifiMessage,*p4WifiList,*p4WifiScan,*p4WifiLock;
static lv_obj_t *p4WifiEntry,*p4WifiTitle,*p4WifiField,*p4WifiReveal,*p4WifiConnect,*p4WifiHint;
static p4wifi::Network p4WifiShown[p4wifi::MaxNetworks];
static uint8_t p4WifiShownCount;
static uint32_t p4WifiShownRevision=UINT32_MAX;
static p4wifi::Network p4WifiChosen;
static char p4WifiLocal[96];  // "Saving..." until the loop answers
static uint32_t p4WifiAskRevision;
static bool p4WifiRowsConnected;
static char p4WifiRowsSsid[33];
static void p4WifiAsked(const char *message) {
  static p4wifi::View v; p4WifiRead(v); p4WifiAskRevision=v.revision;
  snprintf(p4WifiLocal,sizeof(p4WifiLocal),"%s",message);
}

static void p4WifiClose(lv_event_t *) {
  if(!p4WifiOverlay)return;
  if(p4WifiField)lv_textarea_set_text(p4WifiField,"");
  lv_obj_del(p4WifiOverlay);
  p4WifiOverlay=p4WifiStatus=p4WifiMessage=p4WifiList=p4WifiScan=p4WifiLock=nullptr;
  p4WifiEntry=p4WifiTitle=p4WifiField=p4WifiReveal=p4WifiConnect=p4WifiHint=nullptr;
}
static const char *p4WifiSignal(int rssi) { return rssi>=-60?"Strong":rssi>=-72?"Good":"Weak"; }
static void p4WifiAskScan() {
  p4wifi::Request r{}; r.ask=p4wifi::Ask::Scan;
  if(!p4WifiEnqueue(r))p4ShowToast("Wi-Fi is busy. Try again.");
  else p4WifiAsked("Scanning...");
}
static void p4WifiRefresh();
static void p4WifiScanClicked(lv_event_t *) { if(!p4Driving()){p4WifiAskScan();p4WifiRefresh();} }
static void p4WifiBack(lv_event_t *) {
  if(!p4WifiEntry)return;
  lv_textarea_set_text(p4WifiField,"");
  // Async: Back can come from the keyboard's own READY/CANCEL event.
  lv_obj_del_async(p4WifiEntry);
  p4WifiEntry=p4WifiTitle=p4WifiField=p4WifiReveal=p4WifiConnect=p4WifiHint=nullptr;
  p4Show(p4WifiList,true); p4Show(p4WifiScan,true); p4Show(p4WifiStatus,true); p4Show(p4WifiMessage,true);
}
static void p4WifiSubmit() {
  if(!p4WifiField||p4Driving())return;
  const char *password=lv_textarea_get_text(p4WifiField);
  if(!(p4WifiChosen.saved&&!password[0])&&!p4wifi::valid(p4WifiChosen.ssid,password)){p4SetText(p4WifiHint,"Password must be 8 to 63 characters.");return;}
  p4wifi::Request r{}; r.ask=p4wifi::Ask::Connect;
  memcpy(r.ssid,p4WifiChosen.ssid,sizeof(r.ssid)); snprintf(r.password,sizeof(r.password),"%s",password);
  const bool queued=p4WifiEnqueue(r);
  p4wifi::wipe(r.password,sizeof(r.password));
  if(!queued){p4ShowToast("Wi-Fi is busy. Try again.");return;}
  char message[64]; snprintf(message,sizeof(message),"Saving %s...",p4WifiChosen.ssid); p4WifiAsked(message);
  p4WifiBack(nullptr); p4WifiRefresh();
}
static void p4WifiConnectClicked(lv_event_t *) { p4WifiSubmit(); }
static void p4WifiForgetClicked(lv_event_t *) {
  if(!p4WifiEntry||p4Driving())return;
  p4wifi::Request r{}; r.ask=p4wifi::Ask::Forget; memcpy(r.ssid,p4WifiChosen.ssid,sizeof(r.ssid));
  if(!p4WifiEnqueue(r)){p4ShowToast("Wi-Fi is busy. Try again.");return;}
  char message[64]; snprintf(message,sizeof(message),"Forgetting %s...",p4WifiChosen.ssid); p4WifiAsked(message);
  p4WifiBack(nullptr); p4WifiRefresh();
}
static void p4WifiKeyboard(lv_event_t *event) {
  if(lv_event_get_code(event)==LV_EVENT_READY)p4WifiSubmit();
  else if(lv_event_get_code(event)==LV_EVENT_CANCEL)p4WifiBack(nullptr);
}
static void p4WifiRevealClicked(lv_event_t *) {
  if(!p4WifiField)return;
  const bool hidden=lv_textarea_get_password_mode(p4WifiField);
  lv_textarea_set_password_mode(p4WifiField,!hidden);
  p4SetText(lv_obj_get_child(p4WifiReveal,0),hidden?LV_SYMBOL_EYE_CLOSE "  Hide":LV_SYMBOL_EYE_OPEN "  Show");
}
static void p4WifiChoose(lv_event_t *event) {
  const int i=(int)(intptr_t)lv_event_get_user_data(event);
  if(p4Swiping()||p4WifiEntry||i<0||i>=p4WifiShownCount)return;
  if(p4Driving()){p4ShowToast("Stop the vehicle to change Wi-Fi");return;}
  p4WifiChosen=p4WifiShown[i];
  p4Show(p4WifiList,false); p4Show(p4WifiScan,false); p4Show(p4WifiStatus,false); p4Show(p4WifiMessage,false);
  p4WifiEntry=lv_obj_create(p4WifiOverlay); lv_obj_remove_style_all(p4WifiEntry);
  lv_obj_set_pos(p4WifiEntry,0,64); lv_obj_set_size(p4WifiEntry,1024,536); lv_obj_clear_flag(p4WifiEntry,LV_OBJ_FLAG_SCROLLABLE);
  char text[80]; snprintf(text,sizeof(text),"Password for %s",p4WifiChosen.ssid);
  p4WifiTitle=p4Text(p4WifiEntry,text,24,8,&lv_font_montserrat_24);
  lv_label_set_long_mode(p4WifiTitle,LV_LABEL_LONG_CLIP); lv_obj_set_width(p4WifiTitle,976);
  p4WifiField=lv_textarea_create(p4WifiEntry); lv_obj_set_pos(p4WifiField,24,48); lv_obj_set_size(p4WifiField,760,60);
  lv_textarea_set_one_line(p4WifiField,true); lv_textarea_set_password_mode(p4WifiField,true);
  lv_textarea_set_max_length(p4WifiField,63); lv_obj_set_style_text_font(p4WifiField,&lv_font_montserrat_24,0);
  lv_textarea_set_placeholder_text(p4WifiField,p4WifiChosen.saved?"Saved: leave blank to use the saved password":
    p4WifiChosen.open?"Open network: leave blank":"Wi-Fi password");
  lv_obj_add_state(p4WifiField,LV_STATE_FOCUSED);
  p4WifiReveal=p4Button(p4WifiEntry,LV_SYMBOL_EYE_OPEN "  Show",800,48,200,60,p4WifiRevealClicked);
  const P4Palette &pal=p4Pal();
  lv_obj_set_style_bg_color(p4WifiField,lv_color_hex(pal.raised),0); lv_obj_set_style_text_color(p4WifiField,lv_color_hex(pal.text),0);
  lv_obj_set_style_border_color(p4WifiField,lv_color_hex(pal.accent),0);
  // The keyboard aligns itself to the bottom; place it explicitly above Back / Connect.
  lv_obj_t *keyboard=lv_keyboard_create(p4WifiEntry); lv_obj_set_size(keyboard,1024,320); lv_obj_align(keyboard,LV_ALIGN_TOP_LEFT,0,120);
  lv_obj_set_style_text_font(keyboard,&lv_font_montserrat_24,LV_PART_ITEMS);
  lv_obj_set_style_bg_color(keyboard,lv_color_hex(pal.card),0);
  lv_obj_set_style_bg_color(keyboard,lv_color_hex(pal.raised),LV_PART_ITEMS);
  lv_obj_set_style_bg_color(keyboard,lv_color_hex(pal.border),LV_PART_ITEMS|LV_STATE_CHECKED);
  lv_obj_set_style_bg_color(keyboard,lv_color_hex(pal.accent),LV_PART_ITEMS|LV_STATE_PRESSED);
  lv_obj_set_style_text_color(keyboard,lv_color_hex(pal.text),LV_PART_ITEMS);
  lv_obj_set_style_text_color(keyboard,lv_color_hex(pal.text),LV_PART_ITEMS|LV_STATE_CHECKED);
  lv_keyboard_set_textarea(keyboard,p4WifiField);
  lv_obj_add_event_cb(keyboard,p4WifiKeyboard,LV_EVENT_READY,nullptr);
  lv_obj_add_event_cb(keyboard,p4WifiKeyboard,LV_EVENT_CANCEL,nullptr);
  // Enter on a one-line field sends READY to the field; OK sends it to both.
  lv_obj_add_event_cb(p4WifiField,p4WifiKeyboard,LV_EVENT_READY,nullptr);
  p4Button(p4WifiEntry,LV_SYMBOL_LEFT "  Back",24,456,240,64,p4WifiBack);
  p4WifiHint=p4Text(p4WifiEntry,"",280,476,&lv_font_montserrat_20,&p4StyleMuted);
  lv_label_set_long_mode(p4WifiHint,LV_LABEL_LONG_CLIP); lv_obj_set_width(p4WifiHint,p4WifiChosen.saved?220:450);
  if(p4WifiChosen.saved)p4Button(p4WifiEntry,LV_SYMBOL_TRASH "  Forget",516,456,228,64,p4WifiForgetClicked);
  p4WifiConnect=p4Button(p4WifiEntry,LV_SYMBOL_OK "  Connect",760,456,240,64,p4WifiConnectClicked);
}
static void p4WifiRows(const p4wifi::View &v) {
  lv_obj_clean(p4WifiList);
  p4WifiRowsConnected=v.connected; memcpy(p4WifiRowsSsid,v.ssid,sizeof(p4WifiRowsSsid));
  p4WifiShownCount=v.count; memcpy(p4WifiShown,v.networks,sizeof(p4WifiShown));
  for(int i=0;i<p4WifiShownCount;i++){
    const p4wifi::Network &n=p4WifiShown[i];
    lv_obj_t *row=p4Card(p4WifiList,0,0,952,64,&p4StyleRaised);
    lv_obj_add_flag(row,LV_OBJ_FLAG_CLICKABLE); p4PressFeedback(row);
    lv_obj_add_event_cb(row,p4WifiChoose,LV_EVENT_CLICKED,(void*)(intptr_t)i);
    lv_obj_t *name=p4Text(row,n.ssid,20,0,&lv_font_montserrat_24);
    lv_label_set_long_mode(name,LV_LABEL_LONG_DOT); lv_obj_set_width(name,640); lv_obj_align(name,LV_ALIGN_LEFT_MID,20,0);
    if(!strcmp(n.ssid,v.ssid))p4Tint(name,v.connected?p4Pal().ok:p4Pal().text);
    char detail[48];
    if(n.rssi==p4wifi::OutOfRange)snprintf(detail,sizeof(detail),"Saved   not in range");
    else snprintf(detail,sizeof(detail),"%s%s%s  " LV_SYMBOL_WIFI,n.saved?"Saved   ":"",n.open?"Open   ":"",p4WifiSignal(n.rssi));
    lv_obj_t *signal=p4Text(row,detail,0,0,&lv_font_montserrat_20,&p4StyleMuted); lv_obj_align(signal,LV_ALIGN_RIGHT_MID,-20,0);
  }
}
static void p4WifiRefresh() {
  if(!p4WifiOverlay)return;
  static p4wifi::View v; p4WifiRead(v);
  const bool locked=p4Driving();
  if(v.revision!=p4WifiShownRevision){
    p4WifiShownRevision=v.revision;
    // Rebuild only when the rows would change, so scrolling survives status updates.
    if(v.scan==p4wifi::Scan::Done&&(v.count!=p4WifiShownCount||v.connected!=p4WifiRowsConnected||
       strcmp(v.ssid,p4WifiRowsSsid)||memcmp(v.networks,p4WifiShown,sizeof(p4wifi::Network)*v.count)))p4WifiRows(v);
  }
  if(p4WifiLocal[0]&&v.revision!=p4WifiAskRevision)p4WifiLocal[0]=0;
  char text[96];
  if(v.connected)snprintf(text,sizeof(text),LV_SYMBOL_WIFI "  Connected to %s   %s",v.ssid,v.ip);
  else if(v.ssid[0])snprintf(text,sizeof(text),LV_SYMBOL_WARNING "  Not connected. Trying %s",v.ssid);
  else snprintf(text,sizeof(text),LV_SYMBOL_WARNING "  Not connected. Choose a network.");
  p4SetText(p4WifiStatus,text); p4Tint(p4WifiStatus,v.connected?p4Pal().ok:p4Pal().warn);
  const bool scanning=v.scan==p4wifi::Scan::Running||!strcmp(p4WifiLocal,"Scanning...");
  const char *message=p4WifiLocal[0]?p4WifiLocal:v.message[0]?v.message:
    v.scan==p4wifi::Scan::Done?"Tap a network to join it. Saved ones can be forgotten.":"";
  p4SetText(p4WifiMessage,message);
  p4SetText(lv_obj_get_child(p4WifiScan,0),scanning?"Scanning...":LV_SYMBOL_REFRESH "  Scan again");
  p4Enable(p4WifiScan,!scanning&&!locked);
  p4Show(p4WifiLock,locked); p4Tint(p4WifiLock,p4Pal().warn);
  if(p4WifiConnect)p4Enable(p4WifiConnect,!locked);
  if(p4WifiEntry&&p4WifiHint&&locked)p4SetText(p4WifiHint,"Locked while moving");
}
static void p4WifiOpen(lv_event_t *) {
  if(p4WifiOverlay)return;
  if(p4Driving()){p4ShowToast("Stop the vehicle to change Wi-Fi");return;}
  p4WifiOverlay=p4Card(lv_scr_act(),0,0,1024,600,&p4StyleScreen);
  lv_obj_add_flag(p4WifiOverlay,LV_OBJ_FLAG_CLICKABLE); lv_obj_set_style_radius(p4WifiOverlay,0,0);
  lv_obj_set_style_border_width(p4WifiOverlay,0,0); lv_obj_set_style_pad_all(p4WifiOverlay,0,0);
  p4Text(p4WifiOverlay,LV_SYMBOL_WIFI "  Wi-Fi network",24,16,&lv_font_montserrat_28);
  p4Button(p4WifiOverlay,LV_SYMBOL_CLOSE "  Close",864,8,140,52,p4WifiClose);
  p4WifiLock=p4Text(p4WifiOverlay,"Locked while moving",560,20,&lv_font_montserrat_20); lv_obj_add_flag(p4WifiLock,LV_OBJ_FLAG_HIDDEN);
  p4WifiStatus=p4Text(p4WifiOverlay,"",24,76,&lv_font_montserrat_24);
  lv_label_set_long_mode(p4WifiStatus,LV_LABEL_LONG_CLIP); lv_obj_set_width(p4WifiStatus,976);
  p4WifiList=lv_obj_create(p4WifiOverlay); lv_obj_remove_style_all(p4WifiList);
  lv_obj_set_pos(p4WifiList,24,120); lv_obj_set_size(p4WifiList,976,392);
  lv_obj_set_flex_flow(p4WifiList,LV_FLEX_FLOW_COLUMN); lv_obj_set_style_pad_row(p4WifiList,8,0);
  lv_obj_set_scroll_dir(p4WifiList,LV_DIR_VER);
  p4WifiScan=p4Button(p4WifiOverlay,LV_SYMBOL_REFRESH "  Scan again",24,528,300,60,p4WifiScanClicked);
  p4WifiMessage=p4Text(p4WifiOverlay,"",344,546,&lv_font_montserrat_20,&p4StyleMuted);
  lv_label_set_long_mode(p4WifiMessage,LV_LABEL_LONG_CLIP); lv_obj_set_width(p4WifiMessage,656);
  p4WifiShownCount=0; p4WifiShownRevision=UINT32_MAX; p4WifiRowsSsid[0]=0;
  p4WifiAskScan(); p4WifiRefresh();
}
