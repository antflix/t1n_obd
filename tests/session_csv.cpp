#include <cassert>
#include <string>
#include <vector>
#include <memory>
#include <limits>
#include <algorithm>
#include "session_csv_transfer.h"
using namespace session_csv;
struct Lock {bool held=false;bool tryLock(){if(held)return false;held=true;return true;}void unlock(){assert(held);held=false;}};
static Lock mutex;
static Snapshot fixture(){
 Snapshot s;s.owner=7;s.created=100;s.count=4;
 strcpy(s.key,"0123456789abcdef0123456789abcdef");strcpy(s.name,"Fuel, \"rail\"\r\npressure");strcpy(s.unit,"psi");
 uint32_t t[]={0,5001,25000,70000};float v[]={0,NAN,-2.5f,130.125f};
 for(unsigned i=0;i<s.count;i++){s.elapsed[i]=t[i];s.value[i]=v[i];}return s;
}
struct Connection {std::string bytes;bool closed=false;};
struct Client {std::shared_ptr<Connection> p=std::make_shared<Connection>();void stop(){p->closed=true;}};
struct IO {
 static inline int limit=256;static inline bool blocked=false;static inline unsigned calls=0,maxBytes=0;
 static int write(Client &c,const char *s,size_t size){assert(!mutex.held&&size<=256);calls++;maxBytes=std::max(maxBytes,(unsigned)size);if(blocked)return -1;c.p->bytes.append(s,std::min(size,(size_t)limit));return std::min(size,(size_t)limit);}
 static bool wouldBlock(){return true;}
};
int main(){
 Mailbox<Lock> box(mutex);auto s=fixture();assert(hasData(s)&&box.publish(s));Snapshot out;
 assert(box.read(s.key,7,100,&out)==Access::Ready&&!memcmp(&out,&s,sizeof(s)));
 assert(box.read(s.key,8,100)==Access::Unavailable);assert(box.read("",7,100)==Access::Unavailable);
 assert(box.read(s.key,7,s.created+lifetimeMs)==Access::Unavailable);
 mutex.held=true;assert(!box.publish(s)&&box.read(s.key,7,100)==Access::Busy);mutex.held=false;
 for(const char *bad:{"", "1", "0123456789ABCDEF0123456789abcdef","0123456789abcdef0123456789abcdef0","0123456789abcdef0123456789abcdef\n"})assert(!validKey(bad));
 auto bad=s;bad.count=97;assert(!box.publish(bad)&&!length(bad));bad=s;bad.count=0;assert(!box.publish(bad)&&!length(bad));
 bad=s;for(auto &v:bad.value)v=NAN;assert(!box.publish(bad));bad=s;bad.elapsed[1]=0;assert(!box.publish(bad));
 bad=s;memset(bad.name,'x',sizeof(bad.name));assert(!box.publish(bad));bad=s;memset(bad.key,'x',sizeof(bad.key));assert(!box.publish(bad));
 char b[lineCapacity];std::string csv;
 for(unsigned i=0;i<=s.count;i++){auto n=line(s,i,b,sizeof(b));assert(n);csv.append(b,n);}
 assert(csv.size()==length(s));assert(csv.find("\"Fuel, \"\"rail\"\"\r\npressure\"")!=std::string::npos);
 assert(csv.find("\"0.000\",\"0\"\r\n")!=std::string::npos&&csv.find("\"5.001\",\"\"\r\n")!=std::string::npos);
 assert(!line(s,1,b,10));
 // 96 rows, extreme float bounds, round-trip precision and millis wrap.
 auto full=s;full.count=capacity;full.created=UINT32_MAX-100;
 for(unsigned i=0;i<capacity;i++){full.elapsed[i]=i*5001;full.value[i]=i%2?std::numeric_limits<float>::max():-std::numeric_limits<float>::denorm_min();}
 assert(box.publish(full)&&box.read(full.key,7,50)==Access::Ready);assert(length(full)>0);
 assert(box.publish(s));Transfers<Client,IO,decltype(box)> transfers(box);Client a,c,d;
 assert(transfers.start(a,200,"text/csv","",100,&s));assert(transfers.start(c,200,"text/csv","",100,&s));assert(!transfers.start(d,200,"text/csv","",100,&s));
 // Single-attempt short writes and EAGAIN never consume bytes or hold the lock.
 IO::limit=7;IO::blocked=true;transfers.tick(7,101);assert(a.p->bytes.empty()&&IO::calls==2);
 IO::blocked=false;for(unsigned i=0;i<1000&&!a.p->closed;i++)transfers.tick(7,102);
 assert(a.p->closed&&c.p->closed);const auto body=a.p->bytes.substr(a.p->bytes.find("\r\n\r\n")+4);assert(body==csv);
 assert(a.p->bytes==c.p->bytes&&IO::maxBytes<=256);
 Client slow;assert(transfers.start(slow,200,"text/csv","",100,&s));IO::blocked=true;transfers.tick(7,5100);assert(slow.p->closed&&slow.p->bytes.empty());IO::blocked=false;
 Client revoked;assert(transfers.start(revoked,200,"text/csv","",100,&s));transfers.tick(8,101);assert(revoked.p->closed&&revoked.p->bytes.empty());
 Client replaced;assert(transfers.start(replaced,200,"text/csv","",100,&s));bad=s;bad.key[0]='f';assert(box.publish(bad));transfers.tick(7,101);assert(replaced.p->closed&&replaced.p->bytes.empty());
 puts("CSV fixtures/transfer: schema, escaping CRLF/quotes/comma, exact gaps/zero, immutable ownership, malformed bounds, 96 rows/extreme floats, expiry/wrap, contention, 2 slots, short writes/EAGAIN/deadline/revocation PASS");
}
