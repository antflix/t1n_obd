#include <cassert>
#include <iostream>
#include <string>
#include "bounded_json.h"
static std::string result;
static size_t chunkLimit=256,maxChunk=0;
void sink(const char* s,size_t n,void*){assert(n<=chunkLimit);if(n>maxChunk)maxChunk=n;result.append(s,n);}
int main(){
 BoundedJson json(sink);
 json.raw("{\"items\":[");
 for(unsigned i=0;i<500;i++){
  if(i)json.raw(",");
  json.raw("{\"id\":");json.integer(i);
  json.raw(",\"label\":");json.string("quoted\" \\ line\n tab\t CR\r \001 °C");
  json.raw(",\"value\":");json.number(i*.25);json.raw("}");
 }
 json.raw("],\"invalid\":");json.number(NAN);json.raw("}");json.flush();
 assert(result.size()>8192);
 const std::string expected=result;
 result.clear();chunkLimit=2048;maxChunk=0;
 SensorJson sensor(sink);sensor.raw(expected.c_str());sensor.flush();
 assert(result==expected&&maxChunk==2048);
 std::cout<<result;
}
