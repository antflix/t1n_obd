#pragma once
// LVGL-only test presentation. The common runner still owns timing and release.
static lv_obj_t *p4TestPicker,*p4TestContent,*p4TestText,*p4TestRun,*p4TestNext,*p4TestRetry,
 *p4TestRecover,*p4TestEndRead,*p4TestStatus;
static int p4TestSelected=0;
static uint32_t p4TestRevision=UINT32_MAX,p4TestOwner=0;
static bool p4TestWaiting=false,p4TestReadFresh=false;
static int p4TestIds[sizeof(OP_GUIDES)/sizeof(OP_GUIDES[0])]{};
static unsigned p4TestCount=0;

static void p4TestRefresh();
static void p4TestVisibility(lv_obj_t *o,bool show){
 if(show)lv_obj_clear_flag(o,LV_OBJ_FLAG_HIDDEN);
 else lv_obj_add_flag(o,LV_OBJ_FLAG_HIDDEN);
}
static void p4TestSetEnabled(lv_obj_t *o,bool enabled){
 if(enabled)lv_obj_clear_state(o,LV_STATE_DISABLED);
 else lv_obj_add_state(o,LV_STATE_DISABLED);
}
static bool p4TestReadGuide(const OperatorGuide *g){
 return g&&g->enabled&&g->id==29&&!strcmp(g->kind,"Read only");
}
static bool p4TestRunnable(const OperatorGuide *g){
 return g&&g->enabled&&(!strcmp(g->kind,"Output test")||p4TestReadGuide(g));
}
static void p4TestAction(lv_event_t *event){
 const int action=(int)(intptr_t)lv_event_get_user_data(event);
 const auto v=operatorDisplayRead();
 const auto *g=operatorGuide(p4TestSelected);
 if(p4TestWaiting)return;
 if(action==0){if(v.pending||!p4TestRunnable(g))return;}
 else if(action==2){if(!v.pending||v.state!=optest::State::Ready||v.id!=p4TestSelected)return;}
 else if(action==5){if(!p4TestReadGuide(g)||!v.pending||v.id!=g->id)return;}
 else if(!v.pending||v.state!=optest::State::StopUnconfirmed)return;
 // Tapping Start after reading the setup is the operator's confirmation.
 // Recovery has an explicit, separately labelled physical confirmation.
 if(operatorDisplayEnqueue(action,action==0?p4TestSelected:v.id,v.job,action==0||action==3)){
  if(action==0)p4TestOwner=v.job+1;
  p4TestWaiting=true;
  for(auto *b:{p4TestRun,p4TestNext,p4TestRetry,p4TestRecover,p4TestEndRead})p4TestSetEnabled(b,false);
  p4TestSetEnabled(p4TestPicker,false);
 }else p4SetText(p4TestStatus,"Diagnostics busy. Try again.");
}
static lv_obj_t *p4TestButton(lv_obj_t *parent,const char *text,int x,int width,int action,uint32_t color){
 auto *b=lv_btn_create(parent);p4PressFeedback(b);lv_obj_set_pos(b,x,282);lv_obj_set_size(b,width,52);
 lv_obj_set_style_bg_color(b,lv_color_hex(color),0);
 lv_obj_set_style_bg_color(b,lv_color_hex(0x304353),LV_STATE_DISABLED);
 lv_obj_add_event_cb(b,p4TestAction,LV_EVENT_CLICKED,(void *)(intptr_t)action);
 auto *l=p4Label(b,text,0,0,&lv_font_montserrat_20,0xffffff);lv_obj_center(l);return b;
}
static void p4TestSelect(lv_event_t *){
 if(p4TestWaiting||operatorDisplayRead().pending)return;
 const unsigned option=lv_dropdown_get_selected(p4TestPicker);
 if(option>=p4TestCount)return;
 p4TestSelected=p4TestIds[option];
 p4TestRevision=UINT32_MAX;
 lv_obj_scroll_to_y(p4TestContent,0,LV_ANIM_OFF);
 p4TestRefresh();
}
static void p4TestRefresh(){
 if(!p4TestText)return;
 const auto v=operatorDisplayRead();
 const bool readFresh=v.id==29&&v.pending&&v.fresh;
 if(p4TestRevision==v.revision&&(readFresh==p4TestReadFresh||p4TestWaiting))return;
 if(p4TestRevision!=v.revision)p4TestWaiting=false;
 p4TestRevision=v.revision;p4TestReadFresh=readFresh;
 if(v.pending&&lv_dropdown_is_open(p4TestPicker))lv_dropdown_close(p4TestPicker);
 if(v.pending&&v.id!=p4TestSelected){
  for(unsigned i=0;i<p4TestCount;++i)if(p4TestIds[i]==v.id){
   p4TestSelected=v.id;lv_dropdown_set_selected(p4TestPicker,i);
   lv_obj_scroll_to_y(p4TestContent,0,LV_ANIM_OFF);break;
  }
 }
 const auto *g=operatorGuide(p4TestSelected);
 const bool recovery=v.pending&&v.state==optest::State::StopUnconfirmed;
 const bool ready=v.pending&&v.id==p4TestSelected&&v.state==optest::State::Ready;
 const bool measured=p4TestReadGuide(g);
 const bool reading=measured&&v.pending&&v.id==g->id;
 const bool runnable=p4TestRunnable(g);
 char summary[900];
 if(recovery)snprintf(summary,sizeof(summary),"OUTPUT RECOVERY\n\nReturn the output to normal before starting another test. Retry release, or confirm only after checking the output has returned to normal.");
 else if(ready)snprintf(summary,sizeof(summary),"%s\n\n%s",
   v.id==28?"Watch both rear lamps, then tap Turn Lamps On.":"Check the first LCD pattern, then tap Next Pattern.",v.id==28?g->watch:"Look for missing or stuck segments.");
 else if(measured&&v.id==29&&v.hasSample)snprintf(summary,sizeof(summary),
   "%s\nSupply: %.2f V     Selector: %u (raw)\nReverse lamp bit: %s     Lamp request: %s\nPlus input: %s     Minus input: %s\n%s",
   readFresh?"LIVE SHIFTER READINGS":"LAST SHIFTER REPLY (not live)",
   v.sample[1]*0.0692, (unsigned)v.sample[0],
   (v.sample[2]&2)?"set":"clear",(v.sample[2]&0x20)?"set":"clear",
   (v.sample[2]&4)?"set":"clear",(v.sample[2]&8)?"set":"clear",
   reading?"Leave the selector in Park. Read ends automatically.":"Park, selector in Park. Key RUN, engine off, then tap Start Read.");
 else if(measured)snprintf(summary,sizeof(summary),"%s",
   reading?"Waiting for a fresh shifter reply. Leave the selector in Park.":
   "READ SHIFTER VALUES\nPark, leave the selector in Park and set the parking brake. Key RUN, engine off.\nTap Start Read for up to 30 seconds of supply voltage, raw selector and switch readings.");
 else if(runnable)snprintf(summary,sizeof(summary),"WHAT TO EXPECT\n%s\n\nSETUP\n%s",g->id==12?"Watch for two LCD patterns. Look for missing or stuck segments.":g->watch,g->setup);
 else snprintf(summary,sizeof(summary),"No output tests are available.");
 p4SetText(p4TestText,summary);
 p4TestSetEnabled(p4TestPicker,p4TestCount&&!v.pending);
 p4TestVisibility(p4TestRun,!recovery&&!ready&&!reading);
 p4TestVisibility(p4TestEndRead,reading);p4TestSetEnabled(p4TestEndRead,reading);
 p4TestSetEnabled(p4TestRun,runnable&&!v.pending);
 p4SetText(lv_obj_get_child(p4TestRun,0),v.pending?"Test in progress…":measured?"Start Read":"Start Test");
 p4TestVisibility(p4TestNext,ready);p4TestSetEnabled(p4TestNext,ready);
 p4SetText(lv_obj_get_child(p4TestNext,0),v.id==28?"Turn Lamps On":"Next Pattern");
 p4TestVisibility(p4TestRetry,recovery);p4TestSetEnabled(p4TestRetry,recovery);
 p4TestVisibility(p4TestRecover,recovery);p4TestSetEnabled(p4TestRecover,recovery);
 p4SetText(p4TestStatus,v.id==p4TestSelected&&v.state==optest::State::NoResponse?"No reply from the controller.":
  v.id==p4TestSelected&&v.state==optest::State::Failed?"Could not run the test. Check setup and try again.":"");
}
static void p4TestBuild(lv_obj_t *parent){
 p4TestPicker=lv_dropdown_create(parent);p4PressFeedback(p4TestPicker);
 lv_obj_set_pos(p4TestPicker,12,8);lv_obj_set_size(p4TestPicker,952,52);
 lv_obj_set_style_bg_color(p4TestPicker,lv_color_hex(0x20384b),0);
 lv_obj_set_style_text_color(p4TestPicker,lv_color_hex(0xf1f6fb),0);
 lv_obj_set_style_text_font(p4TestPicker,&lv_font_montserrat_20,0);
 lv_obj_set_style_border_color(p4TestPicker,lv_color_hex(0x344c61),0);
 lv_obj_set_style_pad_ver(p4TestPicker,12,0);
 lv_dropdown_clear_options(p4TestPicker);
 p4TestCount=0;
 for(const auto &g:OP_GUIDES){
  if(!p4TestRunnable(&g))continue;
  char option[120];snprintf(option,sizeof(option),"%s  /  %s",p4TestReadGuide(&g)?"Read Shifter Values":g.title,g.module);
  lv_dropdown_add_option(p4TestPicker,option,LV_DROPDOWN_POS_LAST);
  p4TestIds[p4TestCount++]=g.id;
 }
 if(!p4TestCount)lv_dropdown_set_options_static(p4TestPicker,"No output tests");
 else p4TestSelected=p4TestIds[0];
 auto *list=lv_dropdown_get_list(p4TestPicker);
 lv_obj_set_style_max_height(list,310,0);
 lv_obj_set_style_bg_color(list,lv_color_hex(0x101f2d),0);
 lv_obj_set_style_text_color(list,lv_color_hex(0xf1f6fb),0);
 lv_obj_set_style_text_font(list,&lv_font_montserrat_20,0);
 lv_obj_set_style_border_color(list,lv_color_hex(0x344c61),0);
 lv_obj_set_style_bg_color(list,lv_color_hex(0x17617a),LV_PART_SELECTED|LV_STATE_CHECKED);
 lv_obj_set_style_text_line_space(list,19,0);
 lv_obj_add_event_cb(p4TestPicker,p4TestSelect,LV_EVENT_VALUE_CHANGED,nullptr);
 p4TestContent=p4Panel(parent,12,70,952,202,0x101f2d);
 lv_obj_set_style_pad_all(p4TestContent,14,0);
 lv_obj_set_scroll_dir(p4TestContent,LV_DIR_VER);
 p4TestText=p4Label(p4TestContent,"",0,0,&lv_font_montserrat_20,0xe4eef7);
 lv_obj_set_width(p4TestText,912);
 lv_obj_set_style_text_line_space(p4TestText,2,0);
 p4TestRun=p4TestButton(parent,"Start Test",12,268,0,0x17617a);
 p4TestEndRead=p4TestButton(parent,"End Read",12,268,5,0x375365);
 p4TestNext=p4TestButton(parent,"Next Pattern",12,268,2,0x17617a);
 p4TestRetry=p4TestButton(parent,"Retry Release",12,268,1,0x925328);
 p4TestRecover=p4TestButton(parent,"I Verified Normal Operation",296,370,3,0x375365);
 p4TestStatus=p4Label(parent,"",296,292,&lv_font_montserrat_14,0xd6ac71);lv_obj_set_width(p4TestStatus,650);
 p4TestRevision=UINT32_MAX;p4TestRefresh();
}
static void p4TestLeave(){
 if(p4TestPicker)lv_dropdown_close(p4TestPicker);
 const auto v=operatorDisplayRead();
 if(p4TestOwner&&v.job==p4TestOwner&&v.active)operatorDisplayEnqueue(5,v.id,v.job,false);
 p4TestOwner=0;
}
