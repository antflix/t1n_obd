#if defined(CONFIG_IDF_TARGET_ESP32P4)
#include "audible_bridge.h"
#include <freertos/queue.h>
// Diagnostic task owns rule state and scheduler. UI exchanges bounded copies only.
static audible::Settings audibleSettings;
static audible::CustomStates audibleCustom;
static audible::Scheduler audibleScheduler;
static audible::Episode audibleEpisodes[audible::EpisodeCount]{};
static audible::DisabledAdapter audibleOutput;
static audible::HardwareCheck audibleHardware{audible::HardwareStatus::DriverOff,-1,nullptr};
static portMUX_TYPE audibleLock=portMUX_INITIALIZER_UNLOCKED;
static audible::View audibleShared;
static audible::Request audibleRequest;
static bool audibleRequestPending=false;
static uint32_t audibleRevision=1;
struct AudibleSave {uint8_t bytes[audible::SettingsBytes];uint32_t revision;};
static QueueHandle_t audibleSaveQueue=nullptr;
static uint32_t audibleSavedRevision=0,audibleFailedRevision=0;
static char audibleMessage[128]="Settings ready. Speaker disabled: GPIO7 is ABS K-line TX and codec SDA.";
static audible::View audibleRead(){
 portENTER_CRITICAL(&audibleLock);const auto copy=audibleShared;portEXIT_CRITICAL(&audibleLock);return copy;
}
static bool audibleEnqueue(const audible::Request &request){
 portENTER_CRITICAL(&audibleLock);bool accepted=!audibleRequestPending;
 if(accepted){audibleRequest=request;audibleRequestPending=true;}
 portEXIT_CRITICAL(&audibleLock);return accepted;
}
// Flash writes never run in the K-line loop or LVGL task. No shared lock is held.
static void audibleSaveTask(void*){
 AudibleSave save{};
 for(;;){
  if(xQueueReceive(audibleSaveQueue,&save,portMAX_DELAY)!=pdTRUE)continue;
  Preferences pref;bool ok=pref.begin("audible",false);
  if(ok){ok=pref.putBytes("settings",save.bytes,sizeof(save.bytes))==sizeof(save.bytes);pref.end();}
  portENTER_CRITICAL(&audibleLock);
  if(ok)audibleSavedRevision=save.revision;else audibleFailedRevision=save.revision;
  portEXIT_CRITICAL(&audibleLock);
 }
}
static void audiblePublish(){
 audible::View view{};view.settings=audibleSettings;view.revision=audibleRevision;view.hardware=audibleHardware.status;
 for(uint8_t i=0;i<audible::CustomCount;i++)view.custom[i]=audibleCustom.states[i];
 snprintf(view.message,sizeof(view.message),"%s",audibleMessage);
 portENTER_CRITICAL(&audibleLock);
 view.savedRevision=audibleSavedRevision;view.saveFailed=audibleFailedRevision==audibleRevision;
 view.saving=audibleSavedRevision!=audibleRevision&&!view.saveFailed&&audibleSaveQueue;
 audibleShared=view;
 portEXIT_CRITICAL(&audibleLock);
}
static void audibleBegin(){
 // Read-only startup load; missing/corrupt/unsupported records retain quiet defaults.
 uint8_t bytes[audible::SettingsBytes];Preferences pref;
 if(pref.begin("audible",true)){
  if(pref.getBytesLength("settings")==sizeof(bytes)&&pref.getBytes("settings",bytes,sizeof(bytes))==sizeof(bytes))
   audible::decode(bytes,sizeof(bytes),audibleSettings);
  pref.end();
 }
 audibleSavedRevision=audibleRevision;
 // Coexistence uses the scanner's actual pin constants, including all K channels.
 audible::PinUse uses[32];size_t n=0;
 for(int pin:LCD_DATA)uses[n++]={pin,"LT7381 LCD data"};
 for(int pin:{LCD_RD,LCD_WR,LCD_CS,LCD_RS,LCD_RESET})uses[n++]={pin,"LT7381 LCD control"};
 for(int pin:{TOUCH_INT,TOUCH_SDA,TOUCH_SCL,TOUCH_RESET})uses[n++]={pin,"GSL1680 touch"};
 for(int pin:K_RX)uses[n++]={pin,"K-line RX"};
 for(int pin:K_TX)uses[n++]={pin,"K-line TX (ABS on GPIO7)"};
 // Onboard SDMMC constants verified against the installed Arduino P4 variant.
 for(int pin:{43,44,39,40,41,42,45})uses[n++]={pin,"Onboard SDMMC"};
 // 8+5+4+4+4+7 = 32. Revision evidence has not been supplied.
 audibleHardware=audible::checkHardware(uses,n,false);
 // A conflict cannot be bypassed by a persisted setting or runtime UI operation.
 audibleSaveQueue=xQueueCreate(1,sizeof(AudibleSave));
 if(audibleSaveQueue&&xTaskCreate(audibleSaveTask,"alert-settings",3072,nullptr,1,nullptr)!=pdPASS){
  vQueueDelete(audibleSaveQueue);audibleSaveQueue=nullptr;
 }
 audiblePublish();
}
static void audibleTick(){
 const uint32_t now=millis();
 const ValueState *values[]={&engCoolant,&engOilTemp,&engBattery,&engRail,&engBoost,&engLowFuel,&engIntake,&engRpm,&engSpeed};
 audible::Sample samples[(uint8_t)audible::Sensor::Count];
 for(uint8_t i=0;i<(uint8_t)audible::Sensor::Count;i++)samples[i]={values[i]->value,values[i]->updatedMs,values[i]->valid};
 audibleCustom.tick(audibleSettings,samples,now);
 for(uint8_t i=0;i<audible::CriticalCount;i++){
  const auto&s=criticalStates[i];
  audibleEpisodes[i]={criticalRules[i].id,s.generation,s.active,s.acknowledged,s.fresh&&(uint32_t)(now-s.sampleMs)<=audible::FreshMs};
 }
 for(uint8_t i=0;i<audible::CustomCount;i++){
  const auto&s=audibleCustom.states[i];audibleEpisodes[i+3]={audible::CustomIds[i],s.generation,s.active,s.acknowledged,s.fresh};
 }
 const bool available=audibleHardware.status==audible::HardwareStatus::Ready&&audibleOutput.ready();
 audibleScheduler.tick(audibleEpisodes,audibleSettings,now,available);
 audible::Request request;bool pending;
 portENTER_CRITICAL(&audibleLock);pending=audibleRequestPending;if(pending){request=audibleRequest;audibleRequestPending=false;}portEXIT_CRITICAL(&audibleLock);
 if(pending){
  if(request.command==audible::Command::Acknowledge){
   bool ok=request.rule<audible::CustomCount&&audibleCustom.states[request.rule].acknowledge(request.generation);
   snprintf(audibleMessage,sizeof(audibleMessage),"%s",ok?"Acknowledged. Alert stays visible until the reading recovers.":"Alert changed; refresh before acknowledging.");
  }else if(request.command==audible::Command::Preview){
   bool ok=audibleScheduler.preview(audibleEpisodes,audibleSettings,now,available);
   snprintf(audibleMessage,sizeof(audibleMessage),"%s",ok?"Quiet Test Sound requested.":"Test Sound unavailable: speaker disabled or an alert has priority.");
  }else{
   auto next=request.settings;
   uint8_t bytes[audible::SettingsBytes];
   if(request.revision!=audibleRevision)snprintf(audibleMessage,sizeof(audibleMessage),"Settings changed; reopen the controls.");
   else if(!audible::encode(next,bytes,sizeof(bytes))||!audible::decode(bytes,sizeof(bytes),next))snprintf(audibleMessage,sizeof(audibleMessage),"Invalid setting. Check the displayed range, hysteresis and debounce.");
   else if(!audibleCustom.canApply(audibleSettings,next))snprintf(audibleMessage,sizeof(audibleMessage),"An active custom rule cannot be edited or disabled until its reading recovers.");
   else if(!available&&next.enabled)snprintf(audibleMessage,sizeof(audibleMessage),"Sound cannot be enabled: GPIO7 conflicts with ABS K-line TX; board revision unverified.");
   else if(!audibleSaveQueue)snprintf(audibleMessage,sizeof(audibleMessage),"Settings storage worker unavailable; settings were not changed.");
   else{
    audibleCustom.changed(audibleSettings,next);audibleSettings=next;audibleScheduler.stop();++audibleRevision;
    AudibleSave save{};memcpy(save.bytes,bytes,sizeof(bytes));save.revision=audibleRevision;
    xQueueOverwrite(audibleSaveQueue,&save);
    snprintf(audibleMessage,sizeof(audibleMessage),"Settings applied. Saving in background; speaker remains disabled.");
   }
  }
 }
 // Immediately cancel on acknowledgement; no PCM is written by this task.
 audibleScheduler.tick(audibleEpisodes,audibleSettings,now,available);
 audiblePublish();
}
#endif
