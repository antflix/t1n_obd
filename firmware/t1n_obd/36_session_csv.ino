// Separate from raw SD journal and saved-series browser exports. No SD, UTC,
// transport requests, diagnostics, or GUI calls are made by these handlers.
void sessionCsvNewConnection(){
#if defined(CONFIG_IDF_TARGET_ESP32P4)
 p4SessionCsvAdmittedAt=millis();
 if(p4SessionCsvConnection==UINT32_MAX)p4SessionCsvConnection=0;
 else if(p4SessionCsvConnection)++p4SessionCsvConnection;
#endif
}
#if defined(CONFIG_IDF_TARGET_ESP32P4)
#ifndef SESSION_CSV_HOST_TEST
#include <lwip/sockets.h>
#include <errno.h>
#endif
#include "session_csv_transfer.h"
struct P4SessionCsvSocket {
 static int write(NetworkClient &client,const char *data,size_t size){return ::send(client.fd(),data,size,MSG_DONTWAIT);}
 static bool wouldBlock(){return errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR;}
};
static session_csv::Transfers<NetworkClient,P4SessionCsvSocket,decltype(p4SessionCsvMailbox)> p4SessionCsvTransfers(p4SessionCsvMailbox);
static const char P4_SESSION_CSV_PAGE[]=R"PAGE(<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Session CSV</title><style>body{font:18px system-ui;max-width:38em;margin:2em auto;padding:1em;background:#081722;color:#f1f7fc}input,button{font:inherit;padding:1em;max-width:100%;box-sizing:border-box}input{width:100%}a{color:#77eee1}</style><h1>Download session CSV</h1><p>On the scanner: More &rarr; Export session CSV. Choose a measurement and tap Create code, then scan the QR code or enter the code below.</p><p>This downloads the selected metric and exact retained snapshot shown at export. US display units and elapsed seconds, without UTC. Blanks are gaps. The cache may be thinned; this is not a full-resolution raw log.</p><form action="/api/session.csv" method="get"><label>Enter the 32-character code shown on the scanner<input name="code" required pattern="[0-9a-f]{32}" minlength="32" maxlength="32" autocomplete="off" autocapitalize="none" spellcheck="false"></label><button>Download CSV</button></form><p>Codes expire after 5 minutes. A new export or reconnect invalidates the old code. If unavailable, create a new export on the scanner.</p><a href="/">Scanner Web UI</a></html>)PAGE";
static void sessionCsvReply(int code,const char *type,const char *body,const session_csv::Snapshot *snapshot){
 // Retain our own socket reference; let WebServer accept the next request.
 // Do not use WebServer::send/NetworkClient::write (they can wait for seconds).
 NetworkClient client=web.client();web.client()=NetworkClient();
 if(!p4SessionCsvTransfers.start(client,code,type,body,millis(),snapshot)){
  static const char busy[]="HTTP/1.1 503 Service Unavailable\r\nContent-Length: 16\r\nCache-Control: no-store\r\nConnection: close\r\n\r\nTransfer busy.\r\n";
  P4SessionCsvSocket::write(client,busy,sizeof(busy)-1);client.stop();
 }
}
static void sessionCsvHandle(bool page){
 if(web.method()!=HTTP_GET){sessionCsvReply(405,"text/plain","Use GET.\r\n",nullptr);return;}
 if(page){
  if(web.args()){sessionCsvReply(400,"text/plain","No page arguments expected.\r\n",nullptr);return;}
  sessionCsvReply(200,"text/html; charset=utf-8",P4_SESSION_CSV_PAGE,nullptr);return;
 }
 if(web.args()!=1||web.argName(0)!="code"||web.arg(0).length()!=32||!session_csv::validKey(web.arg(0).c_str())){
  sessionCsvReply(400,"text/plain","Use the code shown by Export CSV.\r\n",nullptr);return;
 }
 // Static scratch is main-task owned; start copies it before returning.
 static session_csv::Snapshot copy;
 const auto access=p4SessionCsvMailbox.read(web.arg(0).c_str(),p4SessionCsvConnection,millis(),&copy);
 if(access==session_csv::Access::Busy){sessionCsvReply(503,"text/plain","Snapshot busy; retry.\r\n",nullptr);return;}
 if(access!=session_csv::Access::Ready){sessionCsvReply(410,"text/plain","Data unavailable: code expired, replaced or session changed. Create a new export.\r\n",nullptr);return;}
 sessionCsvReply(200,"text/csv; charset=utf-8","",&copy);
}
static void sessionCsvRoutes(){
 web.on("/session",HTTP_ANY,[]{sessionCsvHandle(true);});
 web.on("/api/session.csv",HTTP_ANY,[]{sessionCsvHandle(false);});
}
static void sessionCsvTick(){
 p4SessionCsvTransfers.tick(p4SessionCsvConnection,millis());
#ifndef SESSION_CSV_HOST_TEST
 static uint32_t lastAddressAt=0;
 static bool published=false;
 if(published&&uint32_t(millis()-lastAddressAt)<1000)return;
 // Numeric scanner address only; never use Host, localhost, or a remote origin.
 char address[80];const auto ip=WiFi.status()==WL_CONNECTED?WiFi.localIP():WiFi.softAPIP();
 if(ip[0]&&ip[0]!=127)snprintf(address,sizeof(address),"http://%s/session",ip.toString().c_str());
 else snprintf(address,sizeof(address),"Wi-Fi address unavailable");
 if(p4SessionCsvMailbox.setAddress(address)){published=true;lastAddressAt=millis();}
#endif
}
#endif
