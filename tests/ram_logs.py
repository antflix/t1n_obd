#!/usr/bin/env python3
"""Exercise the actual RAM log appender and standard WebServer text sender."""
from pathlib import Path
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
transport=(root/'firmware/t1n_obd/10_transport.ino').read_text()
appender=transport[transport.index('void appendRamLog('):transport.index('void activity(')]
setup=(root/'firmware/t1n_obd/90_setup.ino').read_text()
start=setup.index('void sendTextResponse(')
sender=setup[start:setup.index('\n}',start)+2]
source=r'''
#include "FS.h"
#include <cassert>
#include <iostream>
struct {
 size_t declared=0,maxChunk=0;std::string body;
 void setContentLength(size_t n){declared=n;body.clear();maxChunk=0;}
 void send(int status,const char*,const char* initial){assert(status==200);assert(!*initial);}
 void sendContent(const char*p,size_t n){maxChunk=max(maxChunk,n);body.append(p,n);}
}web;
'''+appender+sender+r'''
int main(){
 String text;assert(text.reserve(2048));
 for(int i=0;i<10000;i++){
  appendRamLog(text,String("record ")+String(i),2048);
  assert(text.length()<=2048);assert(text.back()=='\n');
 }
 assert(text.find("record 9999\n")!=text.npos);
 String large(std::string(20000,'x'));
 appendRamLog(text,large,2048);
 assert(text.length()==2048);assert(text.back()=='\n');
 appendRamLog(text,"next",2048);assert(text.length()<=2048);
 for(size_t size:{0,1,2047,2048,2049,8192,17000}){
  String body(std::string(size,'z'));sendTextResponse(body);
  assert(web.declared==size);assert(web.body==body);assert(web.maxChunk<=2048);
 }
 std::cout<<"Production RAM logs: repeated rollover and oversized line stay <=2 KB; text bodies remain exact in <=2 KB chunks PASS\n";
}
'''
with tempfile.TemporaryDirectory(prefix='t1n-ram-logs-') as directory:
    cpp=Path(directory)/'logs.cpp';cpp.write_text(source)
    binary=Path(directory)/'logs'
    subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-I'+str(root/'tests/fakes'),str(cpp),'-o',str(binary)],check=True)
    subprocess.run([str(binary)],check=True)
