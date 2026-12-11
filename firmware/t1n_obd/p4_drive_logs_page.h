#pragma once
// Touchscreen shortcut to the existing local, read-only drive archive.
static lv_obj_t *p4DriveLogsButton,*p4DriveLogsPage,*p4DriveLogsBack,*p4DriveLogsUrl,*p4DriveLogsQr;
static char p4DriveLogsShown[80]{};

static bool p4DriveLogsLink(const char *source,char *url,size_t size){
  // Reuse the numeric station/AP address already published by the main loop.
  unsigned a,b,c,d; int end=0;
  if(sscanf(source,"http://%3u.%3u.%3u.%3u/session%n",&a,&b,&c,&d,&end)!=4||
      !end||source[end]||!a||a==127||a>223||b>255||c>255||d>255)return false;
  const int n=snprintf(url,size,"http://%u.%u.%u.%u/drives",a,b,c,d);
  return n>0&&size_t(n)<size;
}

static void p4DriveLogsClose(lv_event_t *){
  if(!p4DriveLogsPage)return;
  lv_obj_del(p4DriveLogsPage);
  p4DriveLogsPage=p4DriveLogsBack=p4DriveLogsUrl=p4DriveLogsQr=nullptr;
  p4DriveLogsShown[0]=0;
}

static void p4DriveLogsRefresh(){
  if(!p4DriveLogsPage)return;
  if(p4Driving()){p4DriveLogsClose(nullptr);return;}
  char address[80]{},url[80]{};
  if(!p4SessionCsvMailbox.getAddress(address,sizeof(address)))return;
  const bool available=p4DriveLogsLink(address,url,sizeof(url));
  if(!available)url[0]=0;
  if(!strcmp(url,p4DriveLogsShown))return;
  snprintf(p4DriveLogsShown,sizeof(p4DriveLogsShown),"%s",url);
  p4SetText(p4DriveLogsUrl,available?url:"Wi-Fi address unavailable");
  p4Show(p4DriveLogsQr,available&&lv_qrcode_update(p4DriveLogsQr,url,strlen(url))==LV_RES_OK);
}

static void p4DriveLogsOpen(lv_event_t *){
  if(p4Driving()||p4DriveLogsPage)return;
  p4DriveLogsPage=p4Card(lv_scr_act(),0,0,1024,600,&p4StyleScreen);
  lv_obj_add_flag(p4DriveLogsPage,LV_OBJ_FLAG_CLICKABLE);
  p4DriveLogsBack=p4Button(p4DriveLogsPage,LV_SYMBOL_LEFT "  Back",866,24,130,54,p4DriveLogsClose);
  p4Text(p4DriveLogsPage,"Drive logs",32,29,&lv_font_montserrat_28);
  p4Text(p4DriveLogsPage,"Drive log archive",32,105,&lv_font_montserrat_20,&p4StyleMuted);
  p4Text(p4DriveLogsPage,"Open saved drives on your phone.\nDownload a full-drive CSV or the trip summary.",32,160,&lv_font_montserrat_20);
  p4Text(p4DriveLogsPage,"Join the scanner's Wi-Fi or the same network.\nScan the code or enter the address below.",32,260,&lv_font_montserrat_20);
  p4DriveLogsUrl=p4Text(p4DriveLogsPage,"Wi-Fi address unavailable",32,345,&lv_font_montserrat_20);
  p4DriveLogsQr=lv_qrcode_create(p4DriveLogsPage,220,lv_color_hex(0),lv_color_hex(0xffffff));
  lv_obj_set_pos(p4DriveLogsQr,744,185);
  lv_obj_set_style_border_color(p4DriveLogsQr,lv_color_hex(0xffffff),0);
  lv_obj_set_style_border_width(p4DriveLogsQr,8,0);
  p4Show(p4DriveLogsQr,false);
  p4DriveLogsRefresh();
}
