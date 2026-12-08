
#include <iostream>
#include <sstream>
static void reboot(){
 audibleOutput.shutdown();fake::clean();audibleSettings={};audibleScheduler={};audibleCustom={};audiblePlayback={};audibleFrame={};
 audibleBegin();audibleWorkerInitialize();audibleTick();
}
int main(){
 fake::reset();reboot();std::string line;while(std::getline(std::cin,line)){
  if(line=="GET")audibleStatus();
  else if(line=="NATIVE"){
   audible::Request request;request.revision=audibleRevision;request.settings=audibleRead().settings;request.settings.volume=22;
   assert(audibleEnqueue(request));audibleTick();persist();audibleStatus();
  }else if(line=="REBOOT"){reboot();audibleStatus();}
  else if(line.rfind("POST ",0)==0){
   web.fields.clear();std::istringstream in(line.substr(5));std::string field;
   while(std::getline(in,field,'&')){auto pos=field.find('=');if(pos!=std::string::npos)web.fields.push_back({field.substr(0,pos),field.substr(pos+1)});}
   audibleAction();int status=web.code;std::string body=web.body;
   if(status==202){audibleTick();persist();audibleWorkerStep();now+=200;audibleTick();audibleWorkerStep();}
   web.code=status;web.body=body;
  }else return 2;
  std::cout<<web.code<<'\t'<<web.body<<std::endl;
 }
 audibleOutput.shutdown();fake::clean();
}
