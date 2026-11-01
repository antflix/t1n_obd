"""Exercise the actual sensor HTTP sender beyond the old allocation boundary."""
import pathlib,subprocess,tempfile,json
root=pathlib.Path(__file__).resolve().parents[1]
s=(root/'firmware/t1n_obd/30_modules.ino').read_text()
production=s[s.index('struct SensorPacket'):s.index('String moduleStatusJson()')]
fake=r'''
#include <cassert>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <iostream>
#include <type_traits>
#include "bounded_json.h"
class String:public std::string{
 public:using std::string::string;String()=default;String(const std::string &s):std::string(s){}
 template<class T,typename=std::enable_if_t<std::is_arithmetic<T>::value>> String(T v):std::string(std::to_string(v)){}
};
struct ValueState{String text="123.4",unit="bar";bool valid=true;uint32_t updatedMs=4000;};
constexpr unsigned MOD_ENGINE=0,CONTENT_LENGTH_UNKNOWN=~0U;
unsigned activeModule=0,calls=0,changeAt=0;bool insideOwner=false,overflow=false;
uint32_t millis(){return 5000;}
bool stale(const ValueState &v){return !v.valid||millis()-v.updatedMs>24000;}
String engineHealth(const char*,const ValueState&,uint32_t){return "neutral";}
String engineExpected(const char*){return "quoted\" \\ line\n tab\t CR\r \001 °C";}
String moduleName(unsigned){return "Engine / CR2";}
String jsonEscape(const String&s){return s;}
template<class Add>void forEachSensor(Add add){
 ValueState value;
 for(unsigned i=0;i<500;i++){
  String id="sensor"+std::to_string(i);String label=overflow?String(2000,'"'):String("Pressure °C \"label\"");
  add(id.c_str(),label.c_str(),value);
 }
}
bool scannerCall(const std::function<void()> &fn){calls++;if(changeAt&&calls==changeAt)activeModule=2;insideOwner=true;fn();insideOwner=false;return true;}
struct FakeClient{void setNoDelay(bool){}};
struct FakeWeb{
 std::string body;size_t maxChunk=0;FakeClient socket;
 FakeClient&client(){return socket;}
 void sendHeader(const char*,const char*){assert(!insideOwner);}
 void setContentLength(unsigned){assert(!insideOwner);}
 void send(int code,const char*,const String &b){assert(!insideOwner);assert(code==200);body=b;}
 void sendContent(const String&s){assert(!insideOwner);body+=s;}
 void sendContent(const char*p,size_t n){assert(!insideOwner);assert(n<=2048);maxChunk=std::max(maxChunk,n);body.append(p,n);}
} web;
'''
program=fake+production+r'''
int main(){
 sensorsSend();assert(web.body.size()>8192&&web.maxChunk<=2048);std::cout<<web.body<<"\n";
 web.body.clear();calls=0;changeAt=3;sensorsSend();std::cout<<web.body<<"\n";
 web.body.clear();calls=0;changeAt=0;activeModule=0;overflow=true;sensorsSend();std::cout<<web.body<<"\n";
}
'''
with tempfile.TemporaryDirectory(prefix='t1n-sensors-') as tmp:
 p=pathlib.Path(tmp);(p/'test.cpp').write_text(program)
 subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-I'+str(root/'firmware/t1n_obd'),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
 rows=subprocess.check_output([str(p/'test')],text=True).splitlines()
 d,changed,large=map(json.loads,rows)
 assert d['moduleId']==0 and d['uptimeMs']==5000
 assert len(d['items'])==500 and len({x['id'] for x in d['items']})==500
 assert all(x['expected']=='quoted" \\ line\n tab\t CR\r \x01 °C' and x['ageMs']==1000 for x in d['items'])
 assert len(changed['items'])==500
 assert large['items']==[] and large['error']
print('Production sensor sender: 500 escaped records, 2048-byte bound, oversized fields remain valid JSON PASS')
assert 'String sensorsJson(' not in s and 'String valueJson(' not in s
