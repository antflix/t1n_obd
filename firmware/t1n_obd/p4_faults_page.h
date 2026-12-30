#pragma once
// Touchscreen Faults page and troubleshooting walkthrough.
// Fault codes come from the automatic engine and transmission scans
// (38_autonomous_monitor.ino), copied for the display by p4PublishReadings.
// Descriptions and procedures come from the fault-reference pack in PSRAM
// (40_dtc_pack.ino). Pack text is never freed, so wrapped labels point straight
// at it; a truncated (LONG_DOT) label always gets a copy, since LVGL writes the
// dots into the text it is given.
// The walkthrough follows the web viewer (firmware/sdcard/troubleshooting.js):
// pick a condition, review it, then answer step by step; Back undoes the last
// answer; a choice without a target shows its result; unresolved choices are
// disabled. Nothing here sends anything to a module.
#include "fault_reference.h"
#include "egs_freeze_frame.h"
#include <esp_heap_caps.h>

struct P4FaultCode { uint16_t raw; uint8_t status; bool unread; DtcSubFault detail; };
struct P4FaultModule { bool baseline; uint8_t count; uint32_t scannedAgoMs; P4FaultCode codes[32]; };
struct P4FaultsSnapshot {
  P4FaultModule module[2];
  uint32_t revision;
  egs_snapshot::Snapshot transmissionFrames[32];
};
static P4FaultsSnapshot p4FaultsShared{};
static P4FaultsSnapshot p4ReadFaults() {
  portENTER_CRITICAL(&p4SnapshotLock);const P4FaultsSnapshot s=p4FaultsShared;portEXIT_CRITICAL(&p4SnapshotLock);
  return s;
}
dtc_pack::Pack dtcPackRead();  // 40_dtc_pack.ino

// Clear codes: the touchscreen queues one request for a module; the main loop
// sends it (faultClearModule, the same path as the web page) and posts the
// result. One request at a time.
struct P4FaultClear { bool asked; uint8_t module; uint32_t done; int status; char message[112]; };
static P4FaultClear p4FaultClearShared{};
static bool p4FaultQueueClear(uint8_t module) {
  portENTER_CRITICAL(&p4SnapshotLock);
  const bool ok=!p4FaultClearShared.asked;
  if(ok){p4FaultClearShared.asked=true;p4FaultClearShared.module=module;}
  portEXIT_CRITICAL(&p4SnapshotLock);
  return ok;
}
static P4FaultClear p4FaultClearRead() {
  portENTER_CRITICAL(&p4SnapshotLock);const P4FaultClear c=p4FaultClearShared;portEXIT_CRITICAL(&p4SnapshotLock);
  return c;
}
#ifndef P4_NATIVE_UI_TEST
int faultClearModule(uint8_t module,String &message);  // 20_engine_dtc.ino
// Main diagnostic task only.
static void p4ApplyFaultClear() {
  const P4FaultClear asked=p4FaultClearRead();
  if(!asked.asked)return;
  String message;const int status=faultClearModule(asked.module,message);
  portENTER_CRITICAL(&p4SnapshotLock);
  p4FaultClearShared.asked=false;p4FaultClearShared.status=status;p4FaultClearShared.done++;
  snprintf(p4FaultClearShared.message,sizeof(p4FaultClearShared.message),"%s",message.c_str());
  portEXIT_CRITICAL(&p4SnapshotLock);
}
#endif

// Seen codes: a code whose details are shown on the Faults page is marked read,
// as opening it on the web page does, so the start-up check and the NEW tag
// only count codes the driver has not looked at. The display task queues the
// code; the main loop removes it from the saved unread list.
struct P4FaultSeenItem { uint8_t module; uint16_t raw; };
struct P4FaultSeen { uint8_t count; P4FaultSeenItem item[8]; };
static P4FaultSeen p4FaultSeenShared{};
static void p4FaultQueueSeen(uint8_t module,uint16_t raw) {
  portENTER_CRITICAL(&p4SnapshotLock);
  P4FaultSeen &q=p4FaultSeenShared;bool queued=false;
  for(uint8_t i=0;i<q.count;i++)if(q.item[i].module==module&&q.item[i].raw==raw)queued=true;
  // A full queue drops the request; the code stays NEW and is queued again
  // the next time its details are shown.
  if(!queued&&q.count<8)q.item[q.count++]={module,raw};
  portEXIT_CRITICAL(&p4SnapshotLock);
}
static P4FaultSeen p4FaultTakeSeen() {
  portENTER_CRITICAL(&p4SnapshotLock);const P4FaultSeen q=p4FaultSeenShared;p4FaultSeenShared.count=0;portEXIT_CRITICAL(&p4SnapshotLock);
  return q;
}
#ifndef P4_NATIVE_UI_TEST
bool faultAcknowledge(uint32_t id);  // 38_autonomous_monitor.ino
// Main diagnostic task only.
static void p4ApplyFaultSeen() {
  const P4FaultSeen q=p4FaultTakeSeen();
  for(uint8_t i=0;i<q.count;i++)
    if(const uint32_t id=faultInbox.find(q.item[i].module,q.item[i].raw))faultAcknowledge(id);
}
#endif

static constexpr uint8_t P4_FAULT_MODULES[2]={0,2};
static const char *const P4_FAULT_TAB[2]={"Engine","Transmission"};
static lv_obj_t *p4FaultClearButton;
static uint32_t p4FaultClearArmedUntil=0,p4FaultClearSeen=0;
static int p4FaultClearArmedTab=-1;
static bool p4FaultClearWaiting=false;
static lv_obj_t *p4FaultTabs[2],*p4FaultSummary,*p4FaultList,*p4FaultTitle,*p4FaultStatus,*p4FaultBody,*p4FaultGuide,*p4FaultGuideNote;
static int p4FaultTab=0,p4FaultSel=0,p4FaultShownTab=-1,p4FaultShownSel=-1;
static uint32_t p4FaultShownRev=0;
static bool p4FaultShownPack=false;
static P4FaultsSnapshot p4FaultView{};
static fault_ref::Resolved p4FaultResolved;
static char p4FaultCode[8]="";

static lv_obj_t *p4Wrap(lv_obj_t *parent,const char *text,const lv_font_t *font,int width,lv_style_t *style=&p4StyleText,bool isStatic=false) {
  lv_obj_t *l=lv_label_create(parent);
  lv_obj_add_style(l,style,0);lv_obj_set_style_text_font(l,font,0);
  lv_label_set_long_mode(l,LV_LABEL_LONG_WRAP);lv_obj_set_width(l,width);
  if(isStatic)lv_label_set_text_static(l,text);else lv_label_set_text(l,text);
  return l;
}
static lv_obj_t *p4Column(lv_obj_t *parent,int x,int y,int w,int h,int gap=10) {
  lv_obj_t *c=lv_obj_create(parent);lv_obj_remove_style_all(c);
  lv_obj_set_pos(c,x,y);lv_obj_set_size(c,w,h);
  lv_obj_set_flex_flow(c,LV_FLEX_FLOW_COLUMN);lv_obj_set_style_pad_row(c,gap,0);
  lv_obj_set_scroll_dir(c,LV_DIR_VER);lv_obj_set_scrollbar_mode(c,LV_SCROLLBAR_MODE_ACTIVE);
  return c;
}

// ---------------------------------------------------------------------------
// Laid-out manual text. Pack v2 strings hold one block per line: the first
// character is the kind (scripts/build_dtc_pack.py), \x02..\x03 is bold text.
// Span text is copied into a PSRAM arena that lives as long as the view, so a
// long procedure does not fill the LVGL pool; the arena is reset only after the
// view's objects are deleted. When it is full, LVGL keeps its own copy.
struct P4Arena { char *buf=nullptr; size_t cap=0,used=0; };
static P4Arena p4GuideArenaMem;
static bool p4ArenaRoom(P4Arena *a,size_t n) {
  if(!a)return false;
  if(!a->buf){
    a->buf=(char*)heap_caps_malloc(96*1024,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    a->cap=a->buf?96*1024:0;a->used=0;
  }
  return a->buf&&a->used+n+1<=a->cap;
}
// Adds text with bold runs to a span group. Text goes in the arena when it
// fits; otherwise LVGL copies it, in pieces small enough for the stack buffer.
static void p4Spans(lv_obj_t *g,P4Arena *arena,const char *t,size_t len,const lv_font_t *bold,uint32_t boldColor,bool allBold=false,const char *prefix="") {
  bool strong=allBold;size_t i=0;
  const size_t pl=strlen(prefix);
  while(i<len){
    size_t j=i;
    while(j<len&&t[j]!='\x02'&&t[j]!='\x03')j++;
    for(size_t at=i;at<j;){
      // A newline only takes effect with text after it in the same span, so
      // a caller's line break (prefix) is joined to the first piece.
      const size_t pre=at==0?pl:0;
      size_t n=j-at;
      lv_span_t *s=lv_spangroup_new_span(g);
      if(p4ArenaRoom(arena,pre+n)){
        char *kept=arena->buf+arena->used;memcpy(kept,prefix,pre);memcpy(kept+pre,t+at,n);kept[pre+n]=0;arena->used+=pre+n+1;lv_span_set_text_static(s,kept);
      }else{
        char piece[160];if(n>sizeof(piece)-1-pre)n=sizeof(piece)-1-pre;memcpy(piece,prefix,pre);memcpy(piece+pre,t+at,n);piece[pre+n]=0;lv_span_set_text(s,piece);
      }
      if(strong){lv_style_set_text_font(&s->style,bold);lv_style_set_text_color(&s->style,lv_color_hex(boldColor));}
      at+=n;
    }
    if(j<len){strong=allBold||t[j]=='\x02';j++;}
    i=j;
  }
}
// A span whose text is kept in the arena (or copied by LVGL when it is full).
static lv_span_t *p4SpanCopy(lv_obj_t *g,P4Arena *arena,const char *text) {
  lv_span_t *s=lv_spangroup_new_span(g);const size_t n=strlen(text);
  if(p4ArenaRoom(arena,n)){char *kept=arena->buf+arena->used;memcpy(kept,text,n+1);arena->used+=n+1;lv_span_set_text_static(s,kept);}
  else lv_span_set_text(s,text);
  return s;
}
static lv_obj_t *p4Rich(lv_obj_t *parent,P4Arena *arena,const char *t,size_t len,int width,const lv_font_t *font,const lv_font_t *bold,uint32_t color,bool allBold=false) {
  lv_obj_t *g=lv_spangroup_create(parent);
  lv_obj_clear_flag(g,LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_width(g,width);lv_obj_set_height(g,LV_SIZE_CONTENT);
  lv_spangroup_set_mode(g,LV_SPAN_MODE_BREAK);
  lv_obj_set_style_text_font(g,allBold?bold:font,0);lv_obj_set_style_text_color(g,lv_color_hex(color),0);
  lv_obj_set_style_text_line_space(g,4,0);
  p4Spans(g,arena,t,len,bold,color,allBold);
  lv_spangroup_refr_mode(g);
  return g;
}
static lv_obj_t *p4Box(lv_obj_t *parent,int width,lv_flex_flow_t flow=LV_FLEX_FLOW_COLUMN,int gap=4) {
  lv_obj_t *b=lv_obj_create(parent);lv_obj_remove_style_all(b);
  lv_obj_clear_flag(b,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_width(b,width);lv_obj_set_height(b,LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(b,flow);lv_obj_set_style_pad_row(b,gap,0);lv_obj_set_style_pad_column(b,gap,0);
  return b;
}
// A labelled card with a coloured left edge: warnings, cautions, notes, after-repair checks.
static lv_obj_t *p4Callout(lv_obj_t *parent,int width,uint32_t color,const char *label) {
  lv_obj_t *b=p4Box(parent,width,LV_FLEX_FLOW_COLUMN,6);
  lv_obj_set_style_bg_color(b,lv_color_hex(p4Pal().raised),0);lv_obj_set_style_bg_opa(b,LV_OPA_COVER,0);
  lv_obj_set_style_radius(b,8,0);
  lv_obj_set_style_border_side(b,LV_BORDER_SIDE_LEFT,0);lv_obj_set_style_border_width(b,5,0);lv_obj_set_style_border_color(b,lv_color_hex(color),0);
  lv_obj_set_style_pad_left(b,14,0);lv_obj_set_style_pad_right(b,14,0);lv_obj_set_style_pad_ver(b,10,0);
  lv_obj_t *l=lv_label_create(b);lv_label_set_text(l,label);
  lv_obj_set_style_text_font(l,&p4_font_bold_16,0);lv_obj_set_style_text_color(l,lv_color_hex(color),0);
  return b;
}
static constexpr int P4_CALLOUT_INSET=33;  // border 5 + padding 14 + 14
// A row with a fixed marker column: step numbers and bullets keep a hanging indent.
static lv_obj_t *p4MarkerRow(lv_obj_t *parent,int width,const char *marker,bool badge) {
  lv_obj_t *r=p4Box(parent,width,LV_FLEX_FLOW_ROW,12);
  lv_obj_t *m=lv_label_create(r);lv_label_set_text(m,marker);
  if(badge){
    lv_obj_set_size(m,30,30);lv_obj_set_style_radius(m,LV_RADIUS_CIRCLE,0);
    lv_obj_set_style_bg_color(m,lv_color_hex(p4Pal().select),0);lv_obj_set_style_bg_opa(m,LV_OPA_COVER,0);
    lv_obj_set_style_border_color(m,lv_color_hex(p4Pal().accent),0);lv_obj_set_style_border_width(m,1,0);
    lv_obj_set_style_text_align(m,LV_TEXT_ALIGN_CENTER,0);lv_obj_set_style_pad_top(m,6,0);
    lv_obj_set_style_text_font(m,&p4_font_bold_16,0);lv_obj_set_style_text_color(m,lv_color_hex(p4Pal().text),0);
  }else{
    lv_obj_set_width(m,30);lv_obj_set_style_text_align(m,LV_TEXT_ALIGN_CENTER,0);
    lv_obj_set_style_text_font(m,&p4_font_bold_20,0);lv_obj_set_style_text_color(m,lv_color_hex(p4Pal().accent),0);
  }
  return r;
}
static constexpr int P4_MARKER=42;
// Section title with an accent underline.
static lv_obj_t *p4Section(lv_obj_t *parent,const char *text,const lv_font_t *font=&p4_font_bold_20) {
  lv_obj_t *l=lv_label_create(parent);lv_label_set_text(l,text);
  lv_obj_add_style(l,&p4StyleText,0);lv_obj_set_style_text_font(l,font,0);
  lv_obj_set_style_border_side(l,LV_BORDER_SIDE_BOTTOM,0);lv_obj_set_style_border_width(l,2,0);
  lv_obj_set_style_border_color(l,lv_color_hex(p4Pal().accent),0);
  lv_obj_set_style_pad_bottom(l,5,0);lv_obj_set_style_pad_top(l,10,0);
  return l;
}

// Lays out a block string in a flex column. Actions are numbered from `number`;
// the next number is returned so a caller can continue the count.
static int p4Blocks(lv_obj_t *col,P4Arena *arena,const char *s,int width,int number=0,bool skipQuestion=false) {
  const P4Palette &p=p4Pal();
  const lv_font_t *body=&lv_font_montserrat_20,*bold=&p4_font_bold_20;
  while(s&&*s){
    const char *end=strchr(s,'\n');
    const size_t n=end?size_t(end-s):strlen(s);
    if(n>1){
      const char k=s[0],*t=s+1;size_t tl=n-1;
      switch(k){
        case 'W':case 'C':case 'N':case 'V':{
          const uint32_t color=k=='W'?p.bad:k=='C'?p.warn:k=='N'?p.accent:p.ok;
          const char *label=k=='W'?LV_SYMBOL_WARNING "  WARNING":k=='C'?LV_SYMBOL_WARNING "  CAUTION":k=='N'?"NOTE":LV_SYMBOL_REFRESH "  AFTER THE REPAIR";
          p4Rich(p4Callout(col,width,color,label),arena,t,tl,width-P4_CALLOUT_INSET,body,bold,p.text);
          break;
        }
        case 'A':{
          char num[8];snprintf(num,sizeof(num),"%d",++number);
          p4Rich(p4MarkerRow(col,width,num,true),arena,t,tl,width-P4_MARKER,body,bold,p.text);
          break;
        }
        case 'B':p4Rich(p4MarkerRow(col,width,"\xE2\x80\xA2",false),arena,t,tl,width-P4_MARKER,body,bold,p.text);break;
        case 'Q':{if(skipQuestion)break;lv_obj_t *q=p4Rich(col,arena,t,tl,width,body,bold,p.accent,true);lv_obj_set_style_pad_top(q,4,0);break;}
        case 'D':{
          lv_obj_t *r=p4Box(col,width,LV_FLEX_FLOW_ROW,10);
          lv_obj_t *i=lv_label_create(r);lv_label_set_text(i,LV_SYMBOL_OK);lv_obj_set_style_text_font(i,body,0);lv_obj_set_style_text_color(i,lv_color_hex(p.ok),0);
          p4Rich(r,arena,t,tl,width-40,body,bold,p.ok,true);
          break;
        }
        case 'G':{
          lv_obj_t *r=p4Box(col,width,LV_FLEX_FLOW_ROW,10);
          lv_obj_t *i=lv_label_create(r);lv_label_set_text(i,LV_SYMBOL_RIGHT);lv_obj_set_style_text_font(i,body,0);lv_obj_set_style_text_color(i,lv_color_hex(p.muted),0);
          p4Rich(r,arena,t,tl,width-40,body,bold,p.muted);
          break;
        }
        case 'L':{
          const char *sep=(const char*)memchr(t,'\x1f',tl);
          lv_obj_t *g=lv_spangroup_create(col);lv_obj_clear_flag(g,LV_OBJ_FLAG_CLICKABLE);
          lv_obj_set_width(g,width);lv_obj_set_height(g,LV_SIZE_CONTENT);lv_spangroup_set_mode(g,LV_SPAN_MODE_BREAK);
          lv_obj_set_style_text_font(g,body,0);lv_obj_set_style_text_color(g,lv_color_hex(p.text),0);lv_obj_set_style_text_line_space(g,4,0);
          if(sep){p4Spans(g,arena,t,size_t(sep-t),bold,p.accent,true);lv_span_set_text_static(lv_spangroup_new_span(g),"   ");tl-=size_t(sep-t)+1;t=sep+1;}
          p4Spans(g,arena,t,tl,bold,p.text);lv_spangroup_refr_mode(g);
          break;
        }
        case 'H':p4Rich(col,arena,t,tl,width,body,bold,p.text,true);break;
        default:p4Rich(col,arena,t,tl,width,body,bold,p.text);break;
      }
    }
    s=end?end+1:nullptr;
  }
  return number;
}

// Compact form for the full procedure: one span group for a whole block
// string, so a long procedure stays small in the LVGL pool. Each block starts
// on a new line (unless it is the first and `newline` is false), after `indent`.
static void p4CompactBlocks(lv_obj_t *g,P4Arena *arena,const char *s,const char *indent="",bool newline=false) {
  const P4Palette &p=p4Pal();
  int number=0;bool first=true;
  while(s&&*s){
    const char *end=strchr(s,'\n');
    const size_t n=end?size_t(end-s):strlen(s);
    if(n>1){
      const char k=s[0],*t=s+1;size_t tl=n-1;
      char prefix[24];snprintf(prefix,sizeof(prefix),"%s%s",first&&!newline?"":"\n",indent);
      first=false;
      char lead[32]="";uint32_t color=p.accent;
      switch(k){
        case 'W':snprintf(lead,sizeof(lead),"WARNING  ");color=p.bad;break;
        case 'C':snprintf(lead,sizeof(lead),"CAUTION  ");color=p.warn;break;
        case 'N':snprintf(lead,sizeof(lead),"NOTE  ");break;
        case 'V':snprintf(lead,sizeof(lead),"AFTER THE REPAIR  ");color=p.ok;break;
        case 'D':snprintf(lead,sizeof(lead),LV_SYMBOL_OK "  ");color=p.ok;break;
        case 'A':snprintf(lead,sizeof(lead),"%d.  ",++number);break;
        case 'B':snprintf(lead,sizeof(lead),"\xE2\x80\xA2  ");break;
        default:break;
      }
      if(k=='L'){
        const char *sep=(const char*)memchr(t,'\x1f',tl);
        if(sep){
          p4Spans(g,arena,t,size_t(sep-t),&p4_font_bold_20,p.accent,true,prefix);prefix[0]=0;
          lv_span_set_text_static(lv_spangroup_new_span(g),"   ");tl-=size_t(sep-t)+1;t=sep+1;
        }
      }
      if(*lead){
        char head[64];snprintf(head,sizeof(head),"%s%s",prefix,lead);prefix[0]=0;
        lv_span_t *x=p4SpanCopy(g,arena,head);lv_style_set_text_font(&x->style,&p4_font_bold_20);lv_style_set_text_color(&x->style,lv_color_hex(color));
      }
      p4Spans(g,arena,t,tl,&p4_font_bold_20,k=='Q'?p.accent:p.text,k=='Q'||k=='H',prefix);
    }
    s=end?end+1:nullptr;
  }
}

// ---------------------------------------------------------------------------
// Walkthrough overlay.
struct P4GuideNode { uint16_t step; int8_t choice; };  // choice -1: showing the step
struct P4GuideSaved { int16_t proc=-1; uint8_t depth=0; P4GuideNode trail[64]; };
static lv_obj_t *p4GuidePage,*p4GuideEyebrow,*p4GuideTitle,*p4GuideArea,*p4GuideFooter;
static dtc_pack::Pack p4GuidePack;
static int p4GuideFamily=-1,p4GuideProc=-1;
static bool p4GuideLibrary=false,p4GuideMatched=false,p4GuideSubKnown=false;
static uint16_t p4GuideEntries[64],p4GuideEntryCount=0;
static uint32_t p4GuideVariant=0;  // string offset of the chosen condition
static P4GuideNode p4GuideTrail[64];
static uint8_t p4GuideDepth=0;
static P4GuideSaved p4GuideSaves[4];
static uint8_t p4GuideSaveNext=0;
static char p4GuideIntro[320]="",p4GuideCode[8]="";

static void p4GuideRemember() {
  if(p4GuideProc<0||!p4GuideDepth)return;
  P4GuideSaved *slot=nullptr;
  for(auto &s:p4GuideSaves)if(s.proc==p4GuideProc)slot=&s;
  if(!slot){slot=&p4GuideSaves[p4GuideSaveNext];p4GuideSaveNext=(p4GuideSaveNext+1)%4;}
  slot->proc=int16_t(p4GuideProc);slot->depth=p4GuideDepth;memcpy(slot->trail,p4GuideTrail,sizeof(P4GuideNode)*p4GuideDepth);
}
static const P4GuideSaved *p4GuideSavedFor(int proc) {
  for(const auto &s:p4GuideSaves)if(s.proc==proc&&s.depth)return &s;
  return nullptr;
}
static void p4GuideClose(lv_event_t *) {
  if(!p4GuidePage)return;
  p4GuideRemember();
  lv_obj_del(p4GuidePage);p4GuidePage=nullptr;
}
static void p4GuideReset() {
  lv_obj_clean(p4GuideArea);lv_obj_clean(p4GuideFooter);
  p4GuideArenaMem.used=0;  // the objects that used it are gone
  lv_obj_scroll_to_y(p4GuideArea,0,LV_ANIM_OFF);
}
static lv_obj_t *p4GuideFooterButton(const char *text,int x,int w,lv_event_cb_t cb,void *data=nullptr) {
  return p4Button(p4GuideFooter,text,x,0,w,56,cb,data);
}
static void p4GuideShowEntries();
static void p4GuideShowReview();
static void p4GuideShowStep();
static void p4GuideShowFamilies();
static void p4GuideEntryClicked(lv_event_t *e);

// A tappable row: a title and a muted second line.
static lv_obj_t *p4GuideRow(lv_obj_t *parent,const char *title,const char *sub,lv_event_cb_t cb,void *data,bool staticTitle) {
  lv_obj_t *b=p4Card(parent,0,0,956,76,&p4StyleRaised);
  lv_obj_add_style(b,&p4StyleDisabled,LV_STATE_DISABLED);
  lv_obj_add_flag(b,LV_OBJ_FLAG_CLICKABLE);p4PressFeedback(b);lv_obj_add_event_cb(b,cb,LV_EVENT_CLICKED,data);
  lv_obj_t *t=lv_label_create(b);lv_obj_add_style(t,&p4StyleText,0);lv_obj_set_style_text_font(t,&lv_font_montserrat_20,0);
  lv_label_set_long_mode(t,LV_LABEL_LONG_DOT);lv_obj_set_width(t,900);lv_obj_set_pos(t,18,12);
  // Always a copy: LONG_DOT writes the "..." into the label's own text buffer.
  (void)staticTitle;lv_label_set_text(t,title);
  lv_obj_t *s=p4Text(b,sub,18,44,&lv_font_montserrat_14,&p4StyleMuted);
  lv_obj_t *arrow=p4Text(b,LV_SYMBOL_RIGHT,0,0,&lv_font_montserrat_20,&p4StyleMuted);lv_obj_align(arrow,LV_ALIGN_RIGHT_MID,-16,0);
  (void)s;return b;
}
static const char *p4GuideFamilyLabel() {
  return p4GuideFamily>=0?p4GuidePack.str(p4GuidePack.family(uint32_t(p4GuideFamily)).label):"";
}
static void p4GuideHeader(const char *title) {
  char eyebrow[48];
  if(p4GuideFamily<0)snprintf(eyebrow,sizeof(eyebrow),"FAULT REFERENCE");
  else{
    char fam[9]={0};const char *id=p4GuidePack.family(uint32_t(p4GuideFamily)).id;
    for(int i=0;i<8&&id[i];i++)fam[i]=char(toupper((unsigned char)id[i]));
    if(p4GuideLibrary||!p4GuideCode[0])snprintf(eyebrow,sizeof(eyebrow),"%s",fam);else snprintf(eyebrow,sizeof(eyebrow),"%s  \xE2\x80\xA2  %s",fam,p4GuideCode);
  }
  p4SetText(p4GuideEyebrow,eyebrow);p4SetText(p4GuideTitle,title);
}

// Condition list for a code, or a module's procedure library.
static void p4GuideEntryClicked(lv_event_t *e) {
  if(p4Swiping())return;
  const int i=int(intptr_t(lv_event_get_user_data(e)));
  if(i<0||i>=p4GuideEntryCount||p4GuideFamily<0)return;
  const dtc_pack::Family &f=p4GuidePack.family(uint32_t(p4GuideFamily));
  if(p4GuideLibrary){const dtc_pack::Library &l=p4GuidePack.library(f)[p4GuideEntries[i]];p4GuideProc=l.procedure;p4GuideVariant=l.variant;}
  else{const dtc_pack::Guide &g=p4GuidePack.guides(f)[p4GuideEntries[i]];p4GuideProc=g.procedure;p4GuideVariant=g.variant;}
  p4GuideDepth=0;p4GuideShowReview();
}
static void p4GuideLibraryClicked(lv_event_t *) { if(!p4Swiping()){p4GuideRemember();p4GuideShowFamilies();} }
static void p4GuideShowEntries() {
  p4GuideReset();p4GuideProc=-1;
  p4GuideHeader(p4GuideLibrary?"Procedure library":"Troubleshooting");
  lv_obj_t *col=p4Column(p4GuideArea,0,0,976,420);
  const dtc_pack::Family &f=p4GuidePack.family(uint32_t(p4GuideFamily));
  if(p4GuideLibrary){
    char intro[160];snprintf(intro,sizeof(intro),"%s: manual reference procedures. Select one and confirm it applies to this vehicle.",p4GuideFamilyLabel());
    p4Wrap(col,intro,&lv_font_montserrat_20,956,&p4StyleMuted);
  }else p4Wrap(col,p4GuideIntro,&lv_font_montserrat_20,956,&p4StyleMuted);
  char sub[96];
  for(uint16_t i=0;i<p4GuideEntryCount;i++){
    uint32_t variant;uint16_t proc;
    if(p4GuideLibrary){const dtc_pack::Library &l=p4GuidePack.library(f)[p4GuideEntries[i]];variant=l.variant;proc=l.procedure;}
    else{const dtc_pack::Guide &g=p4GuidePack.guides(f)[p4GuideEntries[i]];variant=g.variant;proc=g.procedure;}
    const dtc_pack::Procedure &p=p4GuidePack.procedure(proc);
    snprintf(sub,sizeof(sub),"%s  \xE2\x80\xA2  %u steps",p4GuidePack.str(p.sourceId),unsigned(p.stepCount));
    p4GuideRow(col,p4GuidePack.str(variant),sub,p4GuideEntryClicked,(void*)(intptr_t)i,true);
  }
  p4GuideFooterButton(LV_SYMBOL_LIST "  All module procedures",0,330,p4GuideLibraryClicked);
}
static void p4GuideFamilyClicked(lv_event_t *e) {
  if(p4Swiping())return;
  const int i=int(intptr_t(lv_event_get_user_data(e)));
  if(i<0||uint32_t(i)>=p4GuidePack.familyCount())return;
  p4GuideFamily=i;p4GuideLibrary=true;p4GuideEntryCount=0;
  const dtc_pack::Family &f=p4GuidePack.family(uint32_t(i));
  for(uint16_t k=0;k<f.libraryCount&&p4GuideEntryCount<64;k++)p4GuideEntries[p4GuideEntryCount++]=k;
  p4GuideShowEntries();
}
static void p4GuideShowFamilies() {
  p4GuideReset();p4GuideProc=-1;p4GuideFamily=-1;p4GuideLibrary=true;p4GuideCode[0]=0;
  p4GuideHeader("Procedure library");
  lv_obj_t *col=p4Column(p4GuideArea,0,0,976,420);
  p4Wrap(col,"Procedures are grouped by the module in the source manuals. A named procedure is not an automatic match to a recorded code.",&lv_font_montserrat_20,956,&p4StyleMuted);
  char sub[48];
  for(uint32_t i=0;i<p4GuidePack.familyCount();i++){
    const dtc_pack::Family &f=p4GuidePack.family(i);
    if(!f.libraryCount)continue;
    snprintf(sub,sizeof(sub),"%u procedures",unsigned(f.libraryCount));
    p4GuideRow(col,p4GuidePack.str(f.label),sub,p4GuideFamilyClicked,(void*)(intptr_t)i,true);
  }
}

// Review: what the procedure covers, before the first step.
static void p4GuideStart(lv_event_t *) {
  if(p4Swiping()||p4GuideProc<0)return;
  const dtc_pack::Procedure &p=p4GuidePack.procedure(uint16_t(p4GuideProc));
  p4GuideTrail[0]={p.entryStep,-1};p4GuideDepth=1;p4GuideShowStep();
}
static void p4GuideResume(lv_event_t *) {
  if(p4Swiping())return;
  const P4GuideSaved *s=p4GuideSavedFor(p4GuideProc);
  if(!s){p4GuideStart(nullptr);return;}
  memcpy(p4GuideTrail,s->trail,sizeof(P4GuideNode)*s->depth);p4GuideDepth=s->depth;p4GuideShowStep();
}
static void p4GuideBackToEntries(lv_event_t *) {
  if(p4Swiping())return;
  p4GuideRemember();
  if(p4GuideLibrary&&p4GuideFamily<0)p4GuideShowFamilies();else p4GuideShowEntries();
}
static void p4GuideShowFull(lv_event_t *);
static void p4GuideProvenance(lv_obj_t *parent,const dtc_pack::Procedure &p,uint32_t pages,int width) {
  char text[200];
  const char *pg=p4GuidePack.str(pages?pages:p.pages);
  snprintf(text,sizeof(text),"Source: %s%s%s",p4GuidePack.str(p.sourceFile),*pg?"  \xE2\x80\xA2  PDF pages ":"",pg);
  p4Wrap(parent,text,&lv_font_montserrat_14,width,&p4StyleMuted);
}
static void p4GuideCauses(lv_obj_t *col,const dtc_pack::Procedure &p,int width) {
  if(!*p4GuidePack.str(p.causes))return;
  p4Section(col,"Possible causes");
  p4Blocks(col,&p4GuideArenaMem,p4GuidePack.str(p.causes),width);
}
static void p4GuideShowReview() {
  p4GuideReset();
  const dtc_pack::Procedure &p=p4GuidePack.procedure(uint16_t(p4GuideProc));
  p4GuideHeader("Procedure overview");
  lv_obj_t *col=p4Column(p4GuideArea,0,0,976,420,12);
  p4Wrap(col,p4GuidePack.str(p4GuideVariant),&p4_font_bold_24,956,&p4StyleText,true);
  if(*p4GuidePack.str(p.conditions)){
    p4Section(col,"When it sets");
    p4Blocks(col,&p4GuideArenaMem,p4GuidePack.str(p.conditions),956);
  }
  p4GuideCauses(col,p,956);
  p4GuideProvenance(col,p,0,956);
  p4Wrap(col,"Confirm the fault condition and module against your service information before following these steps. Your place is kept on this display until it restarts.",&lv_font_montserrat_14,956,&p4StyleMuted);
  const bool saved=p4GuideSavedFor(p4GuideProc)!=nullptr;
  int x=0;
  if(saved){p4GuideFooterButton("Continue last step",x,260,p4GuideResume);x+=272;}
  lv_obj_t *start=p4GuideFooterButton(saved?"Start over":"Start troubleshooting",x,saved?200:280,p4GuideStart);x+=saved?212:292;
  if(!saved)p4Check(start,true);
  p4GuideFooterButton("Full procedure",x,220,p4GuideShowFull);x+=232;
  if(p4GuideLibrary||p4GuideEntryCount>1)p4GuideFooterButton(p4GuideLibrary?"Other procedures":"Other conditions",x,240,p4GuideBackToEntries);
}

// Steps.
static void p4GuideChoice(lv_event_t *e) {
  if(p4Swiping()||!p4GuideDepth)return;
  const int c=int(intptr_t(lv_event_get_user_data(e)));
  P4GuideNode &node=p4GuideTrail[p4GuideDepth-1];
  if(node.choice>=0)return;
  const dtc_pack::Procedure &p=p4GuidePack.procedure(uint16_t(p4GuideProc));
  const dtc_pack::Step *s=p4GuidePack.step(p,node.step);
  if(!s||c<0||c>=s->choiceCount)return;
  const dtc_pack::Choice &ch=p4GuidePack.choices(*s)[c];
  if(ch.unresolved)return;
  if(p4GuideDepth==64){memmove(p4GuideTrail,p4GuideTrail+1,sizeof(P4GuideNode)*63);p4GuideDepth--;}
  p4GuideTrail[p4GuideDepth++]=ch.target?P4GuideNode{ch.target,-1}:P4GuideNode{node.step,int8_t(c)};
  p4GuideShowStep();
}
static void p4GuideBack(lv_event_t *) {
  if(p4Swiping())return;
  if(p4GuideDepth>1){p4GuideDepth--;p4GuideShowStep();}
  else p4GuideShowReview();
}
static void p4GuideFinish(lv_event_t *) { if(!p4Swiping()){p4GuideRemember();p4GuideClose(nullptr);} }
static void p4GuideShowStep() {
  p4GuideReset();
  const dtc_pack::Procedure &p=p4GuidePack.procedure(uint16_t(p4GuideProc));
  const P4GuideNode node=p4GuideTrail[p4GuideDepth-1];
  const dtc_pack::Step *s=p4GuidePack.step(p,node.step);
  if(!s){p4GuideShowReview();return;}
  const dtc_pack::Choice *outcome=node.choice>=0&&node.choice<s->choiceCount?&p4GuidePack.choices(*s)[node.choice]:nullptr;
  char title[64];
  if(outcome)snprintf(title,sizeof(title),"Step %u result",unsigned(s->number));
  else snprintf(title,sizeof(title),"Step %u of %u",unsigned(s->number),unsigned(p.stepCount));
  p4GuideHeader(title);
  lv_obj_t *text=p4Column(p4GuideArea,0,0,604,420,12);
  char eyebrow[96];
  if(outcome)snprintf(eyebrow,sizeof(eyebrow),"YOU ANSWERED: %s",p4GuidePack.str(outcome->label));
  else snprintf(eyebrow,sizeof(eyebrow),"STEP %02u  \xE2\x80\xA2  %u-STEP PROCEDURE",unsigned(s->number),unsigned(p.stepCount));
  lv_obj_t *eb=p4Wrap(text,eyebrow,&p4_font_bold_16,584,&p4StyleMuted);(void)eb;
  if(outcome)p4Section(text,"What to do");
  const char *body=outcome?p4GuidePack.str(outcome->text):p4GuidePack.str(s->text);
  // The question sits above the answers, so it stays in view on a long step.
  const char *question=nullptr;size_t questionLen=0;
  if(!outcome)for(const char *q=body;q&&*q;){
    const char *end=strchr(q,'\n');
    if(*q=='Q'){question=q+1;questionLen=end?size_t(end-q-1):strlen(q+1);}
    q=end?end+1:nullptr;
  }
  if(*body)p4Blocks(text,&p4GuideArenaMem,body,580,0,question!=nullptr);
  else p4Wrap(text,"No further instruction in the source.",&lv_font_montserrat_20,580,&p4StyleMuted);
  bool unresolved=false;
  for(uint8_t c=0;c<s->choiceCount;c++)unresolved|=p4GuidePack.choices(*s)[c].unresolved!=0;
  if(!outcome&&unresolved)p4Wrap(text,"See the factory procedure for the next step on this answer.",&lv_font_montserrat_14,584,&p4StyleMuted);
  p4GuideProvenance(text,p,s->pages,584);
  lv_obj_t *answers=p4Column(p4GuideArea,620,0,356,420,12);
  if(question){
    lv_obj_t *qh=lv_label_create(answers);lv_label_set_text(qh,"QUESTION");
    lv_obj_set_style_text_font(qh,&p4_font_bold_16,0);lv_obj_set_style_text_color(qh,lv_color_hex(p4Pal().muted),0);
    p4Rich(answers,&p4GuideArenaMem,question,questionLen,340,&p4_font_bold_20,&p4_font_bold_20,p4Pal().accent,true);
  }
  if(outcome||!s->choiceCount){
    lv_obj_t *b=p4Button(answers,"Finish",0,0,340,64,p4GuideFinish);p4Check(b,true);
  }else for(uint8_t c=0;c<s->choiceCount;c++){
    const dtc_pack::Choice &ch=p4GuidePack.choices(*s)[c];
    char label[96];
    if(ch.unresolved)snprintf(label,sizeof(label),"%s  \xE2\x80\xA2  See manual",p4GuidePack.str(ch.label));
    else if(ch.target)snprintf(label,sizeof(label),"%s  " LV_SYMBOL_RIGHT "  Step %u",p4GuidePack.str(ch.label),unsigned(ch.target));
    else snprintf(label,sizeof(label),"%s  " LV_SYMBOL_RIGHT "  Result",p4GuidePack.str(ch.label));
    lv_obj_t *b=p4Button(answers,label,0,0,340,72,p4GuideChoice,(void*)(intptr_t)c);
    lv_obj_t *l=lv_obj_get_child(b,0);lv_label_set_long_mode(l,LV_LABEL_LONG_WRAP);lv_obj_set_width(l,316);
    lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);lv_obj_center(l);
    if(c==0)p4Check(b,true);
    if(ch.unresolved)p4Enable(b,false);
  }
  p4GuideFooterButton(LV_SYMBOL_LEFT "  Back",0,180,p4GuideBack);
  p4GuideFooterButton("Full procedure",192,220,p4GuideShowFull);
  char where[64];snprintf(where,sizeof(where),"%u answer%s so far",unsigned(p4GuideDepth-1),p4GuideDepth==2?"":"s");
  lv_obj_t *w=p4Text(p4GuideFooter,where,430,18,&lv_font_montserrat_14,&p4StyleMuted);(void)w;
  p4GuideRemember();
}
static void p4GuideReturn(lv_event_t *) { if(p4Swiping())return; if(p4GuideDepth)p4GuideShowStep();else p4GuideShowReview(); }
// One span group per step: its blocks, then each answer and where it leads.
static void p4GuideFullStep(lv_obj_t *col,const dtc_pack::Step &st,int width) {
  char head[24];snprintf(head,sizeof(head),"Step %u",unsigned(st.number));
  p4Section(col,head);
  lv_obj_t *g=lv_spangroup_create(col);lv_obj_clear_flag(g,LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_width(g,width);lv_obj_set_height(g,LV_SIZE_CONTENT);lv_spangroup_set_mode(g,LV_SPAN_MODE_BREAK);
  lv_obj_set_style_text_font(g,&lv_font_montserrat_20,0);lv_obj_set_style_text_color(g,lv_color_hex(p4Pal().text),0);
  lv_obj_set_style_text_line_space(g,6,0);
  p4CompactBlocks(g,&p4GuideArenaMem,p4GuidePack.str(st.text));
  const dtc_pack::Choice *ch=p4GuidePack.choices(st);
  for(uint8_t c=0;c<st.choiceCount;c++){
    const char *label=p4GuidePack.str(ch[c].label);
    // A blank line before the first answer, then one answer per line.
    p4Spans(g,&p4GuideArenaMem,label,strlen(label),&p4_font_bold_20,p4Pal().accent,true,c?"\n":"\n\n");
    if(ch[c].unresolved){lv_span_set_text_static(lv_spangroup_new_span(g),"   " LV_SYMBOL_RIGHT "  See the factory procedure");continue;}
    if(ch[c].target){
      char target[24];snprintf(target,sizeof(target),"   " LV_SYMBOL_RIGHT "  Step %u",unsigned(ch[c].target));
      lv_style_set_text_color(&p4SpanCopy(g,&p4GuideArenaMem,target)->style,lv_color_hex(p4Pal().muted));
      continue;
    }
    p4CompactBlocks(g,&p4GuideArenaMem,p4GuidePack.str(ch[c].text),"      ",true);
  }
  lv_spangroup_refr_mode(g);
}
static void p4GuideShowFull(lv_event_t *) {
  if(p4Swiping()||p4GuideProc<0)return;
  p4GuideReset();
  const dtc_pack::Procedure &p=p4GuidePack.procedure(uint16_t(p4GuideProc));
  p4GuideHeader("Full procedure");
  lv_obj_t *col=p4Column(p4GuideArea,0,0,976,420,10);
  p4Wrap(col,p4GuidePack.str(p4GuideVariant),&p4_font_bold_24,956,&p4StyleText,true);
  p4GuideProvenance(col,p,0,956);
  p4GuideCauses(col,p,956);
  const dtc_pack::Step *steps=p4GuidePack.steps(p);
  for(uint16_t i=0;i<p.stepCount;i++)p4GuideFullStep(col,steps[i],956);
  p4GuideFooterButton(LV_SYMBOL_LEFT "  Return",0,200,p4GuideReturn);
}

static bool p4GuideOpenPage() {
  if(p4GuidePage)return true;
  if(p4Driving()){p4ShowToast("Stop the vehicle to open troubleshooting");return false;}
  p4GuidePack=dtcPackRead();
  if(!p4GuidePack.ready()){p4ShowToast("Fault reference not installed");return false;}
  p4GuidePage=p4Card(lv_scr_act(),0,0,1024,600,&p4StyleScreen);
  lv_obj_add_flag(p4GuidePage,LV_OBJ_FLAG_CLICKABLE);
  p4GuideEyebrow=p4Text(p4GuidePage,"",24,14,&lv_font_montserrat_14,&p4StyleMuted);
  p4GuideTitle=p4Text(p4GuidePage,"",24,34,&lv_font_montserrat_28);
  p4Button(p4GuidePage,LV_SYMBOL_CLOSE "  Close",856,14,148,56,p4GuideClose);
  p4GuideArea=lv_obj_create(p4GuidePage);lv_obj_remove_style_all(p4GuideArea);
  lv_obj_set_pos(p4GuideArea,24,104);lv_obj_set_size(p4GuideArea,976,420);lv_obj_clear_flag(p4GuideArea,LV_OBJ_FLAG_SCROLLABLE);
  p4GuideFooter=lv_obj_create(p4GuidePage);lv_obj_remove_style_all(p4GuideFooter);
  lv_obj_set_pos(p4GuideFooter,24,532);lv_obj_set_size(p4GuideFooter,976,56);lv_obj_clear_flag(p4GuideFooter,LV_OBJ_FLAG_SCROLLABLE);
  return true;
}
static void p4GuideRefresh() {
  if(p4GuidePage&&p4Driving()){p4GuideClose(nullptr);p4ShowToast("Troubleshooting closed while moving; your step is kept");}
}

// ---------------------------------------------------------------------------
// Faults page.
static void p4FreezeFrameRow(const char *title,const egs_snapshot::Frame &f){
  using namespace egs_snapshot;
  p4Section(p4FaultBody,title,&p4_font_bold_16);
  char temp[24]="Not available",volts[24]="Not available",odo[24]="Not available";
  char out[24]="Not available",turbine[24]="Not available",line[116];
  if(f.defined&Temperature)snprintf(temp,sizeof(temp),"%.0f °F",f.temperatureC*1.8+32.0);
  if(f.defined&Voltage)snprintf(volts,sizeof(volts),"%.1f V",f.batteryDecivolts/10.0);
  if(f.defined&Distance)snprintf(odo,sizeof(odo),"%.0f mi",f.odometerKm*0.621371);
  if(f.defined&OutputSpeed)snprintf(out,sizeof(out),"%u rpm",unsigned(f.outputRpm));
  if(f.defined&TurbineSpeed)snprintf(turbine,sizeof(turbine),"%u rpm",unsigned(f.turbineRpm));
  const char *a=gearLabel(f.actualGear,false),*t=gearLabel(f.targetGear,true),*sel=selectorLabel(f.selector);
  snprintf(line,sizeof(line),"Transmission temp: %s    Battery: %s",temp,volts);
  p4Wrap(p4FaultBody,line,&lv_font_montserrat_20,552);
  snprintf(line,sizeof(line),"Gear: %s actual / %s target    Shifter: %s",a?a:"Unknown",t?t:"Unknown",sel?sel:"Unknown");
  p4Wrap(p4FaultBody,line,&lv_font_montserrat_20,552);
  snprintf(line,sizeof(line),"Output: %s    Turbine: %s",out,turbine);
  p4Wrap(p4FaultBody,line,&lv_font_montserrat_20,552);
  snprintf(line,sizeof(line),"Recorded mileage: %s",odo);
  p4Wrap(p4FaultBody,line,&lv_font_montserrat_20,552);
}
static void p4FreezeFrameShow(const egs_snapshot::Snapshot &f){
  using namespace egs_snapshot;
  if(f.state!=State::Available){
    if(f.state==State::ReadFailed)p4Wrap(p4FaultBody,"Freeze frame could not be read in this scan.",&lv_font_montserrat_14,552,&p4StyleMuted);
    return;
  }
  p4Section(p4FaultBody,"Freeze frame",&p4_font_bold_20);
  p4Wrap(p4FaultBody,"Readings saved when this fault occurred, not live data.",&lv_font_montserrat_14,552,&p4StyleMuted);
  p4FreezeFrameRow("First occurrence",f.first);
  if(f.history==History::FirstAndLast)p4FreezeFrameRow("Last occurrence",f.last);
  else if(f.history==History::Unknown)
    p4Wrap(p4FaultBody,"Last occurrence not available.",&lv_font_montserrat_14,552,&p4StyleMuted);
}
static void p4FaultsShowDetail();
static void p4FaultItemClicked(lv_event_t *e) {
  if(p4Swiping())return;
  p4FaultSel=int(intptr_t(lv_event_get_user_data(e)));
  const uint32_t n=lv_obj_get_child_cnt(p4FaultList);
  for(uint32_t i=0;i<n;i++)p4Check(lv_obj_get_child(p4FaultList,i),int(i)==p4FaultSel);
  p4FaultsShowDetail();
}
static void p4FaultsRefresh(bool force=false);
static void p4FaultTabClicked(lv_event_t *e) {
  if(p4Swiping())return;
  p4FaultTab=int(intptr_t(lv_event_get_user_data(e)));p4FaultSel=0;p4FaultsRefresh(true);
}
// Two taps: the first arms the button for 4 s, the second sends the clear.
static void p4FaultClearClicked(lv_event_t *) {
  if(p4Swiping()||p4FaultClearWaiting)return;
  const uint32_t now=millis();
  if(p4Driving()){p4ShowToast("Stop the van to clear codes");return;}
  const bool armed=p4FaultClearArmedTab==p4FaultTab&&p4FaultClearArmedUntil&&int32_t(p4FaultClearArmedUntil-now)>0;
  if(!armed){p4FaultClearArmedTab=p4FaultTab;p4FaultClearArmedUntil=now+4000;if(!p4FaultClearArmedUntil)p4FaultClearArmedUntil=1;p4FaultsRefresh();return;}
  p4FaultClearArmedUntil=0;p4FaultClearArmedTab=-1;
  if(!p4FaultQueueClear(P4_FAULT_MODULES[p4FaultTab])){p4ShowToast("A clear is already running");return;}
  p4FaultClearWaiting=true;p4FaultsRefresh();
}
static void p4FaultGuideClicked(lv_event_t *) {
  if(p4Swiping()||!p4FaultResolved.guideCount||p4FaultResolved.family<0)return;
  if(!p4GuideOpenPage())return;
  memcpy(p4GuideCode,p4FaultCode,sizeof(p4GuideCode));
  p4GuideFamily=p4FaultResolved.family;p4GuideLibrary=false;p4GuideMatched=p4FaultResolved.matched;p4GuideSubKnown=p4FaultResolved.subValid;
  p4GuideEntryCount=p4FaultResolved.guideCount;memcpy(p4GuideEntries,p4FaultResolved.guides,sizeof(uint16_t)*p4GuideEntryCount);
  snprintf(p4GuideIntro,sizeof(p4GuideIntro),"%s",p4GuideSubKnown?
    "Procedures for this fault.":
    "Select the procedure that matches this fault.");
  if(p4GuideEntryCount==1){
    const dtc_pack::Guide &g=p4GuidePack.guides(p4GuidePack.family(uint32_t(p4GuideFamily)))[p4GuideEntries[0]];
    p4GuideProc=g.procedure;p4GuideVariant=g.variant;p4GuideDepth=0;p4GuideShowReview();
  }else p4GuideShowEntries();
}
static void p4FaultLibraryClicked(lv_event_t *) {
  if(p4Swiping()||!p4GuideOpenPage())return;
  const char *family=fault_ref::familyFor(P4_FAULT_MODULES[p4FaultTab]);
  const int f=p4GuidePack.familyIndex(family);
  if(f>=0&&p4GuidePack.family(uint32_t(f)).libraryCount){
    p4GuideCode[0]=0;p4GuideFamily=f;p4GuideLibrary=true;p4GuideEntryCount=0;
    const dtc_pack::Family &fam=p4GuidePack.family(uint32_t(f));
    for(uint16_t k=0;k<fam.libraryCount&&p4GuideEntryCount<64;k++)p4GuideEntries[p4GuideEntryCount++]=k;
    p4GuideShowEntries();
  }else p4GuideShowFamilies();
}
static void p4FaultsBuild(lv_obj_t *page) {
  for(int i=0;i<2;i++){p4FaultTabs[i]=p4Button(page,P4_FAULT_TAB[i],i*178,0,170,52,p4FaultTabClicked,(void*)(intptr_t)i);p4Check(p4FaultTabs[i],i==p4FaultTab);}
  p4FaultSummary=p4Text(page,"",366,8,&lv_font_montserrat_14,&p4StyleMuted);
  lv_obj_set_width(p4FaultSummary,214);lv_label_set_long_mode(p4FaultSummary,LV_LABEL_LONG_WRAP);
  p4FaultClearButton=p4Button(page,"",588,0,176,52,p4FaultClearClicked,nullptr);
  p4Button(page,LV_SYMBOL_LIST "  Procedures",772,0,220,52,p4FaultLibraryClicked);
  p4FaultList=lv_obj_create(page);lv_obj_remove_style_all(p4FaultList);
  lv_obj_set_pos(p4FaultList,0,64);lv_obj_set_size(p4FaultList,372,384);
  lv_obj_set_flex_flow(p4FaultList,LV_FLEX_FLOW_COLUMN);lv_obj_set_style_pad_row(p4FaultList,8,0);
  lv_obj_set_scroll_dir(p4FaultList,LV_DIR_VER);
  lv_obj_t *panel=p4Card(page,384,64,608,384);
  p4FaultTitle=p4Text(panel,"",20,12,&lv_font_montserrat_28);
  p4FaultStatus=p4Text(panel,"",20,52,&lv_font_montserrat_14,&p4StyleMuted);
  lv_label_set_long_mode(p4FaultStatus,LV_LABEL_LONG_DOT);lv_obj_set_width(p4FaultStatus,568);
  p4FaultBody=p4Column(panel,20,80,568,226,8);
  p4FaultGuide=p4Button(panel,LV_SYMBOL_RIGHT "  Troubleshoot",20,314,250,56,p4FaultGuideClicked);
  p4FaultGuideNote=p4Wrap(panel,"",&lv_font_montserrat_14,302,&p4StyleMuted);lv_obj_set_pos(p4FaultGuideNote,286,318);
}
// Description in bold, then the reported failure as bullets and notes.
static void p4FaultsBody(bool packReady,const char *desc,const char *detail) {
  lv_obj_clean(p4FaultBody);lv_obj_scroll_to_y(p4FaultBody,0,LV_ANIM_OFF);
  p4Wrap(p4FaultBody,desc,&p4_font_bold_20,552);
  if(p4FaultResolved.subValid){
    p4Section(p4FaultBody,"This failure",&p4_font_bold_16);
    // fault_reference.h lines: "• meaning", "Note: text", or a plain sentence.
    static char blocks[1300];fault_ref::Text b(blocks,sizeof(blocks));
    for(const char *s=detail;*s;){
      const char *end=strchr(s,'\n');const size_t n=end?size_t(end-s):strlen(s);
      char one[400];const size_t k=n<sizeof(one)-1?n:sizeof(one)-1;memcpy(one,s,k);one[k]=0;
      if(!strncmp(one,"\xE2\x80\xA2 ",4)){b.add("B");b.add(one+4);}
      else if(!strncmp(one,"Note: ",6)){b.add("N");b.add(one+6);}
      else if(k){b.add("P");b.add(one);}
      if(k)b.add("\n");
      s=end?end+1:s+n;
    }
    p4Blocks(p4FaultBody,nullptr,blocks,552);
  }else if(packReady)p4Wrap(p4FaultBody,"The ECU did not report which failure this is, so every condition for the code is possible.",&lv_font_montserrat_20,552,&p4StyleMuted);
  if(p4FaultResolved.conflict){
    static const char conflict[]="The reference notes disagree with the definition; no procedure is matched.";
    p4Rich(p4Callout(p4FaultBody,552,p4Pal().warn,LV_SYMBOL_WARNING "  CHECK THE REFERENCE"),nullptr,conflict,strlen(conflict),552-P4_CALLOUT_INSET,&lv_font_montserrat_20,&p4_font_bold_20,p4Pal().text);
  }
}
static void p4FaultsShowDetail() {
  const uint8_t module=P4_FAULT_MODULES[p4FaultTab];
  const P4FaultModule &m=p4FaultView.module[p4FaultTab];
  const dtc_pack::Pack pack=dtcPackRead();
  p4FaultShownSel=p4FaultSel;
  static char desc[400],detail[1200],line[96];
  p4FaultResolved=fault_ref::Resolved{};p4FaultCode[0]=0;
  if(!m.count){
    p4SetText(p4FaultTitle,m.baseline?"No fault codes":"Not scanned yet");
    p4SetText(p4FaultStatus,"");
    lv_obj_clean(p4FaultBody);
    p4Wrap(p4FaultBody,m.baseline?(module==0?"The engine reported no stored codes in its last scan. Scans repeat automatically.":
      "The transmission reported no stored codes in its last scan. It is checked every few minutes on the second K-line."):
      (module==0?"Codes appear after the first engine scan, a few seconds after the scanner connects.":
       "Codes appear after the first transmission scan, shortly after the engine starts."),&lv_font_montserrat_20,552,&p4StyleMuted);
    p4Show(p4FaultGuide,false);p4SetText(p4FaultGuideNote,pack.ready()?"Procedures lists every procedure for this module.":"");
    return;
  }
  if(p4FaultSel>=m.count)p4FaultSel=m.count-1;
  const P4FaultCode &c=m.codes[p4FaultSel];
  fault_ref::codeText(c.raw,p4FaultCode);
  char title[48];snprintf(title,sizeof(title),"%s  \xE2\x80\xA2  %s",p4FaultCode,P4_FAULT_TAB[p4FaultTab]);
  p4SetText(p4FaultTitle,title);
  char status[64],sub[64];
  fault_ref::statusLabel(module,c.status,status,sizeof(status));fault_ref::subFaultLabel(module,c.detail,sub,sizeof(sub));
  snprintf(line,sizeof(line),"%s  \xE2\x80\xA2  %s%s",status,sub,c.unread?"  \xE2\x80\xA2  NEW":"");
  p4SetText(p4FaultStatus,line);
  if(c.unread)p4FaultQueueSeen(module,c.raw);
  p4FaultResolved=fault_ref::resolve(pack,module,p4FaultCode,c.detail,desc,sizeof(desc),detail,sizeof(detail));
  p4FaultsBody(pack.ready(),desc,detail);
  if(module==2)p4FreezeFrameShow(p4FaultView.transmissionFrames[p4FaultSel]);
  const fault_ref::Resolved &r=p4FaultResolved;
  p4Show(p4FaultGuide,true);p4Enable(p4FaultGuide,r.guideCount>0);
  char note[160];
  if(!pack.ready())snprintf(note,sizeof(note),"Fault reference not installed. Load it with scripts/build_dtc_pack.py --upload.");
  else if(r.guideCount)snprintf(note,sizeof(note),r.matched?"%u procedure%s match this failure.":"%u procedure%s for this code. Failure type not reported.",unsigned(r.guideCount),r.guideCount==1?"":"s");
  else snprintf(note,sizeof(note),"No procedure is indexed to this code. Procedures lists every one for this module.");
  p4SetText(p4FaultGuideNote,note);
}
static void p4FaultsSummary(const P4FaultsSnapshot &s) {
  char text[80];
  for(int i=0;i<2;i++){
    const P4FaultModule &m=s.module[i];
    if(m.count)snprintf(text,sizeof(text),"%s (%u)",P4_FAULT_TAB[i],unsigned(m.count));else snprintf(text,sizeof(text),"%s",P4_FAULT_TAB[i]);
    p4SetText(lv_obj_get_child(p4FaultTabs[i],0),text);
    p4Check(p4FaultTabs[i],i==p4FaultTab);
  }
  const P4FaultModule &m=s.module[p4FaultTab];
  if(!m.baseline)snprintf(text,sizeof(text),"Waiting for the first scan");
  else{
    const uint32_t s2=m.scannedAgoMs/1000;
    char age[24];if(s2<60)snprintf(age,sizeof(age),"just now");else if(s2<7200)snprintf(age,sizeof(age),"%lu min ago",(unsigned long)(s2/60));else snprintf(age,sizeof(age),"%lu h ago",(unsigned long)(s2/3600));
    snprintf(text,sizeof(text),"%u code%s  \xE2\x80\xA2  scanned %s",unsigned(m.count),m.count==1?"":"s",age);
  }
  p4SetText(p4FaultSummary,text);
  // Clear button: armed, waiting for the scanner, or ready.
  const uint32_t now=millis();
  const P4FaultClear result=p4FaultClearRead();
  if(p4FaultClearWaiting&&result.done!=p4FaultClearSeen){
    p4FaultClearWaiting=false;
    p4ShowToast(result.message[0]?result.message:(result.status==200?"Codes cleared":"Codes not cleared"));
  }
  if(!p4FaultClearWaiting)p4FaultClearSeen=result.done;
  if(p4FaultClearArmedUntil&&int32_t(p4FaultClearArmedUntil-now)<=0){p4FaultClearArmedUntil=0;p4FaultClearArmedTab=-1;}
  const bool armed=p4FaultClearArmedTab==p4FaultTab&&p4FaultClearArmedUntil;
  char label[48];
  if(p4FaultClearWaiting)snprintf(label,sizeof(label),"Clearing...");
  else if(armed)snprintf(label,sizeof(label),"Tap to confirm");
  else snprintf(label,sizeof(label),LV_SYMBOL_TRASH "  Clear codes");
  p4SetText(lv_obj_get_child(p4FaultClearButton,0),label);
  p4Enable(p4FaultClearButton,!p4FaultClearWaiting&&(m.count>0||armed));
  lv_obj_set_style_bg_color(p4FaultClearButton,lv_color_hex(armed?p4Pal().bad:p4Pal().raised),0);
}
static void p4FaultsRefresh(bool force) {
  if(!p4FaultList)return;
  const P4FaultsSnapshot s=p4ReadFaults();
  const dtc_pack::Pack pack=dtcPackRead();
  p4FaultsSummary(s);
  if(!force&&s.revision==p4FaultShownRev&&pack.ready()==p4FaultShownPack&&p4FaultTab==p4FaultShownTab)return;
  p4FaultView=s;p4FaultShownRev=s.revision;p4FaultShownPack=pack.ready();p4FaultShownTab=p4FaultTab;
  const uint8_t module=P4_FAULT_MODULES[p4FaultTab];
  const P4FaultModule &m=s.module[p4FaultTab];
  if(p4FaultSel>=m.count)p4FaultSel=m.count?m.count-1:0;
  lv_obj_clean(p4FaultList);
  static char desc[400],detail[8];
  for(uint8_t i=0;i<m.count;i++){
    const P4FaultCode &c=m.codes[i];
    lv_obj_t *b=p4Card(p4FaultList,0,0,360,76,&p4StyleRaised);
    lv_obj_add_style(b,&p4StyleSelected,LV_STATE_CHECKED);
    lv_obj_add_flag(b,LV_OBJ_FLAG_CLICKABLE);p4PressFeedback(b);
    lv_obj_add_event_cb(b,p4FaultItemClicked,LV_EVENT_CLICKED,(void*)(intptr_t)i);
    char code[8];fault_ref::codeText(c.raw,code);
    p4Text(b,code,16,8,&lv_font_montserrat_24);
    const char *tag=c.unread?"NEW":module==0?(((c.status>>5)&3)==3?"ACTIVE":"STORED"):"";
    if(*tag){lv_obj_t *t=p4Text(b,tag,0,0,&lv_font_montserrat_14);lv_obj_align(t,LV_ALIGN_TOP_RIGHT,-14,12);p4Tint(t,c.unread||((c.status>>5)&3)==3?p4Pal().warn:p4Pal().muted);}
    fault_ref::resolve(pack,module,code,c.detail,desc,sizeof(desc),detail,sizeof(detail));
    lv_obj_t *d=p4Text(b,desc,16,44,&lv_font_montserrat_14,&p4StyleMuted);
    lv_label_set_long_mode(d,LV_LABEL_LONG_DOT);lv_obj_set_width(d,328);
    p4Check(b,i==p4FaultSel);
  }
  p4FaultsShowDetail();
}
