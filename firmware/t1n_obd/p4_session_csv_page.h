#pragma once
// One screen-owned export; never generate a key just by opening or browsing.
static lv_obj_t *p4CsvButton,*p4CsvPage,*p4CsvClose,*p4CsvMetric,*p4CsvMake,*p4CsvSummary,*p4CsvAddress,*p4CsvCode,*p4CsvStatus,*p4CsvAlarm,*p4CsvQr,*p4CsvQrLabel;
static uint32_t p4CsvOwner=0,p4CsvCreated=0;
static char p4CsvKey[33]{};

static P4Snapshot p4CsvCurrent(){
  P4Snapshot s;
  portENTER_CRITICAL(&p4SnapshotLock);s=p4Snapshot;portEXIT_CRITICAL(&p4SnapshotLock);
  return s;
}
static unsigned p4CsvCountReadings(unsigned metric){
  if(metric>=P4_METRICS)return 0;
  unsigned found=0;
  for(unsigned i=0;i<p4HistoryCount;i++)if(isfinite(p4History[i][metric]))++found;
  return found;
}
static bool p4CsvHasMetric(unsigned metric){return p4CsvCountReadings(metric)>0;}
static void p4CsvShowSummary(const char *name,const char *unit,unsigned rows,unsigned readings){
  char summary[128];
  const unsigned blanks=rows-readings;
  snprintf(summary,sizeof(summary),"%s (%s): %u %s, %u blank",name,unit,readings,readings==1?"reading":"readings",blanks);
  p4SetText(p4CsvSummary,summary);
}
// The QR code opens the download directly: http://<scanner>/api/session.csv?code=<key>.
static bool p4CsvQrUrl(const char *address,const char *key,char *out,size_t n){
  static const char suffix[]="/session";
  const size_t length=strlen(address),tail=sizeof(suffix)-1;
  if(length<=tail||strcmp(address+length-tail,suffix)||strncmp(address,"http://",7))return false;
  const int written=snprintf(out,n,"%.*s/api/session.csv?code=%s",int(length-tail),address,key);
  return written>0&&size_t(written)<n;
}
static void p4CsvShowCode(const char *key){
  p4SetText(p4CsvCode,key?key:"");
  char address[80]{},url[160];
  const bool qr=key&&p4SessionCsvMailbox.getAddress(address,sizeof(address))&&p4CsvQrUrl(address,key,url,sizeof(url))&&
    lv_qrcode_update(p4CsvQr,url,strlen(url))==LV_RES_OK;
  p4AlertShow(p4CsvQr,qr);p4AlertShow(p4CsvQrLabel,qr);
}
static void p4CsvRefresh(){
  if(!p4CsvButton)return;
  const auto current=p4CsvCurrent();
  bool any=false;
  if(p4HistoryGeneration&&current.generation==p4HistoryGeneration)
    for(unsigned i=0;i<P4_METRICS&&!any;i++)any=p4CsvHasMetric(i);
  // Lives on the More page; export is a parked task.
  if(any&&!p4Driving())lv_obj_clear_state(p4CsvButton,LV_STATE_DISABLED);
  else lv_obj_add_state(p4CsvButton,LV_STATE_DISABLED);
  if(!p4CsvPage||lv_obj_has_flag(p4CsvPage,LV_OBJ_FLAG_HIDDEN))return;
  bool alarm=false;const auto alerts=p4ReadAlerts();
  for(unsigned i=0;i<alerts.count&&i<3;i++)alarm|=alerts.rows[i].active&&!alerts.rows[i].acknowledged;
  if(alarm)lv_obj_clear_flag(p4CsvAlarm,LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(p4CsvAlarm,LV_OBJ_FLAG_HIDDEN);
  const unsigned metric=lv_dropdown_get_selected(p4CsvMetric);
  const unsigned readings=any?p4CsvCountReadings(metric):0;
  const bool selected=readings>0;
  if(selected)lv_obj_clear_state(p4CsvMake,LV_STATE_DISABLED);
  else lv_obj_add_state(p4CsvMake,LV_STATE_DISABLED);
  char address[80]{};
  if(p4SessionCsvMailbox.getAddress(address,sizeof(address)))
    p4SetText(p4CsvAddress,address[0]?address:"Wi-Fi address unavailable");
  if(!p4CsvKey[0]){
    if(any&&metric<P4_METRICS)p4CsvShowSummary(p4Names[metric],p4Units[metric],p4HistoryCount,readings);
    else p4SetText(p4CsvSummary,"No session readings to export.");
    return;
  }
  const uint32_t now=millis();
  const auto state=p4SessionCsvMailbox.read(p4CsvKey,current.generation,now);
  if(state==session_csv::Access::Busy)return;
  if(state!=session_csv::Access::Ready||p4CsvOwner!=current.generation){
    p4CsvKey[0]=0;p4CsvShowCode(nullptr);p4SetText(p4CsvStatus,"Code expired or session changed. Create a new code.");return;
  }
  const uint32_t remain=session_csv::lifetimeMs-(now-p4CsvCreated);
  const uint32_t seconds=(remain+999)/1000;
  char status[96];
  snprintf(status,sizeof(status),"Code expires in %lu:%02lu.",(unsigned long)(seconds/60),(unsigned long)(seconds%60));
  p4SetText(p4CsvStatus,status);
}
static void p4CsvCloseClicked(lv_event_t *){
  p4CsvKey[0]=0;p4CsvShowCode(nullptr);
  lv_obj_add_flag(p4CsvPage,LV_OBJ_FLAG_HIDDEN);
}
static void p4CsvSelect(lv_event_t *){
  p4CsvKey[0]=0;
  p4CsvShowCode(nullptr);
  p4SetText(p4CsvStatus,p4CsvHasMetric(lv_dropdown_get_selected(p4CsvMetric))?
    "Create a code to download the selected measurement.":"No readings for this measurement.");
  p4CsvRefresh();
}
static void p4CsvCreate(lv_event_t *){
  if(!p4CsvPage||lv_obj_has_flag(p4CsvPage,LV_OBJ_FLAG_HIDDEN)||lv_obj_has_state(p4CsvMake,LV_STATE_DISABLED))return;
  char key[33];p4SessionCsvKey(key);
  const auto current=p4CsvCurrent();
  static session_csv::Snapshot snapshot;
  if(!p4SessionCsvBuildSnapshot(lv_dropdown_get_selected(p4CsvMetric),current.generation,millis(),key,snapshot)||
     !p4SessionCsvMailbox.publish(snapshot)){
    p4CsvKey[0]=0;p4CsvShowCode(nullptr);p4SetText(p4CsvStatus,"No snapshot ready. Try again.");return;
  }
  memcpy(p4CsvKey,snapshot.key,sizeof(p4CsvKey));p4CsvOwner=snapshot.owner;p4CsvCreated=snapshot.created;
  unsigned readings=0;
  for(unsigned i=0;i<snapshot.count;i++)if(isfinite(snapshot.value[i]))++readings;
  p4CsvShowSummary(snapshot.name,snapshot.unit,snapshot.count,readings);
  p4CsvShowCode(p4CsvKey);p4CsvRefresh();
}
static lv_obj_t *p4CsvAction(lv_obj_t *parent,const char *text,int x,int y,int w,int h,lv_event_cb_t run){
  lv_obj_t *button=p4Panel(parent,x,y,w,h,0x185269);
  lv_obj_set_style_opa(button,LV_OPA_40,LV_STATE_DISABLED);
  lv_obj_add_flag(button,LV_OBJ_FLAG_CLICKABLE);p4PressFeedback(button);
  lv_obj_add_event_cb(button,run,LV_EVENT_CLICKED,nullptr);
  lv_obj_center(p4Label(button,text,0,0,&lv_font_montserrat_20,0xf1f7fc));return button;
}
static void p4CsvOpen(lv_event_t *){
  if(p4Page!=P4_MORE||p4Driving()||p4Picker||lv_obj_has_state(p4CsvButton,LV_STATE_DISABLED))return;
  if(!p4CsvPage){
    p4CsvPage=p4Panel(lv_scr_act(),0,0,1024,600,0x081722);
    lv_obj_set_style_radius(p4CsvPage,0,0);lv_obj_add_flag(p4CsvPage,LV_OBJ_FLAG_CLICKABLE);
    p4Label(p4CsvPage,"Export session CSV",28,24,&lv_font_montserrat_28,0xf1f7fc);
    p4CsvAlarm=p4Label(p4CsvPage,LV_SYMBOL_WARNING "  ACTIVE ALERT",520,38,&lv_font_montserrat_20,0xff856f);
    p4CsvClose=p4CsvAction(p4CsvPage,"Close",826,18,170,56,p4CsvCloseClicked);
    p4Label(p4CsvPage,"MEASUREMENT",28,93,&lv_font_montserrat_14,0x9fb8ca);
    p4CsvMetric=lv_dropdown_create(p4CsvPage);
    lv_obj_set_pos(p4CsvMetric,28,120);lv_obj_set_size(p4CsvMetric,448,54);
    lv_obj_set_style_text_font(p4CsvMetric,&lv_font_montserrat_20,0);
    lv_obj_set_style_text_color(p4CsvMetric,lv_color_hex(0xf1f7fc),0);
    lv_obj_set_style_text_color(p4CsvMetric,lv_color_hex(0x77eee1),LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(p4CsvMetric,lv_color_hex(0x192e3d),0);
    lv_obj_set_style_border_color(p4CsvMetric,lv_color_hex(0x3d667c),0);
    p4PressFeedback(p4CsvMetric);
    // Names come from the same catalog as the dashboard and CSV.
    char options[640]{};size_t used=0;
    for(int i=0;i<P4_METRICS&&used<sizeof(options)-1;i++){
      int n=snprintf(options+used,sizeof(options)-used,"%s%s",i?"\n":"",p4Names[i]);
      if(n<0||size_t(n)>=sizeof(options)-used)break;
      used+=size_t(n);
    }
    lv_dropdown_set_options(p4CsvMetric,options);
    lv_obj_add_event_cb(p4CsvMetric,p4CsvSelect,LV_EVENT_VALUE_CHANGED,nullptr);
    p4CsvMake=p4CsvAction(p4CsvPage,"Create code",496,120,200,54,p4CsvCreate);
    p4CsvSummary=p4Label(p4CsvPage,"",28,198,&lv_font_montserrat_20,0x77eee1);
    p4Label(p4CsvPage,"On your phone, join the scanner's Wi-Fi or the same\nnetwork. Scan the code, or open this address, enter\nthe code and tap Download CSV.",28,240,&lv_font_montserrat_20,0xf1f7fc);
    p4CsvAddress=p4Label(p4CsvPage,"Wi-Fi address unavailable",28,326,&lv_font_montserrat_24,0x77eee1);
    p4Label(p4CsvPage,"DOWNLOAD CODE",28,387,&lv_font_montserrat_14,0x9fb8ca);
    p4CsvCode=p4Label(p4CsvPage,"",28,414,&lv_font_montserrat_24,0xf1d585);
    p4CsvStatus=p4Label(p4CsvPage,"",28,470,&lv_font_montserrat_20,0xb4c9d7);
    p4Label(p4CsvPage,"No microSD needed. Sampled readings, not the full log.",28,534,&lv_font_montserrat_14,0x9fb8ca);
    p4CsvQrLabel=p4Label(p4CsvPage,"SCAN TO DOWNLOAD",760,190,&lv_font_montserrat_14,0x9fb8ca);
    p4CsvQr=lv_qrcode_create(p4CsvPage,220,lv_color_hex(0x000000),lv_color_hex(0xffffff));
    lv_obj_set_pos(p4CsvQr,760,214);
    lv_obj_set_style_border_color(p4CsvQr,lv_color_hex(0xffffff),0);lv_obj_set_style_border_width(p4CsvQr,8,0);
    p4AlertShow(p4CsvQr,false);p4AlertShow(p4CsvQrLabel,false);
  }
  unsigned initial=0;
  while(initial+1<P4_METRICS&&!p4CsvHasMetric(initial))initial++;
  lv_dropdown_set_selected(p4CsvMetric,initial);
  lv_obj_clear_flag(p4CsvPage,LV_OBJ_FLAG_HIDDEN);lv_obj_move_foreground(p4CsvPage);
  p4CsvSelect(nullptr);
}
