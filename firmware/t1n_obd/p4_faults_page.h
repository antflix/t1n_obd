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

struct P4FaultCode { uint16_t raw; uint8_t status; bool unread; DtcSubFault detail; };
struct P4FaultModule { bool baseline; uint8_t count; uint32_t scannedAgoMs; P4FaultCode codes[32]; };
struct P4FaultsSnapshot { P4FaultModule module[2]; uint32_t revision; };
static P4FaultsSnapshot p4FaultsShared{};
static P4FaultsSnapshot p4ReadFaults() {
  portENTER_CRITICAL(&p4SnapshotLock);const P4FaultsSnapshot s=p4FaultsShared;portEXIT_CRITICAL(&p4SnapshotLock);
  return s;
}
dtc_pack::Pack dtcPackRead();  // 40_dtc_pack.ino

static constexpr uint8_t P4_FAULT_MODULES[2]={0,2};
static const char *const P4_FAULT_TAB[2]={"Engine","Transmission"};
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
    uint32_t variant;uint16_t proc;bool review;
    if(p4GuideLibrary){const dtc_pack::Library &l=p4GuidePack.library(f)[p4GuideEntries[i]];variant=l.variant;proc=l.procedure;review=l.flags&dtc_pack::GuideReview;}
    else{const dtc_pack::Guide &g=p4GuidePack.guides(f)[p4GuideEntries[i]];variant=g.variant;proc=g.procedure;review=g.flags&dtc_pack::GuideReview;}
    const dtc_pack::Procedure &p=p4GuidePack.procedure(proc);
    snprintf(sub,sizeof(sub),"%s  \xE2\x80\xA2  %u steps%s",p4GuidePack.str(p.sourceId),unsigned(p.stepCount),review?"  \xE2\x80\xA2  Needs review":"");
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
static void p4GuideShowReview() {
  p4GuideReset();
  const dtc_pack::Procedure &p=p4GuidePack.procedure(uint16_t(p4GuideProc));
  p4GuideHeader("Review this reference");
  lv_obj_t *col=p4Column(p4GuideArea,0,0,976,420);
  lv_obj_t *name=p4Wrap(col,p4GuidePack.str(p4GuideVariant),&lv_font_montserrat_24,956,&p4StyleText,true);(void)name;
  if(*p4GuidePack.str(p.conditions))p4Wrap(col,p4GuidePack.str(p.conditions),&lv_font_montserrat_20,956,&p4StyleText,true);
  if(*p4GuidePack.str(p.causes)){
    p4Wrap(col,"Possible causes (from the manual)",&lv_font_montserrat_20,956,&p4StyleMuted);
    p4Wrap(col,p4GuidePack.str(p.causes),&lv_font_montserrat_20,956,&p4StyleText,true);
  }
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
  lv_obj_t *text=p4Column(p4GuideArea,0,0,604,420);
  char eyebrow[96];
  if(outcome)snprintf(eyebrow,sizeof(eyebrow),"ANSWER: %s",p4GuidePack.str(outcome->label));
  else snprintf(eyebrow,sizeof(eyebrow),"STEP %02u  \xE2\x80\xA2  %u-STEP PROCEDURE",unsigned(s->number),unsigned(p.stepCount));
  lv_obj_t *eb=p4Wrap(text,eyebrow,&lv_font_montserrat_14,584,&p4StyleMuted);(void)eb;
  const char *body=outcome?p4GuidePack.str(outcome->text):p4GuidePack.str(s->text);
  p4Wrap(text,*body?body:"No further instruction in the source.",&lv_font_montserrat_20,584,&p4StyleText,*body!=0);
  if(!outcome&&s->status==1){
    static char review[360];
    snprintf(review,sizeof(review),"This source step needs review. %s No missing answer has been invented.",p4GuidePack.str(s->review));
    lv_obj_t *w=p4Wrap(text,review,&lv_font_montserrat_14,584);p4Tint(w,p4Pal().warn);
  }
  bool unresolved=false;
  for(uint8_t c=0;c<s->choiceCount;c++)unresolved|=p4GuidePack.choices(*s)[c].unresolved!=0;
  if(!outcome&&unresolved){lv_obj_t *w=p4Wrap(text,"A branch could not be resolved. Check the full procedure; no destination has been guessed.",&lv_font_montserrat_14,584);p4Tint(w,p4Pal().warn);}
  p4GuideProvenance(text,p,s->pages,584);
  lv_obj_t *answers=p4Column(p4GuideArea,620,0,356,420,12);
  if(outcome||!s->choiceCount){
    lv_obj_t *b=p4Button(answers,"Finish",0,0,340,64,p4GuideFinish);p4Check(b,true);
  }else for(uint8_t c=0;c<s->choiceCount;c++){
    const dtc_pack::Choice &ch=p4GuidePack.choices(*s)[c];
    char label[96];
    if(ch.unresolved)snprintf(label,sizeof(label),"%s  \xE2\x80\xA2  Review required",p4GuidePack.str(ch.label));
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
static void p4GuideShowFull(lv_event_t *) {
  if(p4Swiping()||p4GuideProc<0)return;
  p4GuideReset();
  const dtc_pack::Procedure &p=p4GuidePack.procedure(uint16_t(p4GuideProc));
  p4GuideHeader("Full procedure");
  lv_obj_t *col=p4Column(p4GuideArea,0,0,976,420);
  p4Wrap(col,p4GuidePack.str(p4GuideVariant),&lv_font_montserrat_24,956,&p4StyleText,true);
  p4GuideProvenance(col,p,0,956);
  if(*p4GuidePack.str(p.causes)){
    p4Wrap(col,"Possible causes (from the manual)",&lv_font_montserrat_20,956,&p4StyleMuted);
    p4Wrap(col,p4GuidePack.str(p.causes),&lv_font_montserrat_20,956,&p4StyleText,true);
  }
  const dtc_pack::Step *steps=p4GuidePack.steps(p);
  char head[24];
  for(uint16_t i=0;i<p.stepCount;i++){
    snprintf(head,sizeof(head),"Step %u",unsigned(steps[i].number));
    p4Wrap(col,head,&lv_font_montserrat_20,956,&p4StyleMuted);
    const char *t=p4GuidePack.str(steps[i].sourceText);
    p4Wrap(col,*t?t:p4GuidePack.str(steps[i].text),&lv_font_montserrat_20,956,&p4StyleText,true);
  }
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
  lv_obj_t *notice=p4Text(p4GuidePage,"Imported manual reference  \xE2\x80\xA2  Not verified for this vehicle  \xE2\x80\xA2  Steps do not operate the scanner",24,78,&lv_font_montserrat_14);
  p4Tint(notice,p4Pal().warn);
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
static void p4FaultGuideClicked(lv_event_t *) {
  if(p4Swiping()||!p4FaultResolved.guideCount||p4FaultResolved.family<0)return;
  if(!p4GuideOpenPage())return;
  memcpy(p4GuideCode,p4FaultCode,sizeof(p4GuideCode));
  p4GuideFamily=p4FaultResolved.family;p4GuideLibrary=false;p4GuideMatched=p4FaultResolved.matched;p4GuideSubKnown=p4FaultResolved.subValid;
  p4GuideEntryCount=p4FaultResolved.guideCount;memcpy(p4GuideEntries,p4FaultResolved.guides,sizeof(uint16_t)*p4GuideEntryCount);
  snprintf(p4GuideIntro,sizeof(p4GuideIntro),"%s",p4GuideSubKnown?
    "Only procedures with a reviewed match to the failure type the ECU reported are shown.":
    "The ECU did not report a failure type. Choose only a condition you have confirmed against your service information.");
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
  for(int i=0;i<2;i++){p4FaultTabs[i]=p4Button(page,P4_FAULT_TAB[i],i*212,0,204,52,p4FaultTabClicked,(void*)(intptr_t)i);p4Check(p4FaultTabs[i],i==p4FaultTab);}
  p4FaultSummary=p4Text(page,"",436,15,&lv_font_montserrat_20,&p4StyleMuted);
  p4Button(page,LV_SYMBOL_LIST "  Procedures",772,0,220,52,p4FaultLibraryClicked);
  p4FaultList=lv_obj_create(page);lv_obj_remove_style_all(p4FaultList);
  lv_obj_set_pos(p4FaultList,0,64);lv_obj_set_size(p4FaultList,372,384);
  lv_obj_set_flex_flow(p4FaultList,LV_FLEX_FLOW_COLUMN);lv_obj_set_style_pad_row(p4FaultList,8,0);
  lv_obj_set_scroll_dir(p4FaultList,LV_DIR_VER);
  lv_obj_t *panel=p4Card(page,384,64,608,384);
  p4FaultTitle=p4Text(panel,"",20,12,&lv_font_montserrat_28);
  p4FaultStatus=p4Text(panel,"",20,52,&lv_font_montserrat_14,&p4StyleMuted);
  lv_label_set_long_mode(p4FaultStatus,LV_LABEL_LONG_DOT);lv_obj_set_width(p4FaultStatus,568);
  lv_obj_t *box=lv_obj_create(panel);lv_obj_remove_style_all(box);
  lv_obj_set_pos(box,20,80);lv_obj_set_size(box,568,226);lv_obj_set_scroll_dir(box,LV_DIR_VER);
  p4FaultBody=p4Wrap(box,"",&lv_font_montserrat_20,556);
  p4FaultGuide=p4Button(panel,LV_SYMBOL_RIGHT "  Troubleshoot",20,314,250,56,p4FaultGuideClicked);
  p4FaultGuideNote=p4Wrap(panel,"",&lv_font_montserrat_14,302,&p4StyleMuted);lv_obj_set_pos(p4FaultGuideNote,286,318);
}
static void p4FaultsShowDetail() {
  const uint8_t module=P4_FAULT_MODULES[p4FaultTab];
  const P4FaultModule &m=p4FaultView.module[p4FaultTab];
  const dtc_pack::Pack pack=dtcPackRead();
  p4FaultShownSel=p4FaultSel;
  static char desc[400],detail[1200],body[1800],line[96];
  p4FaultResolved=fault_ref::Resolved{};p4FaultCode[0]=0;
  if(!m.count){
    p4SetText(p4FaultTitle,m.baseline?"No fault codes":"Not scanned yet");
    p4SetText(p4FaultStatus,"");
    p4SetText(p4FaultBody,m.baseline?(module==0?"The engine reported no stored codes in its last scan. Scans repeat automatically.":
      "The transmission reported no stored codes in its last scan. It is checked every few minutes on the second K-line."):
      (module==0?"Codes appear after the first engine scan, a few seconds after the scanner connects.":
       "Codes appear after the first transmission scan, shortly after the engine starts."));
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
  p4FaultResolved=fault_ref::resolve(pack,module,p4FaultCode,c.detail,desc,sizeof(desc),detail,sizeof(detail));
  fault_ref::Text b(body,sizeof(body));
  b.add(desc);
  if(p4FaultResolved.subValid){b.add("\n\nThis failure:\n");b.add(detail);}
  else if(pack.ready())b.add("\n\nThe ECU did not report which failure this is, so every condition for the code is possible.");
  if(p4FaultResolved.conflict)b.add("\nThe reference notes disagree with the definition; no procedure is matched.");
  p4SetText(p4FaultBody,body);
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
