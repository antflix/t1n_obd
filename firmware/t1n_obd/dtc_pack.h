// Read-only view of the fault-reference pack (scripts/build_dtc_pack.py).
// The pack is checked once by dtc_pack::open(); after that every table entry,
// route and string offset is known to be inside the pack, so lookups need no
// further bounds checks. No allocation, no Arduino types: unit-tested natively.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace dtc_pack {

#pragma pack(push,1)
struct Header { char magic[8]; uint32_t version,size,checksum,strings,stringsSize,families,familyCount,procedures,procedureCount,source,reserved; };
struct Family { char id[8]; uint32_t label,records; uint16_t recordCount,guideCount; uint32_t guides; uint16_t libraryCount,pad; uint32_t library; };
struct Record { char code[8]; uint8_t subFault,flags; uint16_t page; uint32_t label,meaning,definition,notes; };
struct Guide { char code[8]; uint8_t kind,flags,valueCount,pad; uint8_t values[8]; uint16_t procedure,pad2; uint32_t variant; };
struct Library { uint32_t variant,aliases; uint16_t procedure; uint8_t flags,pad; };
struct Procedure { uint32_t title,conditions,causes,sourceFile,sourceId,pages; uint16_t entryStep,stepCount; uint32_t steps; };
struct Step { uint16_t number; uint8_t kind,status; uint32_t text,sourceText,review,pages; uint8_t choiceCount,pad[3]; uint32_t choices; };
struct Choice { uint32_t label,text; uint16_t target; uint8_t unresolved,pad; };
#pragma pack(pop)
static_assert(sizeof(Header)==52&&sizeof(Family)==32&&sizeof(Record)==28&&sizeof(Guide)==28,"pack layout");
static_assert(sizeof(Library)==12&&sizeof(Procedure)==32&&sizeof(Step)==28&&sizeof(Choice)==12,"pack layout");

enum : uint8_t { KindNone=0, Cr2Mask=1, EgsSymptom=2 };
enum : uint8_t { GuideVerified=1, GuideReview=2 };
static constexpr uint32_t Version=2;  // v2: text laid out as blocks (scripts/build_dtc_pack.py)
static constexpr uint32_t MaxSteps=64, MaxChoices=16;

inline uint32_t fnv1a(const uint8_t *p,size_t n) {
  uint32_t h=2166136261u;
  for(size_t i=0;i<n;i++)h=(h^p[i])*16777619u;
  return h;
}

struct Pack {
  const uint8_t *base=nullptr;
  size_t size=0;
  const Header *header() const { return (const Header *)base; }
  bool ready() const { return base!=nullptr; }
  const char *str(uint32_t at) const { return (const char *)base+header()->strings+at; }
  uint32_t familyCount() const { return header()->familyCount; }
  const Family &family(uint32_t i) const { return ((const Family *)(base+header()->families))[i]; }
  uint32_t procedureCount() const { return header()->procedureCount; }
  const Procedure &procedure(uint32_t i) const { return ((const Procedure *)(base+header()->procedures))[i]; }
  const Record *records(const Family &f) const { return (const Record *)(base+f.records); }
  const Guide *guides(const Family &f) const { return (const Guide *)(base+f.guides); }
  const Library *library(const Family &f) const { return (const Library *)(base+f.library); }
  const Step *steps(const Procedure &p) const { return (const Step *)(base+p.steps); }
  const Choice *choices(const Step &s) const { return (const Choice *)(base+s.choices); }
  const char *source() const { return str(header()->source); }
  int familyIndex(const char *id) const {
    if(!ready()||!id)return -1;
    for(uint32_t i=0;i<familyCount();i++)if(strncmp(family(i).id,id,8)==0)return int(i);
    return -1;
  }
  // Step by its number in a procedure, or nullptr.
  const Step *step(const Procedure &p,uint16_t number) const {
    const Step *s=steps(p);
    for(uint16_t i=0;i<p.stepCount;i++)if(s[i].number==number)return &s[i];
    return nullptr;
  }
};

namespace detail {
inline bool span(size_t size,uint32_t at,uint64_t count,size_t item) {
  const uint64_t end=uint64_t(at)+count*item;
  return at<=size&&end<=size&&(item<=1||at%4==0);
}
inline bool code8(const char *c) {
  // 1-7 printable characters, NUL padded.
  size_t n=0;while(n<8&&c[n])n++;
  if(n==0||n==8)return false;
  for(size_t i=0;i<n;i++)if(c[i]<'0'||c[i]>'Z')return false;
  for(size_t i=n;i<8;i++)if(c[i])return false;
  return true;
}
}

// Checks the whole pack once. Returns an empty Pack (ready()==false) and an
// error message when anything is out of range.
inline Pack open(const uint8_t *data,size_t size,const char **error=nullptr) {
  auto fail=[&](const char *why){if(error)*error=why;return Pack{};};
  if(!data||size<sizeof(Header))return fail("pack too small");
  const Header &h=*(const Header *)data;
  if(memcmp(h.magic,"T1NDTCP1",8)!=0)return fail("not a fault-reference pack");
  if(h.version!=Version)return fail(h.version<Version?"fault reference is an older format; rebuild and upload it":"unsupported pack version");
  if(h.size!=size)return fail("pack size differs");
  if(fnv1a(data+sizeof(Header),size-sizeof(Header))!=h.checksum)return fail("pack checksum differs");
  if(!detail::span(size,h.strings,h.stringsSize,1)||h.stringsSize==0||data[h.strings]!=0||data[h.strings+h.stringsSize-1]!=0)return fail("bad string table");
  auto okStr=[&](uint32_t at){return at<h.stringsSize&&(at==0||data[h.strings+at-1]==0);};
  if(h.familyCount==0||h.familyCount>32||!detail::span(size,h.families,h.familyCount,sizeof(Family)))return fail("bad family table");
  if(h.procedureCount>4096||!detail::span(size,h.procedures,h.procedureCount,sizeof(Procedure)))return fail("bad procedure table");
  if(!okStr(h.source))return fail("bad source");
  Pack p;p.base=data;p.size=size;
  for(uint32_t i=0;i<h.familyCount;i++){
    const Family &f=p.family(i);
    if(!f.id[0]||f.id[7]||!okStr(f.label))return fail("bad family");
    if(!detail::span(size,f.records,f.recordCount,sizeof(Record))||!detail::span(size,f.guides,f.guideCount,sizeof(Guide))||
       !detail::span(size,f.library,f.libraryCount,sizeof(Library)))return fail("bad family span");
    for(uint16_t k=0;k<f.recordCount;k++){
      const Record &r=p.records(f)[k];
      if(!detail::code8(r.code)||!okStr(r.label)||!okStr(r.meaning)||!okStr(r.definition)||!okStr(r.notes))return fail("bad record");
      if(k&&strncmp(p.records(f)[k-1].code,r.code,8)>0)return fail("records out of order");
    }
    for(uint16_t k=0;k<f.guideCount;k++){
      const Guide &g=p.guides(f)[k];
      if(!detail::code8(g.code)||g.kind>EgsSymptom||g.valueCount>8||g.procedure>=h.procedureCount||!okStr(g.variant))return fail("bad guide");
      if(k&&strncmp(p.guides(f)[k-1].code,g.code,8)>0)return fail("guides out of order");
    }
    for(uint16_t k=0;k<f.libraryCount;k++){
      const Library &l=p.library(f)[k];
      if(l.procedure>=h.procedureCount||!okStr(l.variant)||!okStr(l.aliases))return fail("bad library entry");
    }
  }
  for(uint32_t i=0;i<h.procedureCount;i++){
    const Procedure &pr=p.procedure(i);
    if(!pr.stepCount||pr.stepCount>MaxSteps||!detail::span(size,pr.steps,pr.stepCount,sizeof(Step)))return fail("bad procedure");
    if(!okStr(pr.title)||!okStr(pr.conditions)||!okStr(pr.causes)||!okStr(pr.sourceFile)||!okStr(pr.sourceId)||!okStr(pr.pages))return fail("bad procedure text");
    if(!p.step(pr,pr.entryStep))return fail("missing entry step");
    for(uint16_t k=0;k<pr.stepCount;k++){
      const Step &s=p.steps(pr)[k];
      if(s.choiceCount>MaxChoices||!detail::span(size,s.choices,s.choiceCount,sizeof(Choice)))return fail("bad step");
      if(!okStr(s.text)||!okStr(s.sourceText)||!okStr(s.review)||!okStr(s.pages))return fail("bad step text");
      for(uint8_t c=0;c<s.choiceCount;c++){
        const Choice &ch=p.choices(s)[c];
        if(!okStr(ch.label)||!okStr(ch.text))return fail("bad choice");
        if(ch.target&&!p.step(pr,ch.target))return fail("route to a missing step");
      }
    }
  }
  if(error)*error="";
  return p;
}

// First record of a code in a family's sorted catalog, and how many records it has.
inline const Record *findRecords(const Pack &p,const Family &f,const char *code,uint16_t &count) {
  count=0;if(!p.ready()||!code)return nullptr;
  const Record *r=p.records(f);
  int lo=0,hi=f.recordCount;
  while(lo<hi){const int mid=(lo+hi)/2;if(strncmp(r[mid].code,code,8)<0)lo=mid+1;else hi=mid;}
  int end=lo;while(end<f.recordCount&&strncmp(r[end].code,code,8)==0)end++;
  count=uint16_t(end-lo);
  return count?&r[lo]:nullptr;
}
// The web resolver's sub-fault rule: CR2 failure masks match every set bit of a
// record's mask; EGS symptoms match by value.
inline bool subFaultMatches(uint8_t kind,uint8_t value,const Record &r) {
  if(!(r.flags&1))return false;
  if(kind==Cr2Mask)return r.subFault>0&&(value&r.subFault)==r.subFault;
  if(kind==EgsSymptom)return r.subFault==value;
  return false;
}
// Troubleshooting entries for a code. With a known sub-fault only verified
// selectors that match it are returned (the web viewer's rule); without one,
// every entry for the code is returned and *matched is false.
inline uint16_t findGuides(const Pack &p,const Family &f,const char *code,bool subKnown,uint8_t kind,uint8_t value,
                           uint16_t *out,uint16_t max,bool *matched=nullptr) {
  if(matched)*matched=subKnown;
  if(!p.ready()||!code)return 0;
  uint16_t n=0;const Guide *g=p.guides(f);
  for(uint16_t i=0;i<f.guideCount&&n<max;i++){
    if(strncmp(g[i].code,code,8)!=0)continue;
    if(subKnown){
      if(!(g[i].flags&GuideVerified)||g[i].kind!=kind)continue;
      bool any=false;
      for(uint8_t k=0;k<g[i].valueCount;k++){
        const uint8_t v=g[i].values[k];
        if(kind==Cr2Mask?(v&&!(v&(v-1))&&(value&v)==v):value==v){any=true;break;}
      }
      if(!any)continue;
    }
    out[n++]=i;
  }
  return n;
}

}  // namespace dtc_pack
