/*
  Sprinter T1N CR2 Scanner V1.3 - Configurable
  Target: 2001-2003 T1N OM612 CR2/EDC15C6 on OBD pin 7
  Hardware already proven on this van:
    ESP32 GPIO17 -> 1k -> P2N2222A base, emitter GND, collector K-line
    ESP32 GPIO16 <- LM311 output, 7.5k pull-up to 3.3V

  This scanner is built from the exact Autel replay / glitchless UART attach
  sequence that successfully opened CR2 on the vehicle.

  Features:
    - One-button CR2 connect using the proven full Autel preamble
    - Configurable post-C1 request (default 83 00), optional/non-blocking
    - Configurable TesterPresent keep-alive
    - Automatic reconnect status handling
    - Live polling of native CR2 local-identifier groups
    - Configurable native DTC read payload (default 18 02 00 00)
    - Configurable DTC clear payload (default 14 00 00) with UI confirmation
    - KWP payload terminal for additional services without hand-building checksum
    - Raw response display and decoded live-data display

  IMPORTANT:
    Several native live-data byte mappings came from the recovered T1N workbench
    and should still be treated as experimental until each value is cross-checked
    against a known-good scanner. Raw responses are always shown.
*/

#include <Arduino.h>
#include "sketch_types.h"
#include "operator_runner.h"
bool operatorOwns();
void operatorBegin();
void operatorTick();
String operatorStatusJson();
uint32_t operatorCurrentJob();
bool operatorAction(const String &action,int id,uint32_t job,bool confirmed,int observation=0);
#include "pointer_reply.h"
#include "bounded_json.h"
#if defined(T1N_ABS_PULSE_QUALIFICATION) && !defined(T1N_ABS_OFF_QUALIFICATION)
#error "Pump pulse research profile requires the qualification controller"
#endif
#ifdef T1N_ABS_OFF_QUALIFICATION
#include "abs_off_qualification.h"
#ifdef T1N_ABS_PULSE_QUALIFICATION
#include "abs_pump_pulse.h"
#endif
bool absQualificationOwnsUart();
void absQualificationTick();
bool absQualificationHolding();
bool absQualificationNeedsPriority();
void absQualificationRoutes();
#endif
#include <WiFi.h>
#include <esp_system.h>
#include <WebServer.h>
#include <HardwareSerial.h>
#include <Preferences.h>
#include <driver/uart.h>
#include <Update.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <mbedtls/md.h>
#if defined(CONFIG_IDF_TARGET_ESP32P4)
#include <SD_MMC.h>
#include "p4_session_csv_bridge.h"
#define SD SD_MMC
#else
#include <SD.h>
#endif
#include <FFat.h>
// Storage (37_sd_storage.ino): internal flash first, microSD as overflow.
fs::FS &store();bool storeReady();const char *storeName();bool storeMoving();bool flashStoreReady();
#include "dtc_pack.h"
#include "wifi_networks.h"
#include "self_update_bridge.h"
// 91_wifi_networks.ino: saved networks, joined from the screen or web app.
void wifiLoadSaved();void wifiStartStation();void wifiNetworksTick();String wifiSavedJson();
bool wifiRememberAndJoin(const String &ssid,const String &password,const char *source,String &why);
bool wifiForget(const String &ssid);bool wifiIsSaved(const char *ssid);int wifiSavedCount();const char *wifiSavedName(int i);
// 92_self_update.ino: signed online updates with automatic rollback.
void selfUpdateBegin();void selfUpdateTick();void selfUpdateRoutes();bool selfUpdateOwnsLines();bool selfUpdateBusy();
dtc_pack::Pack dtcPackRead();  // 40_dtc_pack.ino: fault reference for the touchscreen

// Cross-sketch declarations for the autonomous logger; no simulation data is
// presented as real ECU history.
#include "egs_freeze_frame.h"
struct MonModule;
uint32_t monitorDtcSnapshot(uint8_t mod,const uint16_t* codes,const uint8_t* statuses,uint8_t count,const DtcSubFault* details);
void monitorPersistedSample(uint8_t mod);
void monitorBegin();
void monitorTick();
bool monitorStorageSelfTest(String &report);
bool monitorDtcSelfTest(String &report);
String monitorStatusJson();
String historyClockJson();
void sessionCsvNewConnection();

// ---------------- Hardware ----------------
int TX_PIN = 27; // default channel 2: engine OBD7
int RX_PIN = 14;
static const bool TX_DRIVE_LOW_HIGH = false; // TLIN1027 TXD LOW drives dominant
static const bool RX_HIGH_MEANS_K_HIGH = true;

#ifdef T1N_ABS_PULSE_QUALIFICATION
static const char* FIRMWARE_VERSION = "1.10.47-abs-manual-start-stop-r3";
#elif defined(T1N_ABS_OFF_QUALIFICATION)
static const char* FIRMWARE_VERSION = "1.10.47-abs-off-qualification-r2";
#else
#if defined(CONFIG_IDF_TARGET_ESP32P4)
static const char* FIRMWARE_VERSION = "1.10.90-p4-antlink-web-r23";
#else
static const char* FIRMWARE_VERSION = "1.10.47-history-export-test";
#endif
#endif
WebServer web(80);
uint32_t lastMainLoopMs=0;
// K-line UARTs: the engine's session on UART2 and, on the P4, a second session
// for scheduled module checks on UART3 (21_kline_context.ino). KL names the
// UART of whichever session context is loaded.
HardwareSerial KLMain(2);
#if defined(CONFIG_IDF_TARGET_ESP32P4)
HardwareSerial KLAux(3);
#endif
HardwareSerial *klPort=&KLMain;
#define KL (*klPort)
Preferences prefs;

// ---------------- Configurable scanner settings ----------------
struct ScannerConfig {
  uint32_t baud = 10400;
  uint32_t byteSpacingUs = 5952;
  uint32_t fastLowUs = 25002;
  uint32_t fastFirstByteUs = 50082;
  uint32_t preIdleMs = 300;
  uint32_t slowBitUs = 200000;
  uint8_t slowAddress = 0x33;
  uint8_t ecuAddr = 0x12;
  uint8_t testerAddr = 0xF3;
  uint32_t rxFirstTimeoutMs = 700;
  uint32_t rxQuietMs = 25;
  uint32_t p3MinMs = 60;
  uint32_t c1WaitMs = 500;

  uint32_t rC133_1 = 0;
  uint32_t rC133_2 = 4282441;
  uint32_t rSlow   = 13775447;
  uint32_t rF7     = 15888088;
  uint32_t rVin1   = 16338504;
  uint32_t rVin2   = 16756626;
  uint32_t rVin3   = 17148459;
  uint32_t rA81_1  = 21685853;
  uint32_t rA81_2  = 25309547;
  uint32_t rA81_3  = 28843252;
  uint32_t rA82_1  = 29540752;
  uint32_t rA82_2  = 30223306;
  uint32_t rA82_3  = 30909506;
  uint32_t rCR2    = 33458185;

  bool sendPostC1 = true;
  bool requirePostC1 = false;
  uint32_t postC1DelayMs = 620;
  uint32_t postC1TimeoutMs = 700;
  uint32_t keepaliveIntervalMs = 1800;
  uint8_t keepaliveMissLimit = 3;
  uint32_t pollIntervalMs = 300;

  // K-line relay router. relayModule: 0=Engine, 1=ABS, 2=EGS, 255=unused.
  uint8_t relayGpio[4] = {25,26,27,32};
  uint8_t relayObdPin[4] = {15,11,9,7};
  uint8_t relayModule[4] = {255,2,1,0};
  bool relayActiveLow = true;

  String frameC133 = "C1 33 F1 81 66";
  String frameF7   = "F7";
  String frameVIN  = "68 6A F1 09 02 CE";
  String frameA81  = "81 01 F3 81 F6";
  String frameA82  = "81 01 F3 82 F7";
  String frameCR2  = "81 12 F3 81 07";
  String expectedSync = "55 08 08";
  String expectedComp = "CC";
  String expectedC1 = "83 F3 12 C1 EF 8F C7";

  String postC1Payload = "83 00";
  String postC1Expected = "C3 00";
  String testerPresentPayload = "3E";
  String testerPresentExpected = "7E";
  String dtcReadPayload = "18 02 00 00";
  String dtcClearPayload = "14 00 00";
  String disconnectPayload = "20";
  String pollGroups = "10,12,13,18,20,22,28,30";
} cfg;

// ---------------- Wi-Fi ----------------
String wifiSSID = "";
String wifiPASS = "";
String apSSID   = "T1N-Scanner";
String apPASS   = "sprinter123";

// ---------------- State ----------------
volatile bool uartAttached = false;
volatile bool busy = false;
bool cr2Connected = false;
bool diagnosticSession = false;
bool livePolling = false;
uint32_t nextPollMs = 0;
uint32_t lastGoodTrafficMs = 0;

enum ModuleId : uint8_t { MOD_ENGINE=0, MOD_ABS=1, MOD_EGS=2, MOD_HZR=3, MOD_EWM=4, MOD_KI=5, MOD_HBM=6 };
bool relayGpioUsable(uint8_t pin);
void allRelaysOff();
void initRelayRouting();
int relayIndexForModule(ModuleId m);
bool moduleWired(ModuleId m);
void ignitionSleepBegin();void ignitionSleepTick();bool ignitionKeyOff();String ignitionSleepJson();void driveLogSleep();void historySleep();
bool selectRelayForModule(ModuleId m);
String relayDiagnosticsJson();
bool manualRelayTest(int idx,String &result);
int kReservedChannel();
bool kParkedHas(ModuleId m);
bool auxSupported(ModuleId m);
bool auxActive();ModuleId auxModule();bool auxReadFaults();
void driveLogEvent(const String &line);void driveLogBegin();void driveLogTick();void driveSendTick();void driveLogRoutes();
bool auxStart(ModuleId mod,uint32_t limitMs);
void auxStop(const char *why);
void auxTick();
void kContextBegin();
ModuleId activeModule = MOD_ENGINE;
uint8_t activeEcuAddr = 0x12;
ModuleId requestedModule = MOD_ENGINE;
uint8_t consecutiveRequestFailures = 0;

struct ValueState {
  double value = 0;
  String text = "--";
  String unit = "";
  bool valid = false;
  uint32_t updatedMs = 0;
};

ValueState engRpm, engSpeed, engLoad, engCoolant, engIntake, engFuelTemp, engOilTemp, engEgtPre, engEgtPost;
ValueState engMaf, engPedal1, engPedal2, engAtmos, engBattery, engSensor5v1, engSensor5v2, engOilQuality, engOilLevel;
ValueState engLowFuel, engLowFuelRawV, engLowFuelDiag, engLowFuelMin;
ValueState engBoost, engBoostTarget, engRail, engRailTarget, engEgr, engBoostDuty, engDrvCurrent, engFuelQty, engFuelRate;
ValueState engCylCorr[5], engCylRpm[5];
ValueState engIdleTarget, engDiagIdleTarget, engSpeedTarget, engAirMassTarget, engEgrAirMassTarget, engMafTarget;
ValueState engFuelReqADR, engFuelReqFGR, engFuelReqPWG, engFuelReqSync;
ValueState absWheelFL, absWheelFR, absWheelRL, absWheelRR, absVoltage, absWheelSensorV, absBrakeLamp, absBrakeSwitch, absPump, absOutletFL, absOutletFR;
ValueState absExtra[19]; bool absKm20=false; String absPartId="";
ValueState egsCan[26]; // CBF-verified EGS embedded CAN-status data
ValueState egsExtra[34]; // Additional EGS CBF-defined status, selector and solenoid measurements
ValueState egsTemp, egsGear, egsTargetGear, egsRecognizedGear, egsSelector, egsProgram, egsConverterStatus, egsOutputRpm, egsTurbineRpm, egsN2Rpm, egsN3Rpm, egsEngineRpm, egsWheelFLRpm, egsWheelFRRpm, egsWheelRLRpm, egsWheelRRRpm, egsVehicleSpeed, egsFrontSpeed, egsBattery, egsSensorSupply, egsAskSupply, egsValveSupply, egsConverterSlip, egsConverterTargetSlip, egsConverterPressure, egsEngineTorque, egsConvertedTorque, egsModPressure, egsShiftPressure, egsModCurrentActual, egsModCurrentTarget, egsShiftCurrentActual, egsShiftCurrentTarget, egsTccDuty, egsPedal, egsGrade, egsMinGear, egsMaxGear, egsCoolant, egsOdometer, egsKickdown, egsLimp, egsCurrentFault, egsUpshift, egsDownshift, egsTccActive;

void setNum(ValueState &v,double x,const String &unit,int decimals=1){v.value=x;v.unit=unit;v.text=String(x,decimals);v.valid=true;v.updatedMs=millis();}
void setTxt(ValueState &v,const String &x){v.text=x;v.unit="";v.valid=true;v.updatedMs=millis();}
bool stale(const ValueState &v,uint32_t age=24000){return !v.valid || millis()-v.updatedMs>age;}
String moduleName(ModuleId m){return m==MOD_ENGINE?"Engine / CR2":m==MOD_ABS?"ABS / ABSBR901":m==MOD_EGS?"Transmission / EGS52":m==MOD_HZR?"HVAC / HZRKL":m==MOD_EWM?"Shift Lever / EWM":m==MOD_HBM?"Auxiliary Heater / HBM":"Instrument Cluster / KI";}
uint8_t moduleAddr(ModuleId m){return m==MOD_ENGINE?0x12:m==MOD_ABS?0x34:m==MOD_EGS?0x20:m==MOD_HZR?0x50:m==MOD_EWM?0x24:m==MOD_HBM?0xb0:0x69;}
uint8_t moduleObdPin(ModuleId m){return m==MOD_ENGINE?7:m==MOD_ABS?9:m==MOD_EGS?11:m==MOD_EWM?9:15;}

uint32_t p3ReadyAtMs = 0;
uint8_t keepaliveMisses = 0;

String scannerStatus = "DISCONNECTED";
String lastTxHex = "";
String lastRxHex = "";
String lastError = "";
String dtcText = "No DTC read yet.";
uint32_t egsIdentitySession=0;  // carried with the owning K-line context
bool egsKnownSnapshotProfile=false;
String egsVariantId = "";
String egsVariantRaw = "";
String egsIdentRaw = "";
String logText = "";
String activityLogText = "";
static const size_t RAW_LOG_BYTES=2048, ACTIVITY_LOG_BYTES=2048;

struct LiveGroup {
  uint8_t id;
  const char *name;
  bool enabled;
  String raw;
  String decoded;
};

LiveGroup liveGroups[] = {
  {0x10, "OBD-style values", true,  "", ""},
  {0x12, "Primary sensors", true,  "", ""},
  {0x13, "Additional sensors / low fuel pressure", true, "", ""},
  {0x18, "Actuator duties / rail pressure", true, "", ""},
  {0x20, "Raw sensor voltages", true, "", ""},
  {0x22, "Diagnostic-converted sensors", true, "", ""},
  {0x28, "Cylinder-selective data", true, "", ""},
  {0x30, "Requested / target values", true, "", ""}
};
static const int LIVE_GROUP_COUNT = sizeof(liveGroups) / sizeof(liveGroups[0]);
int pollIndex = 0;

extern bool hzrFanOverrideActive;
bool hzrFanRead(String &out);
bool hzrFanStart(String &out);
bool hzrFanStop(String &out);
void hzrFanTick();
String hzrFanFeedbackJson();
void markSessionLost(const String &why);
void notePollResult(bool ok);
