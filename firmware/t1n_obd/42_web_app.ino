// AntLink web app. The browser UI is built from web/ (cd web && npm run build)
// and embedded gzip-compressed in webapp_generated.h. Replies are sent from the
// main loop a few KB at a time without blocking, like drive-log downloads, so
// K-line polling continues while a phone loads the app or the fault library.
// Unchanged files answer 304 from their ETag. The previous page is at /classic.
#if defined(CONFIG_IDF_TARGET_ESP32P4)
#include "webapp_generated.h"

struct WebAppSend {
  NetworkClient client; const uint8_t *data=nullptr; uint32_t left=0,lastProgressMs=0;
  char head[384]; size_t headLen=0,headOff=0; bool active=false;
};
static WebAppSend webAppSends[4];

static void webAppStop(WebAppSend &s){s.client.stop();s.active=false;s.data=nullptr;s.left=0;}

// Takes over the current request's connection. Returns false when every slot
// is busy; the caller then answers in the ordinary blocking way.
static bool webAppQueue(const uint8_t *data,uint32_t len,const char *type,bool gzip,const char *cache,const char *etag){
  WebAppSend *slot=nullptr;
  for(auto &s:webAppSends)if(!s.active){slot=&s;break;}
  if(!slot)return false;
  const int n=snprintf(slot->head,sizeof(slot->head),
    "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %lu\r\n%sCache-Control: %s\r\nETag: %s\r\nConnection: close\r\n\r\n",
    type,(unsigned long)len,gzip?"Content-Encoding: gzip\r\n":"",cache,etag);
  if(n<=0||size_t(n)>=sizeof(slot->head))return false;
  slot->headLen=size_t(n);slot->headOff=0;slot->data=data;slot->left=len;
  slot->client=web.client();web.client()=NetworkClient();
  slot->active=true;slot->lastProgressMs=millis();
  return true;
}

void webAppSendTick(){
  const uint32_t start=millis();
  for(auto &s:webAppSends){
    if(!s.active)continue;
    while(uint32_t(millis()-start)<8){
      const bool head=s.headOff<s.headLen;
      if(!head&&!s.left){webAppStop(s);break;}
      const uint8_t *p=head?(const uint8_t*)s.head+s.headOff:s.data;
      const size_t want=head?s.headLen-s.headOff:std::min<uint32_t>(s.left,4096);
      const int sent=::send(s.client.fd(),p,want,MSG_DONTWAIT);
      if(sent>0){
        if(head)s.headOff+=size_t(sent);else{s.data+=sent;s.left-=uint32_t(sent);}
        s.lastProgressMs=millis();continue;
      }
      if(sent<0&&(errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR))break;
      webAppStop(s);break;
    }
    if(s.active&&uint32_t(millis()-s.lastProgressMs)>20000u)webAppStop(s);
  }
}

static void webAppServe(const WebAppAsset &a){
  if(web.header("If-None-Match")==a.etag){
    web.sendHeader("ETag",a.etag);web.sendHeader("Cache-Control",a.cache);web.send(304);return;
  }
  if(webAppQueue(a.data,a.len,a.type,true,a.cache,a.etag))return;
  web.sendHeader("Cache-Control",a.cache);web.sendHeader("ETag",a.etag);web.sendHeader("Content-Encoding","gzip");
  web.send_P(200,a.type,(const char*)a.data,a.len);
}

void webAppServeIndex(){webAppServe(WEBAPP_ASSETS[0]);}

// The loaded fault library, for the browser's code descriptions and guided
// procedures. Sent from the copy already in PSRAM (a replaced pack's memory is
// kept, so the buffer stays valid for the whole transfer).
static void dtcPackFileSend(){
  const dtc_pack::Pack p=dtcPackRead();
  if(!p.ready()){web.sendHeader("Cache-Control","no-store");web.send(404,"application/json","{\"error\":\"Fault library not installed\"}");return;}
  char etag[70];snprintf(etag,sizeof(etag),"\"%s\"",dtcPackSha);
  if(web.header("If-None-Match")==etag){web.sendHeader("ETag",etag);web.send(304);return;}
  if(webAppQueue(p.base,uint32_t(p.size),"application/octet-stream",false,"no-cache",etag))return;
  web.sendHeader("Cache-Control","no-store");
  web.send(503,"application/json","{\"error\":\"Scanner busy sending files. Try again shortly.\"}");
}

void webAppRoutes(){
  for(size_t i=0;i<WEBAPP_ASSET_COUNT;i++){
    const WebAppAsset *a=&WEBAPP_ASSETS[i];
    if(!strcmp(a->path,"/"))continue;  // "/" is registered with the classic fallback in setupRoutes
    web.on(a->path,HTTP_GET,[a]{webAppServe(*a);});
  }
  web.on("/api/dtc-pack/file",HTTP_GET,dtcPackFileSend);
}
#else
void webAppSendTick(){}
void webAppRoutes(){}
#endif
