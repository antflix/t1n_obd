#if defined(CONFIG_IDF_TARGET_ESP32P4)
#include "audible_bridge.h"
#include "p4_display_test.h"
#include "audible_pin_contract.h"
#if T1N_REWIRED_AUDIO
#include "audible_es8311.h"
#include "audible_playback.h"
#endif
#include <freertos/queue.h>
// Diagnostic task owns rule state and scheduler. UI exchanges bounded copies only.
static audible::Settings audibleSettings;
static audible::CustomStates audibleCustom;
static audible::Scheduler audibleScheduler;
bool tpmsSoundEpisode(uint32_t &generation);  // 39_tpms.ino
static audible::Episode audibleEpisodes[audible::EpisodeCount]{};
#if T1N_REWIRED_AUDIO
static audible::Es8311Adapter audibleOutput;
static audible::BoundedPlayback audiblePlayback;
static audible::PlaybackFrame audibleFrame;
#endif
static audible::HardwareCheck audibleHardware{audible::HardwareStatus::DriverOff,-1,nullptr};
static portMUX_TYPE audibleLock=portMUX_INITIALIZER_UNLOCKED;
static audible::View audibleShared;
static audible::Request audibleRequest;
static bool audibleRequestPending=false;
static uint32_t audibleRevision=1,audibleResponse=0;
struct AudibleSave {uint8_t bytes[audible::SettingsBytes];uint32_t revision;};
static QueueHandle_t audibleSaveQueue=nullptr;
static uint32_t audibleSavedRevision=0,audibleFailedRevision=0;
static char audibleMessage[128]="Sound settings loaded.";
static audible::HardwareStatus audibleGetStatus(){
 portENTER_CRITICAL(&audibleLock);const auto status=audibleHardware.status;portEXIT_CRITICAL(&audibleLock);return status;
}
#if T1N_REWIRED_AUDIO
static void audibleWorker(void*){
 audibleOutput.begin();
 for(;;){
  portENTER_CRITICAL(&audibleLock);
  audibleHardware.status=audibleOutput.ready()?audible::HardwareStatus::Ready:audible::HardwareStatus::Failed;
  const auto frame=audibleFrame;
  portEXIT_CRITICAL(&audibleLock);
  audiblePlayback.step(frame,millis(),audibleOutput);
  vTaskDelay(pdMS_TO_TICKS(4)?pdMS_TO_TICKS(4):1);
 }
}
#endif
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
 audible::View view{};view.settings=audibleSettings;view.revision=audibleRevision;view.hardware=audibleGetStatus();view.response=audibleResponse;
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
 audible::upgradeUnusedRules(audibleSettings);  // stored on the next save
 audibleSavedRevision=audibleRevision;
 // Coexistence uses the scanner's actual pin constants, including all K channels.
 audible::PinUse uses[40];size_t n=0;
 for(int pin:LCD_DATA)uses[n++]={pin,"LT7381 LCD data"};
 for(int pin:{LCD_RD,LCD_WR,LCD_CS,LCD_RS,LCD_RESET})uses[n++]={pin,"LT7381 LCD control"};
#if !T1N_REWIRED_AUDIO
 uses[n++]={TOUCH_INT,"GSL1680 touch interrupt"};
#endif
 for(int pin:{TOUCH_SDA,TOUCH_SCL,TOUCH_RESET})uses[n++]={pin,"GSL1680 polled touch"};
 for(int pin:K_RX)uses[n++]={pin,"K-line RX"};
 for(int pin:K_TX)uses[n++]={pin,"K-line TX"};
#if T1N_BOARD_R12
 uses[n++]={T1N_IGNITION_SENSE_PIN,"Ignition sense"};
 uses[n++]={T1N_CAN_TX_PIN,"CAN TX"};uses[n++]={T1N_CAN_RX_PIN,"CAN RX"};
#endif
 // Onboard SDMMC constants verified against the installed Arduino P4 variant.
 for(int pin:{43,44,39,40,41,42,45})uses[n++]={pin,"Onboard SDMMC"};
 audibleHardware=audible::checkHardware(uses,n,T1N_REWIRED_AUDIO);
#if T1N_REWIRED_AUDIO
 if(audibleHardware.status==audible::HardwareStatus::DriverOff){
  pinMode(audible::Pa,OUTPUT);digitalWrite(audible::Pa,LOW);
  if(xTaskCreate(audibleWorker,"alert-audio",4096,nullptr,1,nullptr)!=pdPASS)
   audibleHardware.status=audible::HardwareStatus::Failed;
 }
#endif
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
 {uint32_t generation;const bool low=tpmsSoundEpisode(generation);audibleEpisodes[audible::TireEpisode]={"tire",generation,low,false,true};}
 const bool available=audibleGetStatus()==audible::HardwareStatus::Ready;
 audibleScheduler.tick(audibleEpisodes,audibleSettings,now,available);
 audible::Request request;bool pending;
 portENTER_CRITICAL(&audibleLock);pending=audibleRequestPending;if(pending){request=audibleRequest;audibleRequestPending=false;}portEXIT_CRITICAL(&audibleLock);
 if(pending){
  ++audibleResponse;
  if(request.command==audible::Command::Acknowledge){
   bool ok=request.rule<audible::CustomCount&&audibleCustom.states[request.rule].acknowledge(request.generation);
   snprintf(audibleMessage,sizeof(audibleMessage),"%s",ok?"Acknowledged. Alert stays visible until the reading recovers.":"Alert changed; refresh before acknowledging.");
  }else if(request.command==audible::Command::Preview){
   bool ok=audibleScheduler.preview(audibleEpisodes,audibleSettings,now,available,request.tone);
   const char *why=!available?"the speaker is not ready":!audibleSettings.volume?"the volume is 0":"an alert is sounding";
   if(ok)snprintf(audibleMessage,sizeof(audibleMessage),"Test sound requested.");
   else snprintf(audibleMessage,sizeof(audibleMessage),"Test Sound unavailable: %s.",why);
  }else{
   auto next=request.settings;
   uint8_t bytes[audible::SettingsBytes];
   if(request.revision!=audibleRevision)snprintf(audibleMessage,sizeof(audibleMessage),"Settings changed; reopen the controls.");
   else if(!audible::encode(next,bytes,sizeof(bytes))||!audible::decode(bytes,sizeof(bytes),next))snprintf(audibleMessage,sizeof(audibleMessage),"Invalid setting. Check the displayed range, hysteresis and debounce.");
   else if(!available&&next.enabled&&!audibleSettings.enabled)snprintf(audibleMessage,sizeof(audibleMessage),"Speaker is not ready. Check the audio hardware status.");
   else if(!audibleSaveQueue)snprintf(audibleMessage,sizeof(audibleMessage),"Settings storage worker unavailable; settings were not changed.");
   else{
    audibleCustom.changed(audibleSettings,next);audibleSettings=next;audibleScheduler.stop();++audibleRevision;
    AudibleSave save{};memcpy(save.bytes,bytes,sizeof(bytes));save.revision=audibleRevision;
    xQueueOverwrite(audibleSaveQueue,&save);
    snprintf(audibleMessage,sizeof(audibleMessage),"Settings saved.");
   }
  }
 }
 // Immediately cancel on acknowledgement; no PCM is written by this task.
 audibleScheduler.tick(audibleEpisodes,audibleSettings,now,available);
#if T1N_REWIRED_AUDIO
 portENTER_CRITICAL(&audibleLock);
 audibleFrame={audibleScheduler.voice,audibleScheduler.started};
 portEXIT_CRITICAL(&audibleLock);
#endif
 audiblePublish();
}
#endif
