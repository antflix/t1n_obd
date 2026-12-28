// R12: deep sleep 6 s after the ignition goes off; wake when it comes back on.
// The ignition sense input (GPIO3) is one of the P4's low-power pins, so it can
// wake the chip. Before sleeping the backlight and display output are switched
// off, the drive log is closed and the LCD reset, chip select and K-line/CAN
// transmit pins are held at their idle level for the length of the sleep.
#if defined(CONFIG_IDF_TARGET_ESP32P4)
#include "release_profile.h"
#endif
#if defined(CONFIG_IDF_TARGET_ESP32P4) && T1N_BOARD_R12
#include "esp_sleep.h"
#include "driver/gpio.h"
#include "driver/rtc_io.h"

static constexpr uint32_t IGN_OFF_SLEEP_MS=6000;
// Held through deep sleep: display controller kept out of reset and deselected
// (so it keeps the backlight off), transceivers kept recessive.
static constexpr int IGN_SLEEP_HELD[]={LCD_RESET,LCD_CS,K_TX[0],K_TX[2],K_TX[3],T1N_CAN_TX_PIN};
static_assert(K_TX[1]==255,"R12 sleep holds only the fitted K-line channels");
// Written only by the sampling task (ignitionSample), read by the loop. The
// loop can be held for seconds by K-line timeouts after key-off; the task
// timestamps the moment the input dropped regardless.
static volatile bool ignSeenOn=false,ignHigh=false;
static volatile uint32_t ignOffSinceMs=0;
static bool ignWokeFromSleep=false,ignLoggedOn=false,ignLoggedOff=false;
static uint32_t ignHoldLogMs=0;

static void ignitionSample(bool high,uint32_t now){
  ignHigh=high;
  if(high){ignSeenOn=true;ignOffSinceMs=0;return;}
  // On the bench or USB power the ignition is never seen: never armed.
  if(ignSeenOn&&!ignOffSinceMs)ignOffSinceMs=now?now:1;
}
static void ignitionSampleTask(void *){
  for(;;){ignitionSample(digitalRead(T1N_IGNITION_SENSE_PIN)==HIGH,millis());vTaskDelay(pdMS_TO_TICKS(20));}
}
// Key off (and not moving): the loop starts no new K-line work, so it reaches
// the sleep check promptly instead of retrying modules that are powered down.
bool ignitionKeyOff(){return ignSeenOn&&ignOffSinceMs&&!faultVehicleMoving();}

// Before any pin is used: a wake from sleep leaves the held pins latched.
void ignitionSleepBegin(){
  for(int pin:IGN_SLEEP_HELD)gpio_hold_dis((gpio_num_t)pin);
  if(rtc_gpio_is_valid_gpio((gpio_num_t)T1N_IGNITION_SENSE_PIN))rtc_gpio_deinit((gpio_num_t)T1N_IGNITION_SENSE_PIN);
  pinMode(T1N_IGNITION_SENSE_PIN,INPUT);
  // Waking means the ignition came on, even if it is already off again.
  ignWokeFromSleep=esp_sleep_get_wakeup_cause()==ESP_SLEEP_WAKEUP_EXT1;
  ignSeenOn=ignWokeFromSleep;
  ignitionSample(digitalRead(T1N_IGNITION_SENSE_PIN)==HIGH,millis());
  if(xTaskCreatePinnedToCore(ignitionSampleTask,"ignition",2048,nullptr,2,nullptr,0)!=pdPASS)
    Serial.println("Ignition sampling task failed to start; sleep is off");
}

static const char *ignitionSleepHold(){
  if(faultVehicleMoving())return "the van is moving";
  if(selfUpdateBusy())return "an update is installing";
  if(operatorOwns())return "a guided test is running";
#ifdef T1N_ABS_OFF_QUALIFICATION
  if(absQualificationOwnsUart())return "the ABS qualification is running";
#endif
  // An engine that still answers means the ignition is on, whatever GPIO3 says.
  if(engineContacted&&millis()-engineLastContactMs<IGN_OFF_SLEEP_MS)return "the engine still answers";
  return nullptr;
}

static void ignitionSleepNow(){
  activity("Ignition off for 6 s: going to sleep until it comes back on");
  // Close the drive now: the 10-minute end-of-drive wait cannot run asleep.
  driveLogSleep();
  historySleep();
  auxStop("the scanner is going to sleep");
  releaseKL();
  diagnosticSession=false;livePolling=false;cr2Connected=false;
  // The display task switches the backlight and panel off between frames.
  p4SleepRequested=true;
  const uint32_t start=millis();
  while(!p4SleepDone&&millis()-start<1000)delay(10);
  if(!p4SleepDone)activity("Display did not confirm backlight off; sleeping anyway");
  // Chip select belongs to the LCD bus, which leaves it high between frames:
  // hold it as it is. The other held pins are plain outputs: drive them high.
  for(int pin:IGN_SLEEP_HELD){
    if(pin!=LCD_CS)digitalWrite(pin,HIGH);
    gpio_hold_en((gpio_num_t)pin);
  }
  // P4 rev 3 keeps single-pin holds through deep sleep; no global switch.
  // Leave the ignition divider alone: no internal pull on the wake pin.
  rtc_gpio_pullup_dis((gpio_num_t)T1N_IGNITION_SENSE_PIN);
  rtc_gpio_pulldown_dis((gpio_num_t)T1N_IGNITION_SENSE_PIN);
  esp_sleep_enable_ext1_wakeup_io(1ULL<<T1N_IGNITION_SENSE_PIN,ESP_EXT1_WAKEUP_ANY_HIGH);
  Serial.println("Deep sleep: wake on ignition (GPIO3 high)");Serial.flush();
  delay(50);
  esp_deep_sleep_start();
}

void ignitionSleepTick(){
  const bool seen=ignSeenOn;const uint32_t off=ignOffSinceMs;
  if(seen&&!off&&!ignLoggedOn){activity(ignLoggedOff?"Ignition back on; staying awake":"Ignition on");ignLoggedOn=true;ignLoggedOff=false;}
  if(off&&!ignLoggedOff){activity("Ignition off; sleeping in 6 s");ignLoggedOff=true;ignLoggedOn=false;}
  if(!seen||!off)return;
  const uint32_t now=millis();
  if(now-off<IGN_OFF_SLEEP_MS)return;
  if(const char *why=ignitionSleepHold()){
    if(!ignHoldLogMs||now-ignHoldLogMs>=30000){ignHoldLogMs=now;activity(String("Ignition off; staying awake while ")+why);}
    return;
  }
  ignitionSleepNow();
}

String ignitionSleepJson(){
  const uint32_t off=ignOffSinceMs;
  return String("{\"ignitionOn\":")+(ignHigh?"true":"false")+
    ",\"seenOn\":"+(ignSeenOn?"true":"false")+",\"wokeFromSleep\":"+(ignWokeFromSleep?"true":"false")+
    ",\"offForMs\":"+String(off?millis()-off:0)+",\"sleepAfterMs\":"+String(IGN_OFF_SLEEP_MS)+"}";
}
#else
void ignitionSleepBegin(){}
void ignitionSleepTick(){}
bool ignitionKeyOff(){return false;}
String ignitionSleepJson(){return "{\"supported\":false}";}
#endif
