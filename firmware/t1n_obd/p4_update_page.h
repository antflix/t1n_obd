#pragma once
// Touchscreen software update (More -> Software update). It opens by itself
// when a check finds a new version and the van is stopped; "Later" hides it
// until the next wake-up. The loop owns the network work (92_self_update.ino);
// this page only draws self_update_bridge.h and queues asks.
#include "self_update_bridge.h"
static bool p4ModalOpen();

static lv_obj_t *p4UpdOverlay,*p4UpdStatus,*p4UpdNotes,*p4UpdBar,*p4UpdLock,*p4UpdNow,*p4UpdLater,*p4UpdCheck;
static uint32_t p4UpdShownRevision=UINT32_MAX;

static void p4UpdateClose(lv_event_t *) {
  if(!p4UpdOverlay)return;
  selfupdate::View v; selfUpdateRead(v);
  if(v.state==selfupdate::State::Available&&!v.dismissed)selfUpdateEnqueue(selfupdate::Ask::Later);
  lv_obj_del(p4UpdOverlay);
  p4UpdOverlay=p4UpdStatus=p4UpdNotes=p4UpdBar=p4UpdLock=p4UpdNow=p4UpdLater=p4UpdCheck=nullptr;
}
static void p4UpdateNowClicked(lv_event_t *) {
  if(p4Driving()){p4ShowToast("Stop the van to install the update");return;}
  if(!selfUpdateEnqueue(selfupdate::Ask::Install))p4ShowToast("Still working on the last request. If this lasts, unplug the scanner for 10 s.");
}
static void p4UpdateCheckClicked(lv_event_t *) {
  if(!selfUpdateEnqueue(selfupdate::Ask::Check))p4ShowToast("Busy. Try again.");
}
static void p4UpdateRefresh() {
  if(!p4UpdOverlay)return;
  selfupdate::View v; selfUpdateRead(v);
  const bool locked=p4Driving();
  using S=selfupdate::State;
  const bool offer=v.state==S::Available,busy=v.state==S::Downloading||v.state==S::Restarting||v.state==S::Checking;
  if(v.revision!=p4UpdShownRevision){
    p4UpdShownRevision=v.revision;
    char status[160];
    if(v.state==S::Downloading)snprintf(status,sizeof(status),"Downloading %s...  %u%%",v.latest,unsigned(v.percent));
    else if(offer)snprintf(status,sizeof(status),"Version %s is ready to install.",v.latest);
    else snprintf(status,sizeof(status),"%s",v.message[0]?v.message:"Tap Check for updates.");
    p4SetText(p4UpdStatus,status);
    p4Tint(p4UpdStatus,v.state==S::Failed?p4Pal().warn:offer||v.state==S::Restarting?p4Pal().ok:p4Pal().text);
    char notes[1000]; size_t at=0; notes[0]=0;
    auto add=[&](const char *format,const char *text){
      if(at<sizeof(notes)){const int n=snprintf(notes+at,sizeof(notes)-at,format,text);if(n>0)at+=size_t(n);}
    };
    if((offer||busy)&&v.notes){
      add("What's new in %s:\n",v.latest);
      for(int i=0;i<v.notes;i++)add("-  %s\n",v.note[i]);
    }
    // A failed download leaves the offer up with its reason underneath.
    if(offer&&v.message[0]&&strcmp(v.message,"A new version is ready to install."))add(at?"\n%s":"%s",v.message);
    p4SetText(p4UpdNotes,notes);
    lv_bar_set_value(p4UpdBar,v.percent,LV_ANIM_OFF);
  }
  p4Show(p4UpdBar,v.state==S::Downloading||v.state==S::Restarting);
  p4Show(p4UpdNow,offer); p4Show(p4UpdLater,offer); p4Show(p4UpdCheck,!offer&&!busy);
  p4Enable(p4UpdNow,!locked);
  p4Show(p4UpdLock,offer&&locked); p4Tint(p4UpdLock,p4Pal().warn);
}
static void p4UpdateOpen(lv_event_t *) {
  if(p4UpdOverlay)return;
  p4UpdOverlay=p4Card(lv_scr_act(),0,0,1024,600,&p4StyleScreen);
  lv_obj_add_flag(p4UpdOverlay,LV_OBJ_FLAG_CLICKABLE); lv_obj_set_style_radius(p4UpdOverlay,0,0);
  lv_obj_set_style_border_width(p4UpdOverlay,0,0); lv_obj_set_style_pad_all(p4UpdOverlay,0,0);
  p4Text(p4UpdOverlay,LV_SYMBOL_DOWNLOAD "  Software update",24,16,&lv_font_montserrat_28);
  p4Button(p4UpdOverlay,LV_SYMBOL_CLOSE "  Close",864,8,140,52,p4UpdateClose);
  char installed[96]; snprintf(installed,sizeof(installed),"Installed: %s",FIRMWARE_VERSION);
  p4Text(p4UpdOverlay,installed,24,70,&lv_font_montserrat_20,&p4StyleMuted);
  p4UpdStatus=p4Text(p4UpdOverlay,"",24,106,&lv_font_montserrat_24);
  lv_label_set_long_mode(p4UpdStatus,LV_LABEL_LONG_WRAP); lv_obj_set_width(p4UpdStatus,976);
  p4UpdBar=lv_bar_create(p4UpdOverlay); lv_obj_set_pos(p4UpdBar,24,150); lv_obj_set_size(p4UpdBar,976,14);
  lv_bar_set_range(p4UpdBar,0,100); lv_obj_clear_flag(p4UpdBar,LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_bg_color(p4UpdBar,lv_color_hex(p4Pal().raised),LV_PART_MAIN);
  lv_obj_set_style_bg_color(p4UpdBar,lv_color_hex(p4Pal().accent),LV_PART_INDICATOR);
  lv_obj_set_style_radius(p4UpdBar,4,LV_PART_MAIN); lv_obj_set_style_radius(p4UpdBar,4,LV_PART_INDICATOR);
  lv_obj_add_flag(p4UpdBar,LV_OBJ_FLAG_HIDDEN);
  lv_obj_t *box=p4Card(p4UpdOverlay,24,180,976,320,&p4StyleRaised);
  lv_obj_set_scroll_dir(box,LV_DIR_VER);
  p4UpdNotes=p4Text(box,"",20,16,&lv_font_montserrat_20);
  lv_label_set_long_mode(p4UpdNotes,LV_LABEL_LONG_WRAP); lv_obj_set_width(p4UpdNotes,930);
  p4UpdLater=p4Button(p4UpdOverlay,"Later",24,520,260,64,p4UpdateClose);
  p4UpdLock=p4Text(p4UpdOverlay,"Stop the van to install",300,540,&lv_font_montserrat_20);
  p4UpdNow=p4Button(p4UpdOverlay,LV_SYMBOL_DOWNLOAD "  Update now",680,520,320,64,p4UpdateNowClicked);
  p4UpdCheck=p4Button(p4UpdOverlay,LV_SYMBOL_REFRESH "  Check for updates",24,520,360,64,p4UpdateCheckClicked);
  p4UpdShownRevision=UINT32_MAX;
  p4UpdateRefresh();
}
// Opens the offer by itself once per version and wake-up, never over another
// screen or while moving. Also announces a confirmed or undone update once.
static void p4UpdateTick() {
  selfupdate::View v; selfUpdateRead(v);
  static bool wasPending=false,toldRollback=false;
  if(wasPending&&!v.pendingVerify&&!v.rolledBack[0]){char t[80];snprintf(t,sizeof(t),LV_SYMBOL_OK "  Updated to %s",FIRMWARE_VERSION);p4ShowToast(t);}
  wasPending=v.pendingVerify;
  if(v.rolledBack[0]&&!toldRollback){toldRollback=true;char t[96];snprintf(t,sizeof(t),LV_SYMBOL_WARNING "  Update %s failed to start; kept this version",v.rolledBack);p4ShowToast(t);}
  if(!p4UpdOverlay&&v.state==selfupdate::State::Available&&!v.dismissed&&!p4Driving()&&!p4ModalOpen())p4UpdateOpen(nullptr);
  p4UpdateRefresh();
}
