#define main historyRegressionMain
#include "history_storage.cpp"
#undef main
enum ModuleId:uint8_t {MOD_ENGINE=0,MOD_ABS=1,MOD_EGS=2,MOD_HZR=3,MOD_EWM=4,MOD_KI=5};
String moduleName(ModuleId module){return module==MOD_ENGINE?"Engine":"Other";}
unsigned definitions=0;
template<typename Add>void forEachSensor(Add add,ModuleId module){
 ValueState ignored;ignored.valid=false;ignored.unit="";
 for(unsigned i=0;i<definitions;i++){
  String id=i==0?"temp":"metric"+std::to_string(i);
  add(id.c_str(),(String("Sensor ")+std::to_string(i)).c_str(),ignored);
 }
 (void)module;
}
#include "36_saved_values.ino"
void latest(unsigned module,unsigned offset=0){web.args["module"]=std::to_string(module);web.args["offset"]=std::to_string(offset);savedValuesSend();}
int main(){
 static_assert(sizeof(HistorySensor)<=96,"Latest cache exceeded fixed RAM budget");
 resetRings();for(auto &sensor:hSensors)sensor=HistorySensor();hError="";hReady=cardReady=true;testEpoch=1793300000;
 definitions=40;
 for(unsigned i=0;i<40;i++){
  String id=i==0?"temp":"metric"+std::to_string(i);auto record=historyMake(historyKey(2,id.c_str()),testEpoch-120,70+i,70+i,70+i,1);
  assert(historyAppend(0,record)>=0);
 }
 // Reboot recovery, without any browser or live-module contact.
 historyRecover(hRings[0]);latest(2);assert(web.code==200&&web.terminated);
 assert(web.body.find("\"value\":70")!=String::npos&&web.body.find("\"unit\":\"°C\"")!=String::npos);
 assert(web.body.find("\"nextOffset\":32")!=String::npos&&web.body.find("\"count\":32")!=String::npos);
 assert(web.chunks>1);latest(2,32);assert(web.body.find("\"count\":8")!=String::npos&&web.body.find("\"nextOffset\":null")!=String::npos);
 latest(0);assert(web.body.find("\"count\":0")!=String::npos);assert(activeModule==0&&persisted==0);
 // SD backend failure cannot silently fall back to the cache.
 SD.failRead=true;latest(2);assert(web.code==503);SD.failRead=false;hError="";
 cardReady=false;latest(2);assert(web.code==503);cardReady=true;
 testEpoch=0;latest(2);assert(web.code==200&&web.body.find("\"ageMs\":null")!=String::npos&&web.body.find("\"clockValid\":false")!=String::npos);
 testEpoch=1793300000;
 // Recovered corruption does not manufacture the newest sample.
 SD.files["/t1nlogs/hist_now.dat"][9]^=0x55;for(auto &sensor:hSensors)sensor=HistorySensor();historyRecover(hRings[0]);latest(2);
 assert(web.body.find("\"id\":\"temp\"")==String::npos);
 // Rollover invalidates cached values that have lost their backing SD record.
 resetRings();for(auto &sensor:hSensors)sensor=HistorySensor();hRings[0].capacity=1;
 auto record=historyMake(historyKey(2,"temp"),testEpoch,87,87,87,1);assert(historyAppend(0,record)==0);historyRecover(hRings[0]);latest(2);assert(web.body.find("\"value\":87")!=String::npos);
 record=historyMake(historyKey(0,"rpm"),testEpoch,700,700,700,1);assert(historyAppend(0,record)==0);latest(2);assert(web.body.find("\"count\":0")!=String::npos);
 latest(8);assert(web.code==400);latest(2,161);assert(web.code==400);
 std::cout<<"Saved values: recovery without browser/contact, module identity, units, 32-record streamed pages, 160-slot RAM bound, corruption/rollover, missing SD/read errors and unknown time PASS\n";
}
