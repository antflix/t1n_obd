#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <initializer_list>

namespace session_csv {
constexpr unsigned capacity=96;
constexpr uint32_t lifetimeMs=300000;
struct Snapshot {
 uint32_t owner=0,created=0;
 unsigned count=0;
 char key[33]{},name[48]{},unit[12]{};
 uint32_t elapsed[capacity]{};
 float value[capacity]{};
};
enum class Access { Ready, Unavailable, Busy };
inline bool validKey(const char *key){
 if(!key||strnlen(key,33)!=32)return false;
 for(unsigned i=0;i<32;i++)if(!((key[i]>='0'&&key[i]<='9')||(key[i]>='a'&&key[i]<='f')))return false;
 return true;
}
inline bool hasData(const Snapshot &s){
 if(!s.owner||!s.count||s.count>capacity||!validKey(s.key)||!s.name[0]||!s.unit[0]||
    !memchr(s.name,0,sizeof(s.name))||!memchr(s.unit,0,sizeof(s.unit)))return false;
 bool data=false;
 for(unsigned i=0;i<s.count;i++){
  if(i&&s.elapsed[i]<=s.elapsed[i-1])return false;
  data|=isfinite(s.value[i]);
 }
 return data;
}
// One immutable selection. Copies are bounded and protected with a try-lock;
// serialization, sockets, and GUI calls never execute under this mutex.
template<class Lock> class Mailbox {
 Lock &lock;
 Snapshot snapshot{};
 char address[80]{};
public:
 explicit Mailbox(Lock &l):lock(l){}
 bool publish(const Snapshot &s){
  if(!hasData(s)||!lock.tryLock())return false;
  snapshot=s;lock.unlock();return true;
 }
 Access read(const char *key,uint32_t owner,uint32_t now,Snapshot *out=nullptr){
  if(!lock.tryLock())return Access::Busy;
  const bool ready=owner&&snapshot.owner==owner&&validKey(key)&&
    !strcmp(key,snapshot.key)&&uint32_t(now-snapshot.created)<lifetimeMs;
  if(ready&&out)*out=snapshot;
  lock.unlock();return ready?Access::Ready:Access::Unavailable;
 }
 bool setAddress(const char *text){
  if(!lock.tryLock())return false;
  snprintf(address,sizeof(address),"%s",text);lock.unlock();return true;
 }
 bool getAddress(char *text,size_t size){
  if(!lock.tryLock())return false;
  snprintf(text,size,"%s",address);lock.unlock();return true;
 }
};
// Always quote text, including commas, quotes, CR/LF. A bad bound fails closed.
class Line {
 char *out;size_t size,used=0;bool good=true;
 void put(char c){if(used+1>=size){good=false;return;}out[used++]=c;}
public:
 Line(char *p,size_t n):out(p),size(n){}
 void field(const char *s){
  if(used)put(',');
  put('"');
  for(;*s;s++){if(*s=='"')put('"');put(*s);}put('"');
 }
 size_t finish(){put('\r');put('\n');if(!good)return 0;out[used]=0;return used;}
};
inline size_t line(const Snapshot &s,unsigned index,char *out,size_t size){
 Line l(out,size);
 if(!index){
  for(auto h:{"schema","session_id","source","metric","unit","time_basis","elapsed_seconds","value"})l.field(h);
 }else {
  if(index>s.count)return 0;
  const unsigned row=index-1;char owner[16],seconds[24],value[24]="";
  snprintf(owner,sizeof(owner),"%lu",(unsigned long)s.owner);
  snprintf(seconds,sizeof(seconds),"%lu.%03lu",(unsigned long)(s.elapsed[row]/1000),(unsigned long)(s.elapsed[row]%1000));
  if(isfinite(s.value[row]))snprintf(value,sizeof(value),"%.9g",(double)s.value[row]);
  l.field("p4_session_csv_v1");l.field(owner);l.field("Retained cache; may be thinned; not a raw log");
  l.field(s.name);l.field(s.unit);l.field("Elapsed seconds; no UTC");l.field(seconds);l.field(value);
 }
 return l.finish();
}
constexpr size_t lineCapacity=384;
inline size_t length(const Snapshot &s){
 if(!hasData(s))return 0;
 char buffer[lineCapacity];size_t total=0;
 for(unsigned i=0;i<=s.count;i++){const size_t n=line(s,i,buffer,sizeof(buffer));if(!n)return 0;total+=n;}
 return total;
}
} // namespace session_csv
