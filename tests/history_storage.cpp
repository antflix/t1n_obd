// Native regression tests run the production SD history code on a faultable FS.
#include <cassert>
#include <iostream>
#include <cstdlib>
#include "FS.h"
fs::FS SD;
uint32_t ticks=100000;
uint32_t millis(){return ticks;}
unsigned clockRequests=0;
void configTime(int,int,const char*,const char*){clockRequests++;}
bool cardReady=true,busy=false,jobConnect=false,diagnosticSession=true,livePolling=true;
int activeModule=0,persisted=0;
bool storeReady(){return cardReady;}
fs::FS &store(){return SD;}
const char *storeName(){return "microSD";}
struct ValueState {bool valid=true;double value=1;String text="1",unit="V";uint32_t updatedMs=ticks;};
bool stale(const ValueState&v){return ticks-v.updatedMs>24000;}
void historyObserveSensors(){}
String jsonEscape(const String&s){return s;}
void monitorPersistedSample(uint8_t){persisted++;}
constexpr size_t CONTENT_LENGTH_UNKNOWN=~size_t(0);
struct Web {std::map<String,String> args;String arg(const char *name){return args[name];}int code=0;String body;size_t contentLength=0,chunks=0;bool terminated=false;uint32_t chunkDelayMs=0;
 void sendHeader(const char*,const char*){}void setContentLength(size_t length){contentLength=length;}
 void send(int c,const char*,const String&b){code=c;body=b;chunks=0;terminated=false;}
 void sendContent(const char*s,size_t n){
  assert(code==200&&contentLength==CONTENT_LENGTH_UNKNOWN&&!terminated&&n<=256);
  body.append(s,n);chunks++;ticks+=chunkDelayMs;
 }
 void sendContent(const char*s){assert(!*s&&!terminated);terminated=true;}
}web;
#include <time.h>
time_t testEpoch=1793300000;
time_t fakeTime(time_t*){return testEpoch;}
#define time fakeTime
#include "36_history.ino"
#undef time
#include "p4_saved_trend_job.h"
#include "p4_saved_trend_mailbox.h"

void query(uint8_t module,const String&id,const String&range){
 historyDataSend(module,id,range);
 if(web.code==202){
   for(unsigned i=0;i<10000&&!hQueryState.ready;i++)historyQueryTick();
   historyDataSend(module,id,range);
 }
}
HistoryRecord make(unsigned n,uint32_t epoch=0){
 auto a=historyMake(historyKey(0,"rpm"),epoch?epoch:1760000000+n,n,n,n,1);a.serial=n;return a;
}
void resetRings(){
 SD.files.clear();hRings[0]=HistoryRing{"/hist_now.dat",32000};
 hRings[1]=HistoryRing{"/hist_15m.dat",32000};hRings[2]=HistoryRing{"/hist_day.dat",16000};
 hQueryState=HistoryQuery();
}
int main(){
 // Missing SD is a visible failure; no other filesystem exists in this test.
 cardReady=false;historyBegin();assert(!hReady&&clockRequests==1);query(0,"rpm","24h");
 assert(web.code==503&&web.body.find("HISTORY_UNAVAILABLE")!=String::npos);
 cardReady=true;SD.failMkdir=true;historyBegin();assert(!hReady);SD.failMkdir=false;
 historyBegin();assert(hReady);
 query(0,"rpm","24h");assert(web.code==200&&web.body.find("\"count\":0")!=String::npos);
 HistoryRing r={"/test",2};auto a=make(1),b=make(2),c=make(3);
 assert(historyWrite(r,r.next,a,true));assert(historyWrite(r,r.next,b,true));assert(historyWrite(r,r.next,c,true));
 assert(r.used==2&&r.next==1);HistoryRing restored={"/test",2};historyRecover(restored);assert(restored.next==1&&restored.serial==4);
 auto &bytes=SD.files["/t1nlogs/test"];bytes[sizeof(HistoryRecord)+9]^=0x55;
 historyRecover(restored);assert(hCorruptRecords==1);HistoryRecord read;
 assert(historyRead(restored,0,read)&&read.serial==3);assert(!historyRead(restored,1,read));
 // A partially written tail is overwritten at the record boundary, never appended misaligned.
 HistoryRing tail={"/tail",3};a=make(1);assert(historyWrite(tail,0,a,true));
 SD.files["/t1nlogs/tail"].insert(SD.files["/t1nlogs/tail"].end(),11,0x88);
 HistoryRing recovered={"/tail",3};historyRecover(recovered);assert(recovered.used==1);
 b=make(2);assert(historyWrite(recovered,1,b,true));assert(historyRead(recovered,1,read)&&read.serial==2);
 SD.failOpen=true;ticks+=30001;c=make(3);auto errors=hWriteErrors;
 assert(!historyWrite(recovered,2,c,true));assert(hWriteErrors==errors+1);SD.failOpen=false;
 assert(!historyWrite(recovered,2,c,true));ticks+=30001;SD.shortWrite=true;
 assert(!historyWrite(recovered,2,c,true));SD.shortWrite=false;ticks+=30001;
 assert(historyWrite(recovered,2,c,true));assert(hError.empty());
 // Each received ECU sample contributes exactly once, independently of UI requests.
 ValueState value;historyObserve("battery",value);auto count=hSensors[0].qCount;
 historyObserve("battery",value);assert(hSensors[0].qCount==count);
 ticks++;value.updatedMs=ticks;historyObserve("battery",value);assert(hSensors[0].qCount==count+1);
 // Failed aggregate writes retain the exact pending count and sum for retry.
 HistorySensor aggregate;aggregate.key=historyKey(0,"aggregate");
 aggregate.quarter=(uint32_t)testEpoch-1000;aggregate.qMin=1;aggregate.qMax=3;
 aggregate.qCount=2;aggregate.qSum=4;
 SD.failOpen=true;historyCloseQuarter(aggregate);assert(aggregate.qCount==2&&aggregate.qSum==4);
 SD.failOpen=false;ticks+=30001;historyCloseQuarter(aggregate);assert(!aggregate.qCount);
 // Long uptime must not interpret an inactive retry deadline (zero) as future.
 ticks=0x90000000UL;a=make(4);assert(historyWrite(recovered,0,a,false));ticks=200000;
 // Recovery loads each key's latest daily accumulator once for continued aggregation.
 HistorySensor *daily=historySensor(historyKey(0,"day-test"));
 daily->day=(uint32_t)testEpoch-(uint32_t)testEpoch%86400;daily->dMin=1;daily->dMax=3;
 daily->dCount=2;daily->dSum=4;daily->dirty=true;historySaveDay(*daily);
 assert(!daily->dirty);
 daily->dirty=true;auto dailyUsed=hRings[2].used;SD.failRead=true;historySaveDay(*daily);
 assert(daily->dirty&&hRings[2].used==dailyUsed);SD.failRead=false;historySaveDay(*daily);assert(!daily->dirty);
 uint32_t dayKey=daily->key;*daily=HistorySensor();
 historyRecover(hRings[2]);daily=historySensor(dayKey);assert(daily->dCount==2&&daily->dSum==4);
 // Exhaustion is bounded and counted rather than overwriting another sensor.
 for(auto &sensor:hSensors)if(!sensor.key)sensor.key=123;
 auto overflows=hSensorOverflow;assert(historySensor(987654)==nullptr&&hSensorOverflow==overflows+1);
 for(auto &sensor:hSensors)sensor=HistorySensor();
 // Missing or unreadable nonempty journals produce explicit errors, never empty success.
 hRings[0].used=1;SD.files.erase("/t1nlogs/hist_now.dat");query(0,"rpm","24h");
 assert(web.code==503&&web.body.find("HISTORY_READ_FAILED")!=String::npos);
 resetRings();a=make(1,testEpoch);assert(historyWrite(hRings[0],0,a,true));
 SD.failRead=true;query(0,"rpm","24h");assert(web.code==503);SD.failRead=false;
 // One request never scans SD synchronously, and transaction ownership prevents work.
 historyDataSend(0,"rpm","24h");assert(web.code==202);busy=true;
 historyQueryTick();assert(!hQueryState.ready);busy=false;
 ticks+=15001;historyQueryTick();assert(!hQueryState.active);
 // A completed result must also stay queued inside a diagnostic response wait.
 historyDataSend(0,"rpm","24h");while(!hQueryState.ready)historyQueryTick();
 busy=true;historyDataSend(0,"rpm","24h");assert(web.code==202&&hQueryState.ready);
 busy=false;historyDataSend(0,"rpm","24h");assert(web.code==200&&!hQueryState.active);
 // Bounded newest selection survives out-of-order timestamps and physical rollover.
 resetRings();hRings[0].capacity=240;
 for(unsigned j=1;j<=500;j++){auto rec=make(j,(uint32_t)testEpoch-500+j);assert(historyWrite(hRings[0],hRings[0].next,rec,true));}
 SD.readCalls=0;SD.maxReadBytes=0;
 query(0,"rpm","1h");assert(web.code==200);
 assert(SD.readCalls==15&&SD.maxReadBytes==512);
 assert(web.body.find("\"count\":200")!=String::npos&&web.body.find("\"truncated\":true")!=String::npos);
 auto first=web.body.find("\"t\":"+String((uint32_t)testEpoch-199));
 auto last=web.body.find("\"t\":"+String((uint32_t)testEpoch));assert(first<last);
 assert(web.body.size()>8192&&web.body.size()<30000&&web.body.find("\"schemaVersion\":1")!=String::npos);
 assert(web.terminated&&web.chunks>32);
 // A draining client may need longer than 250 ms: never cut off valid JSON.
 String completeResponse=web.body;web.chunkDelayMs=10;uint32_t started=ticks;
 query(0,"rpm","1h");assert(ticks-started>250);
 assert(web.code==200&&web.terminated&&web.body==completeResponse);
 assert(web.body.find("\"count\":200")!=String::npos&&web.body.back()=='}');
 web.chunkDelayMs=0;
 // The same SD query returns identical records after a simulated browser reload.
 String savedResponse=web.body;auto savedWrites=hSuccessfulWrites;
 query(0,"rpm","1h");assert(web.body==savedResponse&&hSuccessfulWrites==savedWrites);
 // Active ECU/module changes cannot redirect a pending saved-history query.
 historyDataSend(0,"rpm","1h");activeModule=2;
 while(!hQueryState.ready){historyQueryTick();}
 historyDataSend(0,"rpm","1h");
 assert(web.body==savedResponse);activeModule=0;
 // Abandoned completed results expire as well, releasing the single query slot.
 historyDataSend(0,"rpm","1h");while(!hQueryState.ready)historyQueryTick();
 ticks+=15001;historyQueryTick();assert(!hQueryState.active);
 query(0,"rpm","1h");assert(web.code==200);
 String status=historyStatusJson();assert(status.find("\"available\":true")!=String::npos);
 assert(status.find("\"enabled\"")==String::npos);
 // Tier windows are disjoint, never include future timestamps or fabricate gaps.
 a=make(1);assert(!historyInWindow(a,0,0,a.epoch-1));
 assert(historyInWindow(a,0,0,a.epoch+3600));assert(!historyInWindow(a,1,0,a.epoch+3600));
 assert(historyInWindow(a,1,0,a.epoch+3601));
 resetRings();
 auto put=[](int tier,uint32_t age){auto rec=make(age,(uint32_t)testEpoch-age);assert(historyWrite(hRings[tier],hRings[tier].next,rec,true));};
 put(0,10);put(0,1200);put(1,4000);put(1,80000);put(2,90000);put(2,700000);put(2,2700000);
 query(0,"rpm","1h");assert(web.body.find("\"count\":2")!=String::npos);
 query(0,"rpm","24h");assert(web.body.find("\"count\":4")!=String::npos);
 query(0,"rpm","7d");assert(web.body.find("\"count\":5")!=String::npos);
 query(0,"rpm","30d");assert(web.body.find("\"count\":6")!=String::npos);
 query(0,"rpm","all");assert(web.body.find("\"count\":7")!=String::npos);
 // Short ranges never open irrelevant journals, including an unreadable old tier.
 SD.files.erase("/t1nlogs/hist_day.dat");
 SD.readCalls=0;query(0,"rpm","1h");assert(web.code==200&&SD.readCalls==1);
 SD.readCalls=0;query(0,"rpm","24h");assert(web.code==200&&SD.readCalls==2);
 query(0,"rpm","7d");assert(web.code==503);
 resetRings();
 // A full recent journal requires 2,000 sector reads rather than 32,000 tiny reads.
 for(unsigned j=1;j<=32000;j++){auto rec=make(j,(uint32_t)testEpoch-j%3600);assert(historyWrite(hRings[0],hRings[0].next,rec,true));}
 SD.readCalls=0;SD.maxReadBytes=0;historyDataSend(0,"rpm","1h");
 historyQueryTick();assert(hQueryState.slot==128&&SD.readCalls==8);
 busy=true;historyQueryTick();assert(hQueryState.slot==128&&SD.readCalls==8);busy=false;
 while(!hQueryState.ready)historyQueryTick();
 historyDataSend(0,"rpm","1h");assert(web.code==200&&SD.readCalls==2000&&SD.maxReadBytes==512);
 // Corruption in a later block is skipped; incomplete final blocks are errors.
 SD.files["/t1nlogs/hist_now.dat"][16*sizeof(HistoryRecord)+9]^=0x55;
 query(0,"rpm","1h");assert(web.code==200&&web.body.find("\"corruptRecordsSkipped\":1")!=String::npos);
 SD.files["/t1nlogs/hist_now.dat"].pop_back();query(0,"rpm","1h");assert(web.code==503);
 resetRings();
 query(1,"rpm","24h");assert(web.body.find("\"count\":0")!=String::npos);
 // Both surfaces share one bounded reader, without consuming each other's results.
 using Owner=HistoryQuery::Owner;
 using Result=HistoryQuery::Result;
 auto &q=hQueryState;
 assert(q.request(Owner::Handheld,72,0,"rpm","1h")==Result::Loading);
 const auto admittedAt=q.lastRequest;
 ticks+=100;
 historyDataSend(0,"rpm","1h");
 assert(web.code==503&&web.body.find("HISTORY_QUERY_BUSY")!=String::npos);
 assert(q.lastRequest==admittedAt);
 assert(!q.finish(Owner::Web,0)&&!q.finish(Owner::Handheld,73));
 assert(q.request(Owner::Handheld,73,0,"rpm","1h")==Result::Busy);
 while(!q.ready)historyQueryTick();
 assert(q.request(Owner::Handheld,72,0,"rpm","1h")==Result::Ready);
 assert(q.finish(Owner::Handheld,72)&&!q.active);
 historyDataSend(0,"rpm","1h");assert(web.code==202);
 assert(q.request(Owner::Handheld,74,0,"rpm","1h")==Result::Busy);
 ticks+=15001;
 assert(q.request(Owner::Handheld,74,0,"rpm","1h")==Result::Loading);
 assert(q.owner==Owner::Handheld&&q.generation==74);
 assert(q.finish(Owner::Handheld,74));
 // Handheld adapter: changing the selection drops the old response and owned read.
 P4SavedTrendJob job;
 using Window=P4SavedTrendJob::Range;
 using UI=P4SavedTrendJob::State;
 assert(!job.start(0,16,Window::Hour,ticks));
 assert(!job.start(1,255,Window::Hour,ticks));
 assert(job.start(1,16,Window::Hour,ticks));job.poll(ticks);
 assert(job.view.state==UI::Reading&&q.generation==1);
 assert(job.start(2,0,Window::Day,ticks));
 assert(!q.active&&job.view.generation==2&&job.view.count==0);
 job.poll(ticks);
 while(!q.ready)historyQueryTick();
 job.poll(ticks);assert(job.view.state==UI::Empty&&!q.active);
 assert(job.start(3,16,Window::Hour,ticks)); q.request(Owner::Web,0,0,"rpm","1h");
 job.poll(ticks);assert(job.view.state==UI::Reading&&q.owner==Owner::Web);
 job.cancel();assert(q.active);assert(q.finish(Owner::Web,0));
 auto recent=make(3,(uint32_t)testEpoch-40),older=make(2,(uint32_t)testEpoch-1500);
 assert(historyWrite(hRings[0],0,recent,true));assert(historyWrite(hRings[0],1,older,true));
 assert(job.start(4,16,Window::Hour,ticks));job.poll(ticks);
 while(!q.ready)historyQueryTick();
 job.poll(ticks);assert(job.view.state==UI::Ready&&job.view.count==2&&!q.active);
 assert(job.points[0].epoch==older.epoch&&job.points[1].epoch==recent.epoch);
 // Compare both callers against the exact same SD contents and time window.
 query(0,"rpm","1h");
 assert(web.code==200&&web.body.find("\"count\":2")!=String::npos);
 auto body=web.body.find("\"points\":[");
 assert(body!=String::npos);
 for(unsigned i=0;i<job.view.count;i++){
   const auto &row=job.points[i];
   const auto t=web.body.find("\"t\":"+String(row.epoch),body);
   assert(t!=String::npos);
   auto end=web.body.find('}',t);assert(end!=String::npos);
   auto value=web.body.substr(t,end-t);
   assert(value.find("\"min\":"+String((unsigned)row.minimum))!=String::npos);
   assert(value.find("\"max\":"+String((unsigned)row.maximum))!=String::npos);
   assert(value.find("\"avg\":"+String((unsigned)row.average))!=String::npos);
   body=end+1;
 }

 bool available=hReady;hReady=false;assert(job.start(5,16,Window::Hour,ticks));
 job.poll(ticks);assert(job.view.state==UI::Unavailable&&job.view.count==0);
 hReady=available;auto clock=testEpoch;testEpoch=0;
 assert(job.start(6,16,Window::Hour,ticks));job.poll(ticks);assert(job.view.state==UI::ClockRequired);
 testEpoch=clock;SD.failOpen=true;
 assert(job.start(7,16,Window::Hour,ticks));job.poll(ticks);historyQueryTick();job.poll(ticks);
 assert(job.view.state==UI::Failed&&!q.active);SD.failOpen=false;
 assert(job.start(8,16,Window::Hour,ticks));job.poll(ticks);busy=true;
 ticks+=45001;job.poll(ticks);assert(job.view.state==UI::Failed&&!q.active);busy=false;
 // Model deterministic mutex contention and a newer selection before reading an old result.
 struct Mutex {bool held=false;bool tryLock(){if(held)return false;return held=true;}
   void unlock(){assert(held);held=false;}} mutex;
 P4SavedTrendMailbox<P4SavedTrendJob,Mutex> mailbox(mutex);
 P4SavedTrendJob::View out{};
 P4SavedTrendJob::Point points[HISTORY_QUERY_LIMIT];
 mutex.held=true;assert(!mailbox.submit(16,Window::Hour));mailbox.tick(ticks);
 mutex.held=false;
 auto token=mailbox.submit(16,Window::Hour);assert(token);
 mailbox.tick(ticks);assert(q.active&&!mutex.held&&!mailbox.read(token,out,points,HISTORY_QUERY_LIMIT));
 while(!q.ready)historyQueryTick();
 mailbox.tick(ticks);
 assert(!mailbox.read(token,out,points,1));
 assert(mailbox.read(token,out,points,HISTORY_QUERY_LIMIT));
 assert(out.count==2&&out.generation==token&&points[0].epoch==older.epoch);
 auto changed=mailbox.submit(0,Window::Day);assert(changed!=token);
 assert(!mailbox.read(token,out,points,HISTORY_QUERY_LIMIT));
 mailbox.tick(ticks);assert(q.active);
 auto cancelled=mailbox.submit(0,Window::Day,true);
 mailbox.tick(ticks);assert(!q.active&&!mailbox.read(cancelled,out,points,HISTORY_QUERY_LIMIT));
 auto invalid=mailbox.submit(255,Window::Day);mailbox.tick(ticks);
 assert(mailbox.read(invalid,out,points,HISTORY_QUERY_LIMIT)&&out.state==UI::Invalid&&!out.count);
 testEpoch=0;query(0,"rpm","1h");assert(web.code==503&&web.body.find("CLOCK_INVALID")!=String::npos);
 query(0,"rpm","all");assert(web.code==200&&web.body.find("\"clockValid\":false")!=String::npos);
 query(0,"rpm","invalid");assert(web.code==400);query(9,"rpm","all");assert(web.code==400);
 assert(!historySetClock(0));assert(!historySetClock(0xffffffff));
 std::cout<<"SD-only history: absent storage, failed reads/writes, backoff, checksum corruption, interrupted tails, rollover, dedup, bounded queries, ranges/gaps and invalid clock PASS\n";
 return 0;
}
