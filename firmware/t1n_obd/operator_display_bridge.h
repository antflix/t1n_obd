#pragma once
#if defined(CONFIG_IDF_TARGET_ESP32P4)
// Fixed-size mailbox only. LVGL never touches Runner / K-line from its task.
struct OperatorDisplayView {
 int id,observation;uint32_t job,revision;bool pending,active,fresh,hasSample;
 optest::State state;uint8_t sample[4];
 char message[240],command[24],cleanup[24];
};
struct OperatorDisplayAction {int action,id,observation;uint32_t job;bool confirmed;};
static portMUX_TYPE operatorDisplayLock=portMUX_INITIALIZER_UNLOCKED;
static OperatorDisplayView operatorDisplayView{};
static OperatorDisplayAction operatorDisplayAction{};
static bool operatorDisplayQueued=false;
static bool operatorDisplayEnqueue(int action,int id,uint32_t job,bool confirmed,int observation=0){
 bool ok;portENTER_CRITICAL(&operatorDisplayLock);ok=!operatorDisplayQueued;
 if(ok){operatorDisplayAction={action,id,observation,job,confirmed};operatorDisplayQueued=true;}
 portEXIT_CRITICAL(&operatorDisplayLock);return ok;
}
static OperatorDisplayView operatorDisplayRead(){OperatorDisplayView view;portENTER_CRITICAL(&operatorDisplayLock);view=operatorDisplayView;portEXIT_CRITICAL(&operatorDisplayLock);return view;}
static void operatorDisplayTick(){
 static uint32_t revision=0,lastRunnerRevision=UINT32_MAX;static char declined[160]="";
 OperatorDisplayAction action{};bool queued;
 portENTER_CRITICAL(&operatorDisplayLock);queued=operatorDisplayQueued;if(queued){action=operatorDisplayAction;operatorDisplayQueued=false;}portEXIT_CRITICAL(&operatorDisplayLock);
 if(queued){const char *actions[]={"start","stop","next","recover","observe","cancel"};if(action.action>=0&&action.action<6){
  bool accepted=operatorAction(actions[action.action],action.id,action.job,action.confirmed,action.observation);
  snprintf(declined,sizeof(declined),"%s",accepted?"":"Action declined. Check current test, setup and fresh baseline. Complete Stop / physical recovery first if another test owns diagnostics.");revision++;
 }}
 const auto &r=operatorRun;if(r.revision!=lastRunnerRevision){lastRunnerRevision=r.revision;declined[0]=0;revision++;}
 OperatorDisplayView v{};v.id=r.id;v.job=r.job;v.revision=revision;v.state=r.state;v.pending=r.owns();v.active=r.active();v.observation=r.observation;v.fresh=r.fresh&&millis()-r.sampledAt<=3000;v.hasSample=r.hasSample;memcpy(v.sample,r.sample,4);
 snprintf(v.message,sizeof(v.message),"%s",declined[0]?declined:r.message);snprintf(v.command,sizeof(v.command),"%s",r.commandSent?optest::name(r.command):"not sent");snprintf(v.cleanup,sizeof(v.cleanup),"%s",r.stopAttempted?optest::name(r.cleanup):"not attempted");
 portENTER_CRITICAL(&operatorDisplayLock);operatorDisplayView=v;portEXIT_CRITICAL(&operatorDisplayLock);
}
#endif
