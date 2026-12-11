// Fault code -> description, sub-fault meaning and matching troubleshooting
// procedures, from the fault-reference pack. Same rules as the web viewer
// (firmware/sdcard/t1n-data.js resolveFault and matchingGuideIndexes):
//  - description: every distinct catalog label for the code;
//  - sub-fault: only a successfully read CR2 failure mask (engine) or EGS
//    symptom (transmission) is used; a mask matches a record whose bits are all
//    set, a symptom matches by value;
//  - procedures: with a known sub-fault only reviewed selectors that match it;
//    without one, every procedure for the code, marked as not matched;
//  - a catalog note saying the definition differs blocks procedure matching.
// Pure C++, no allocation; unit-tested natively.
#pragma once
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "dtc_pack.h"
#include "dtc_detail.h"

namespace fault_ref {

inline void codeText(uint16_t raw,char out[8]) {
  static const char kinds[4]={'P','C','B','U'};
  snprintf(out,8,"%c%X%03X",kinds[(raw>>14)&3],unsigned((raw>>12)&3),unsigned(raw&0x0FFF));
}
// Reference family for a scanner module; only the engine and transmission are scanned.
inline const char *familyFor(uint8_t module) { return module==0?"cr2":module==2?"egs":nullptr; }

// Bounded text builder over a caller's buffer; always NUL terminated.
struct Text {
  char *buf; size_t cap,len=0;
  Text(char *b,size_t n):buf(b),cap(n){if(cap)buf[0]=0;}
  void add(const char *s){if(!cap||!s)return;while(*s&&len+1<cap)buf[len++]=*s++;buf[len]=0;}
  template<typename... A> void addf(const char *f,A... a){if(len+1>=cap)return;int n=snprintf(buf+len,cap-len,f,a...);if(n>0)len+=size_t(n)<cap-len?size_t(n):cap-len-1;}
};

inline bool mentions(const char *text,const char *word) {
  const size_t n=strlen(word);
  for(const char *p=text;*p;p++){
    size_t i=0;while(i<n&&p[i]&&tolower((unsigned char)p[i])==word[i])i++;
    if(i==n)return true;
  }
  return false;
}

struct Resolved {
  int family=-1;
  uint16_t records=0;          // catalog records for the code
  bool subValid=false;         // a usable sub-fault was read
  uint8_t subKind=0,subValue=0;
  uint16_t subMatches=0;       // records matching the sub-fault
  bool conflict=false;         // reference notes disagree with the definition
  bool matched=false;          // guides were matched to the sub-fault
  uint16_t guides[16]{};       // guide indexes in the family, one per procedure
  uint16_t guideCount=0;
};

inline bool subFaultUsable(uint8_t module,const DtcSubFault &sub) {
  return sub.state==DTC_DETAIL_OK&&((module==0&&sub.kind==DTC_CR2_MASK)||(module==2&&sub.kind==DTC_EGS_SYMPTOM));
}

// desc: "label / label"; detail: sub-fault meanings and notes, one per line.
inline Resolved resolve(const dtc_pack::Pack &pack,uint8_t module,const char *code,const DtcSubFault &sub,
                        char *desc,size_t descSize,char *detail,size_t detailSize) {
  Resolved r;Text d(desc,descSize),m(detail,detailSize);
  const char *family=familyFor(module);
  if(!pack.ready()){d.add("Fault reference not installed");return r;}
  r.family=family?pack.familyIndex(family):-1;
  if(r.family<0){d.add("No reference for this module");return r;}
  const dtc_pack::Family &f=pack.family(uint32_t(r.family));
  const dtc_pack::Record *rec=dtc_pack::findRecords(pack,f,code,r.records);
  // Pack strings are deduplicated, so equal text has an equal offset.
  for(uint16_t i=0;i<r.records;i++){
    if(!rec[i].label)continue;
    bool seen=false;for(uint16_t k=0;k<i;k++)seen|=rec[k].label==rec[i].label;
    if(seen)continue;
    if(d.len)d.add(" / ");
    d.add(pack.str(rec[i].label));
  }
  if(!d.len)d.add("Code not in this module's reference");
  r.subValid=subFaultUsable(module,sub);
  if(r.subValid){
    r.subKind=sub.kind==DTC_CR2_MASK?dtc_pack::Cr2Mask:dtc_pack::EgsSymptom;r.subValue=sub.value;
    const dtc_pack::Record *chosen[32];uint16_t n=0;
    for(uint16_t i=0;i<r.records&&n<32;i++)if(dtc_pack::subFaultMatches(r.subKind,r.subValue,rec[i]))chosen[n++]=&rec[i];
    r.subMatches=n;
    for(uint16_t i=0;i<n;i++){
      const dtc_pack::Record &x=*chosen[i];
      const uint32_t text=x.definition?x.definition:x.meaning?x.meaning:x.label;
      bool seen=false;
      for(uint16_t k=0;k<i;k++){const dtc_pack::Record &y=*chosen[k];seen|=(y.definition?y.definition:y.meaning?y.meaning:y.label)==text;}
      if(!seen&&text){m.add("\xE2\x80\xA2 ");m.add(pack.str(text));m.add("\n");}
      if(x.definition&&x.meaning&&x.definition!=x.meaning&&x.notes&&
         (mentions(pack.str(x.notes),"differs")||mentions(pack.str(x.notes),"guide says")))r.conflict=true;
    }
    for(uint16_t i=0;i<n;i++){
      if(!chosen[i]->notes)continue;
      bool seen=false;for(uint16_t k=0;k<i;k++)seen|=chosen[k]->notes==chosen[i]->notes;
      if(!seen){m.add("Note: ");m.add(pack.str(chosen[i]->notes));m.add("\n");}
    }
    if(!n)m.add("No verified description for the returned sub-fault value\n");
  }
  if(r.conflict){r.matched=true;return r;}  // no procedures while the definition is disputed
  uint16_t found[64];
  const uint16_t total=dtc_pack::findGuides(pack,f,code,r.subValid,r.subKind,r.subValue,found,64,&r.matched);
  const dtc_pack::Guide *g=pack.guides(f);
  for(uint16_t i=0;i<total&&r.guideCount<16;i++){
    bool seen=false;for(uint16_t k=0;k<r.guideCount;k++)seen|=g[r.guides[k]].procedure==g[found[i]].procedure;
    if(!seen)r.guides[r.guideCount++]=found[i];
  }
  return r;
}

// One line describing the sub-fault state, as the web viewer labels it.
inline void subFaultLabel(uint8_t module,const DtcSubFault &sub,char *out,size_t n) {
  if(subFaultUsable(module,sub)){
    snprintf(out,n,"%s %u (0x%02X)",sub.kind==DTC_CR2_MASK?"Failure mask":"Symptom",unsigned(sub.value),unsigned(sub.value));
    return;
  }
  const char *state=sub.state==DTC_DETAIL_FAILED?"read failed":sub.state==DTC_DETAIL_UNSUPPORTED?"not supported":"not read yet";
  if(sub.nrc)snprintf(out,n,"Sub-fault %s (NRC 0x%02X)",state,unsigned(sub.nrc));
  else snprintf(out,n,"Sub-fault %s",state);
}
// Engine status byte (KWP2000 DTC status); transmission bits are not validated.
inline void statusLabel(uint8_t module,uint8_t s,char *out,size_t n) {
  if(module!=0){snprintf(out,n,"Status 0x%02X",unsigned(s));return;}
  static const char *const storage[4]={"Not detected","Stored, not present now","Pending","Active"};
  snprintf(out,n,"%s%s%s",storage[(s>>5)&3],(s&0x10)?", test incomplete":"",(s&0x80)?", warning lamp":"");
}

}  // namespace fault_ref
