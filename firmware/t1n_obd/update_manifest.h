#pragma once
// Online update manifest: a short signed text file published with each build.
//
//   t1n-update 1
//   board p4
//   version 1.10.83-p4-antlink-web-r16
//   size 2661692
//   sha256 <64 hex digits of the firmware image>
//   url https://github.com/.../t1n_obd-1.10.83.bin
//   note Plain-English line about what changed (up to 6)
//   sig <base64 ECDSA P-256 signature of every byte above this line>
//
// The scanner installs an image only when the signature matches the public
// key built into its firmware and the image's SHA-256 matches the manifest.
// Pure logic so it is tested on a PC; signature math is in 92_self_update.ino.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
namespace selfupdate {
constexpr size_t MaxManifest=4096;
constexpr int MaxNotes=6;
struct Version { long major,minor,patch; };
// Leading "major.minor.patch" of a firmware version such as 1.10.82-p4-...
inline bool parseVersion(const char *s,Version &v) {
  if(!s)return false;
  long part[3];
  for(int i=0;i<3;i++){
    if(*s<'0'||*s>'9')return false;
    char *end; part[i]=strtol(s,&end,10); s=end;
    if(i<2){ if(*s!='.')return false; s++; }
  }
  if(*s&&*s!='-'&&*s!=' ')return false;
  v={part[0],part[1],part[2]}; return true;
}
inline int compare(const Version &a,const Version &b) {
  if(a.major!=b.major)return a.major<b.major?-1:1;
  if(a.minor!=b.minor)return a.minor<b.minor?-1:1;
  if(a.patch!=b.patch)return a.patch<b.patch?-1:1;
  return 0;
}
// True when candidate is a newer release than installed.
inline bool newer(const char *candidate,const char *installed) {
  Version c,i;
  return parseVersion(candidate,c)&&parseVersion(installed,i)&&compare(c,i)>0;
}
// The signed body is every byte up to and including the newline before the
// last line, which must be "sig <base64>".
inline bool split(const char *text,size_t len,size_t &bodyLen,const char *&sig,size_t &sigLen) {
  if(!text||len<5||len>MaxManifest)return false;
  while(len&&(text[len-1]=='\n'||text[len-1]=='\r'))len--;
  size_t start=len;
  while(start&&text[start-1]!='\n')start--;
  if(!start||len-start<5||strncmp(text+start,"sig ",4))return false;
  bodyLen=start; sig=text+start+4; sigLen=len-start-4;
  return sigLen>0;
}
struct Manifest {
  char version[48];
  char board[12];
  uint32_t size;
  char sha256[65];
  char url[256];
  uint8_t notes;
  char note[MaxNotes][128];
};
inline bool hex64(const char *s) {
  if(strlen(s)!=64)return false;
  for(;*s;s++)if(!((*s>='0'&&*s<='9')||(*s>='a'&&*s<='f')))return false;
  return true;
}
inline void copyField(char *out,size_t cap,const char *from,size_t n) {
  if(n>=cap)n=cap-1;
  memcpy(out,from,n); out[n]=0;
}
// Parses the signed body. Unknown keys are ignored so later builds can add them.
inline bool parse(const char *body,size_t len,Manifest &m) {
  memset(&m,0,sizeof(m));
  bool header=false;
  size_t at=0;
  while(at<len){
    size_t end=at;
    while(end<len&&body[end]!='\n')end++;
    size_t n=end-at;
    if(n&&body[at+n-1]=='\r')n--;
    const char *line=body+at;
    at=end+1;
    if(!header){ if(n!=12||strncmp(line,"t1n-update 1",12))return false; header=true; continue; }
    const char *space=(const char*)memchr(line,' ',n);
    if(!space)continue;
    const size_t key=space-line; const char *value=space+1; const size_t vn=n-key-1;
    if(key==7&&!strncmp(line,"version",7))copyField(m.version,sizeof(m.version),value,vn);
    else if(key==5&&!strncmp(line,"board",5))copyField(m.board,sizeof(m.board),value,vn);
    else if(key==6&&!strncmp(line,"sha256",6))copyField(m.sha256,sizeof(m.sha256),value,vn);
    else if(key==3&&!strncmp(line,"url",3)){ if(vn>=sizeof(m.url))return false; copyField(m.url,sizeof(m.url),value,vn); }
    else if(key==4&&!strncmp(line,"size",4)){ char digits[12]; copyField(digits,sizeof(digits),value,vn); m.size=strtoul(digits,nullptr,10); }
    else if(key==4&&!strncmp(line,"note",4)&&m.notes<MaxNotes)copyField(m.note[m.notes++],sizeof(m.note[0]),value,vn);
  }
  Version v;
  return header&&parseVersion(m.version,v)&&m.board[0]&&m.size>0&&hex64(m.sha256)&&
    (!strncmp(m.url,"https://",8)||!strncmp(m.url,"http://",7));
}
}  // namespace selfupdate
