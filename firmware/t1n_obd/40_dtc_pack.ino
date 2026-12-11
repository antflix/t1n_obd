// Fault-reference pack: every module's code descriptions and the imported
// troubleshooting procedures (dtc_pack.h, scripts/build_dtc_pack.py).
// Kept at /dtc/pack.bin in internal flash (a card's copy is used, and copied
// over, when internal flash has none) and read into PSRAM once, so the
// touchscreen looks codes up without touching storage.
//
// Upload: scripts/build_dtc_pack.py --upload sends it in 16 KB requests
// (begin, chunk..., commit) so the main loop keeps the K-line sessions alive
// between them. A new pack replaces the old one only after its size, SHA-256
// and full structure check pass.
#include <mbedtls/sha256.h>
#include "dtc_pack.h"

static constexpr uint32_t DTC_PACK_MAX=4UL*1048576UL;
static const char DTC_PACK_PATH[]="/dtc/pack.bin", DTC_PACK_PART[]="/dtc/pack.part";
// The display task reads the published pack; the main task only swaps it.
// A replaced pack's memory is kept, since the display may still be reading it.
static dtc_pack::Pack dtcPackShared;
static portMUX_TYPE dtcPackLock=portMUX_INITIALIZER_UNLOCKED;
static String dtcPackError="Fault reference not installed";
static String dtcPackFrom="";
static uint32_t dtcPackBytes=0;
static char dtcPackSha[65]="";

dtc_pack::Pack dtcPackRead(){
  portENTER_CRITICAL(&dtcPackLock);const dtc_pack::Pack p=dtcPackShared;portEXIT_CRITICAL(&dtcPackLock);
  return p;
}
static void dtcPackPublish(const dtc_pack::Pack &p){
  portENTER_CRITICAL(&dtcPackLock);dtcPackShared=p;portEXIT_CRITICAL(&dtcPackLock);
}
static void dtcPackHex(const uint8_t *digest,char *out){
  static const char hex[]="0123456789abcdef";
  for(int i=0;i<32;i++){out[i*2]=hex[digest[i]>>4];out[i*2+1]=hex[digest[i]&15];}
  out[64]=0;
}
// Reads and checks a pack file; on success it becomes the published pack.
static bool dtcPackLoadFrom(fs::FS &fs,const char *path,const char *label){
  File f=fs.open(path,FILE_READ);
  if(!f){dtcPackError="Fault reference not installed";return false;}
  const size_t size=f.size();
  if(size<sizeof(dtc_pack::Header)||size>DTC_PACK_MAX){f.close();dtcPackError="Fault reference has an invalid size";return false;}
  uint8_t *buf=(uint8_t*)heap_caps_malloc(size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!buf){f.close();dtcPackError="No PSRAM for the fault reference";return false;}
  size_t got=0;
  while(got<size){const int n=f.read(buf+got,std::min<size_t>(size-got,8192));if(n<=0)break;got+=size_t(n);}
  f.close();
  const char *why="";
  const dtc_pack::Pack p=got==size?dtc_pack::open(buf,size,&why):dtc_pack::Pack{};
  if(!p.ready()){heap_caps_free(buf);dtcPackError=String("Fault reference rejected: ")+(got==size?why:"read failed");return false;}
  uint8_t digest[32];mbedtls_sha256(buf,size,digest,0);dtcPackHex(digest,dtcPackSha);
  dtcPackPublish(p);dtcPackBytes=size;dtcPackFrom=label;dtcPackError="";
  return true;
}
void dtcPackLoad(){
  if(flashStoreReady()&&FFat.exists(DTC_PACK_PATH)&&dtcPackLoadFrom(FFat,DTC_PACK_PATH,"internal flash"))return;
  if(sdCardReady()&&SD.exists(DTC_PACK_PATH))dtcPackLoadFrom(SD,DTC_PACK_PATH,"microSD");
}

// ---------------------------------------------------------------------------
// Upload: begin?size=&sha256=, chunk?offset= (multipart, in order), commit.
struct DtcPackUpload { bool active=false; uint32_t size=0,written=0; char sha[65]=""; File file; String error; };
static DtcPackUpload dtcUpload;
static void dtcPackJson(int code,const String &body){web.sendHeader("Cache-Control","no-store");web.send(code,"application/json",body);}
static void dtcPackFail(int code,const String &why){
  if(dtcUpload.file)dtcUpload.file.close();
  dtcUpload.active=false;store().remove(DTC_PACK_PART);
  dtcPackJson(code,"{\"ok\":false,\"error\":\""+jsonEscape(why)+"\"}");
}
static void dtcPackBegin(){
  const String size=web.arg("size"),sha=web.arg("sha256");
  const uint32_t n=strtoul(size.c_str(),nullptr,10);
  if(!storeReady()){dtcPackJson(503,"{\"ok\":false,\"error\":\"No storage is mounted\"}");return;}
  if(n<sizeof(dtc_pack::Header)||n>DTC_PACK_MAX||sha.length()!=64){dtcPackJson(400,"{\"ok\":false,\"error\":\"Give size and sha256\"}");return;}
  for(char c:sha)if(!((c>='0'&&c<='9')||(c>='a'&&c<='f'))){dtcPackJson(400,"{\"ok\":false,\"error\":\"sha256 must be lowercase hex\"}");return;}
  if(dtcUpload.file)dtcUpload.file.close();
  if(!store().exists("/dtc"))store().mkdir("/dtc");
  store().remove(DTC_PACK_PART);
  dtcUpload=DtcPackUpload{};
  dtcUpload.file=store().open(DTC_PACK_PART,FILE_WRITE);
  if(!dtcUpload.file){dtcPackJson(500,"{\"ok\":false,\"error\":\"Cannot create the upload file\"}");return;}
  dtcUpload.active=true;dtcUpload.size=n;strncpy(dtcUpload.sha,sha.c_str(),64);dtcUpload.sha[64]=0;
  dtcPackJson(200,"{\"ok\":true,\"storage\":\""+String(storeName())+"\"}");
}
static void dtcPackChunkData(){
  HTTPUpload &u=web.upload();
  DtcPackUpload &d=dtcUpload;
  if(u.status==UPLOAD_FILE_START){
    d.error="";
    if(!d.active){d.error="Start the upload first";return;}
    if(strtoul(web.arg("offset").c_str(),nullptr,10)!=d.written)d.error="Chunk offset differs from "+String(d.written);
  }else if(u.status==UPLOAD_FILE_WRITE){
    if(d.error.length()||!d.active)return;
    if(d.written+u.currentSize>d.size){d.error="More data than the announced size";return;}
    if(d.file.write(u.buf,u.currentSize)!=u.currentSize){d.error=String(storeName())+" write failed";return;}
    d.written+=u.currentSize;
  }else if(u.status==UPLOAD_FILE_ABORTED){d.error="Chunk aborted";}
}
static void dtcPackChunk(){
  if(dtcUpload.error.length()){
    // A wrong offset can be retried; a write failure ends the upload.
    if(dtcUpload.error.startsWith("Chunk offset")){dtcPackJson(409,"{\"ok\":false,\"error\":\""+jsonEscape(dtcUpload.error)+"\",\"written\":"+String(dtcUpload.written)+"}");return;}
    dtcPackFail(400,dtcUpload.error);return;
  }
  dtcPackJson(200,"{\"ok\":true,\"written\":"+String(dtcUpload.written)+"}");
}
static void dtcPackCommit(){
  DtcPackUpload &d=dtcUpload;
  if(!d.active){dtcPackJson(400,"{\"ok\":false,\"error\":\"No upload in progress\"}");return;}
  d.file.flush();d.file.close();
  if(d.written!=d.size){dtcPackFail(400,"Upload is "+String(d.written)+" of "+String(d.size)+" bytes");return;}
  // Check the SHA-256 from storage, then the structure while loading.
  File f=store().open(DTC_PACK_PART,FILE_READ);
  if(!f){dtcPackFail(500,"Cannot read the upload back");return;}
  mbedtls_sha256_context ctx;mbedtls_sha256_init(&ctx);mbedtls_sha256_starts(&ctx,0);
  static uint8_t buf[4096];
  for(int n;(n=f.read(buf,sizeof(buf)))>0;)mbedtls_sha256_update(&ctx,buf,n);
  f.close();
  uint8_t digest[32];char hex[65];mbedtls_sha256_finish(&ctx,digest);mbedtls_sha256_free(&ctx);dtcPackHex(digest,hex);
  if(strcmp(hex,d.sha)!=0){dtcPackFail(400,"SHA-256 differs; nothing was replaced");return;}
  const String previousError=dtcPackError;
  if(!dtcPackLoadFrom(store(),DTC_PACK_PART,storeName())){const String why=dtcPackError;dtcPackError=previousError;dtcPackFail(400,why);return;}
  store().remove(DTC_PACK_PATH);
  if(!store().rename(DTC_PACK_PART,DTC_PACK_PATH)){d.active=false;dtcPackJson(500,"{\"ok\":false,\"error\":\"Loaded, but could not be saved for the next start\"}");return;}
  d.active=false;
  activity("Fault reference installed: "+String(dtcPackBytes/1024)+" KB on "+storeName());
  dtcPackJson(200,"{\"ok\":true,\"bytes\":"+String(dtcPackBytes)+",\"sha256\":\""+String(dtcPackSha)+"\"}");
}
static void dtcPackStatus(){
  const dtc_pack::Pack p=dtcPackRead();
  String out="{\"loaded\":"+String(p.ready()?"true":"false")+",\"error\":\""+jsonEscape(dtcPackError)+"\"";
  if(p.ready()){
    uint32_t records=0,guides=0;
    for(uint32_t i=0;i<p.familyCount();i++){records+=p.family(i).recordCount;guides+=p.family(i).guideCount;}
    out+=",\"from\":\""+jsonEscape(dtcPackFrom)+"\",\"bytes\":"+String(dtcPackBytes)+",\"sha256\":\""+String(dtcPackSha)+"\""
      +",\"families\":"+String(p.familyCount())+",\"codes\":"+String(records)+",\"codeGuides\":"+String(guides)
      +",\"procedures\":"+String(p.procedureCount())+",\"source\":\""+jsonEscape(p.source())+"\"";
  }
  dtcPackJson(200,out+",\"upload\":{\"active\":"+String(dtcUpload.active?"true":"false")+",\"written\":"+String(dtcUpload.written)+",\"size\":"+String(dtcUpload.size)+"}}");
}
void dtcPackRoutes(){
  web.on("/api/dtc-pack",HTTP_GET,dtcPackStatus);
  web.on("/api/dtc-pack/begin",HTTP_POST,dtcPackBegin);
  web.on("/api/dtc-pack/chunk",HTTP_POST,dtcPackChunk,dtcPackChunkData);
  web.on("/api/dtc-pack/commit",HTTP_POST,dtcPackCommit);
}
