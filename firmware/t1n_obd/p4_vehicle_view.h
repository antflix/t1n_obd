#pragma once
#include "startup_check.h"
#include "wheel_balance.h"
#include "tpms.h"
// What the touchscreen needs from the start-up check and wheel balance. Filled
// on the diagnostic task (39_vehicle_checks.ino), copied under the snapshot lock.
struct P4StartupView {
  uint32_t generation, elapsedMs;
  bool active, finished;
  startup::State overall;
  startup::Item item[startup::Count];
};
struct P4WheelView {
  uint8_t source;  // 0 none, 1 transmission (rpm), 2 ABS (km/h)
  bool fresh, moving, turning, hasKmh, averageReady;
  uint32_t ageMs, samples;
  float value[4], kmh[4], share[4], average[4];
  wheels::Level level[4];
};
// Bluetooth tire sensors (39_tpms.ino): the sensor assigned to each wheel and
// every same-format sensor heard nearby, for assigning them on the screen.
constexpr uint8_t P4_TPMS_NEARBY=8;
struct P4TpmsWheel {
  char sensor[20];         // ID as entered, normalised ("AA:75:00"); empty when unassigned
  bool heard, pressure;
  float psi, adjusted, tempC, volts;
  uint32_t ageMs;
  int8_t rssi;
  tpms::Level level;
};
// trend: the sensor's own falling / rising flag from a packet under 2 minutes old.
struct P4TpmsNearby { char id[12]; bool pressure; float psi; uint32_t ageMs; int8_t rssi, wheel; tpms::Trend trend; };
struct P4TpmsView {
  bool started, failed;
  P4TpmsWheel wheel[tpms::Wheels];
  P4TpmsNearby nearby[P4_TPMS_NEARBY];
  uint8_t nearbyCount;
  tpms::AlertSettings alert;
  // Low-tire alarm: the tires that are low now, a generation that changes when
  // a tire newly goes low, and the first low tire's reason.
  uint8_t lowMask;
  uint32_t lowGeneration;
  char lowText[80];
};
struct P4VehicleView { P4StartupView startup; P4WheelView wheels; P4TpmsView tpms; };

// Mailbox from the touchscreen to the main loop: a new sensor ID for a wheel
// (empty clears it). The loop validates, applies and saves it.
static portMUX_TYPE p4TpmsMux=portMUX_INITIALIZER_UNLOCKED;
static char p4TpmsAskId[tpms::Wheels][24];
static bool p4TpmsAsked[tpms::Wheels];
static void p4TpmsAsk(uint8_t w,const char *id) {
  if(w>=tpms::Wheels)return;
  portENTER_CRITICAL(&p4TpmsMux); snprintf(p4TpmsAskId[w],sizeof(p4TpmsAskId[w]),"%s",id?id:""); p4TpmsAsked[w]=true; portEXIT_CRITICAL(&p4TpmsMux);
}
static bool p4TpmsTake(uint8_t w,char *id,size_t n) {
  bool ok; portENTER_CRITICAL(&p4TpmsMux); ok=w<tpms::Wheels&&p4TpmsAsked[w];
  if(ok){snprintf(id,n,"%s",p4TpmsAskId[w]);p4TpmsAsked[w]=false;}
  portEXIT_CRITICAL(&p4TpmsMux); return ok;
}
// New low-tire alert settings from the touchscreen.
static tpms::AlertSettings p4TpmsAskAlertSettings;
static bool p4TpmsAlertAsked;
static void p4TpmsAskAlert(const tpms::AlertSettings &a) {
  portENTER_CRITICAL(&p4TpmsMux); p4TpmsAskAlertSettings=a; p4TpmsAlertAsked=true; portEXIT_CRITICAL(&p4TpmsMux);
}
static bool p4TpmsTakeAlert(tpms::AlertSettings &a) {
  bool ok; portENTER_CRITICAL(&p4TpmsMux); ok=p4TpmsAlertAsked; if(ok){a=p4TpmsAskAlertSettings;p4TpmsAlertAsked=false;}
  portEXIT_CRITICAL(&p4TpmsMux); return ok;
}
