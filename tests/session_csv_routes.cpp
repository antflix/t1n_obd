// Offline registered production handlers over local anonymous socketpairs.
#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <chrono>
#include <csignal>
#include <functional>
#include <memory>
#include <cassert>
#include <algorithm>
#include "FS.h"
#include "session_csv.h"
#define CONFIG_IDF_TARGET_ESP32P4 1
#define SESSION_CSV_HOST_TEST 1
struct Lock {bool held=false,unavailable=false;bool tryLock(){if(held||unavailable)return false;held=true;return true;}void unlock(){assert(held);held=false;}} mutex;
static session_csv::Mailbox<Lock> p4SessionCsvMailbox(mutex);
static uint32_t p4SessionCsvConnection=7;
static uint32_t p4SessionCsvAdmittedAt=0;
static uint32_t timeOffset=0;
uint32_t millis(){static const auto start=std::chrono::steady_clock::now();return 100+timeOffset+std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count();}
struct Socket {int number;explicit Socket(int n):number(n){}~Socket(){if(number>=0)::close(number);}};
struct NetworkClient {
 std::shared_ptr<Socket> socket;
 NetworkClient()=default;explicit NetworkClient(int n):socket(std::make_shared<Socket>(n)){}
 int fd(){assert(!mutex.held);return socket?socket->number:-1;}
 void stop(){assert(!mutex.held);if(socket&&socket->number>=0){::close(socket->number);socket->number=-1;}socket.reset();}
};
constexpr int HTTP_GET=1,HTTP_ANY=0,HTTP_POST=2;
struct Web {
 std::map<std::string,std::function<void()>> routes;std::vector<std::pair<String,String>> fields;
 NetworkClient current;int verb=HTTP_GET;
 void on(const char *path,int,std::function<void()> handler){routes[path]=handler;}
 NetworkClient &client(){return current;}int method(){return verb;}
 unsigned args(){return fields.size();}String argName(unsigned i){return fields.at(i).first;}String arg(unsigned i){return fields.at(i).second;}
} web;
#include "36_session_csv.ino"
static const char *key="0123456789abcdef0123456789abcdef";
static void publish(){
 session_csv::Snapshot s;s.owner=p4SessionCsvConnection;s.created=millis();s.count=4;strcpy(s.key,key);
 strcpy(s.name,"Fuel, \"rail\"\r\npressure");strcpy(s.unit,"psi");uint32_t t[]={0,5001,25000,70000};float v[]={0,NAN,-2.5f,130.125f};
 for(unsigned i=0;i<s.count;i++){s.elapsed[i]=t[i];s.value[i]=v[i];}assert(p4SessionCsvMailbox.publish(s));
}

static std::pair<int,std::string> issue(const char *path,int verb,std::vector<std::pair<String,String>> fields={}){
 int fds[2];assert(socketpair(AF_UNIX,SOCK_STREAM,0,fds)==0);
 assert(fcntl(fds[0],F_SETFL,O_NONBLOCK)==0&&fcntl(fds[1],F_SETFL,O_NONBLOCK)==0);
 web.fields=fields;web.verb=verb;web.current=NetworkClient(fds[0]);
 assert(web.routes.count(path));web.routes[path]();
 assert(web.current.fd()==-1);
 std::string response;bool done=false;
 for(int i=0;i<200&&!done;i++){
  sessionCsvTick();char b[680];int n=recv(fds[1],b,sizeof(b),MSG_DONTWAIT);
  if(n>0)response.append(b,n);
  else if(n==0)done=true;
  else assert(errno==EAGAIN||errno==EWOULDBLOCK);
 }
 close(fds[1]);assert(done);
 assert(response.find("Cache-Control: no-store\r\n")!=std::string::npos);
 assert(response.find("Referrer-Policy: no-referrer\r\n")!=std::string::npos);
 const size_t content=response.find("\r\n\r\n")+4;
 assert(content>4);
 const size_t lenAt=response.find("Content-Length: ");
 assert(lenAt!=std::string::npos&&std::stoul(response.substr(lenAt+16))==response.size()-content);
 return {std::stoi(response.substr(9)),response};
}
int main(){
 signal(SIGPIPE,SIG_IGN);
 assert(web.routes.empty());sessionCsvRoutes();assert(web.routes.size()==2);
 publish();
 const auto page=issue("/session",HTTP_GET);
 assert(page.first==200&&page.second.find("<form action=\"/api/session.csv\"")!=std::string::npos);
 assert(page.second.find(key)==std::string::npos&&page.second.find("Fuel")==std::string::npos);
 assert(issue("/session",HTTP_POST).first==405);
 assert(issue("/session",HTTP_GET,{{"code",key}}).first==400);
 assert(issue("/api/session.csv",HTTP_GET).first==400);
 assert(issue("/api/session.csv",HTTP_GET,{{"code",key},{"code",key}}).first==400);
 assert(issue("/api/session.csv",HTTP_GET,{{"unexpected",key}}).first==400);
 assert(issue("/api/session.csv",HTTP_GET,{{"code","bad"}}).first==400);
 String nul=key;nul+=(char)0;nul+="suffix";
 assert(issue("/api/session.csv",HTTP_GET,{{"code",nul}}).first==400);
 assert(issue("/api/session.csv",HTTP_POST,{{"code",key}}).first==405);
 assert(issue("/api/session.csv",HTTP_GET,{{"code","ffffffffffffffffffffffffffffffff"}}).first==410);
 const auto csv=issue("/api/session.csv",HTTP_GET,{{"code",key}});
 assert(csv.first==200&&csv.second.find("Content-Disposition: attachment")!=std::string::npos);
 session_csv::Snapshot snapshot;assert(p4SessionCsvMailbox.read(key,7,millis(),&snapshot)==session_csv::Access::Ready);
 std::string serialized;char line[session_csv::lineCapacity];
 for(unsigned i=0;i<=snapshot.count;i++){auto n=session_csv::line(snapshot,i,line,sizeof(line));assert(n);serialized.append(line,n);}
 assert(csv.second.substr(csv.second.find("\r\n\r\n")+4)==serialized);
 assert(csv==issue("/api/session.csv",HTTP_GET,{{"code",key}}));
 mutex.unavailable=true;assert(issue("/api/session.csv",HTTP_GET,{{"code",key}}).first==503);mutex.unavailable=false;
 const auto justBeforeAdmission=millis();
 sessionCsvNewConnection();assert(p4SessionCsvAdmittedAt>=justBeforeAdmission&&p4SessionCsvAdmittedAt<=millis());
 assert(p4SessionCsvConnection==8&&issue("/api/session.csv",HTTP_GET,{{"code",key}}).first==410);
 publish();assert(issue("/api/session.csv",HTTP_GET,{{"code",key}}).first==200);
 timeOffset+=session_csv::lifetimeMs;assert(issue("/api/session.csv",HTTP_GET,{{"code",key}}).first==410);
 p4SessionCsvConnection=UINT32_MAX;sessionCsvNewConnection();sessionCsvNewConnection();assert(p4SessionCsvConnection==0);
 assert(issue("/api/session.csv",HTTP_GET,{{"code",key}}).first==410);
 puts("Production session CSV routes: local socketpair, no live device; exact bytes, form, invalid arguments, no-store, contention, generation and expiry PASS");
}
