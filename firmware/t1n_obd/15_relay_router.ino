// Four permanently wired TLIN1027-Q1 K-line transceivers.
// ESP32 UART2 is reassigned to the selected RX/TX GPIO pair; no relays.
// Each transceiver: RXD pin 1 -> RX GPIO with individual 3.3V pull-up,
// TXD pin 4 <- TX GPIO, EN pin 2 -> 3.3V, LIN pin 6 -> assigned OBD pin.
// Current wiring: chip1 CR2 OBD7, chip2 HVAC OBD15, chip3 EGS OBD11, chip4 ABS OBD9.
// Check all selected pins against the exact ESP32 board variant.
#if defined(CONFIG_IDF_TARGET_ESP32P4)
// Confirmed TLIN1027 wiring: RXD is pin 1 and TXD is pin 4.
#include "release_profile.h"
#if T1N_BOARD_R12
// R12 PCB: chip 2 (HVAC/cluster OBD15) is not fitted; GPIO28/30 carry CAN.
// 255 marks the channel unwired: no GPIO is touched and its modules report
// "No TLIN1027 channel assigned".
static constexpr uint8_t K_RX[4]  = {52,255,49,2};
static constexpr uint8_t K_TX[4]  = {51,255,4,23};
static constexpr uint8_t K_OBD[4] = {7,255,11,9};
static constexpr uint8_t K_MODULE[4] = {0,255,2,1}; // CR2, none, EGS, ABS
#else
static constexpr uint8_t K_RX[4]  = {52,30,49,2};
static constexpr uint8_t K_TX[4]  = {51,28,4,T1N_REWIRED_AUDIO ? 23 : 7};
static const uint8_t K_OBD[4] = {7,15,11,9};
static const uint8_t K_MODULE[4] = {0,3,2,1}; // CR2, HVAC, EGS, ABS
#endif
#else
static const uint8_t K_RX[4]  = {13,14,26,33};
static const uint8_t K_TX[4]  = {23,27,21,32};
static const uint8_t K_OBD[4] = {7,15,11,9};
static const uint8_t K_MODULE[4] = {0,3,2,1}; // CR2, HVAC, EGS, ABS
#endif
int selectedKline = -1;
bool relayGpioUsable(uint8_t pin){
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  return pin>=1&&pin<=54;
#else
  return pin>=1&&pin<=39;
#endif
}
int relayIndexForModule(ModuleId m) {
  for(int i=0;i<4;i++)if(K_OBD[i]!=255&&K_OBD[i]==moduleObdPin(m))return i;
  return -1;
}
bool moduleWired(ModuleId m){return relayIndexForModule(m)>=0;}
void allRelaysOff() {
  // Legacy name retained for existing session/config call sites.
  // Never drive a K-line dominant as part of channel switching.
  if(uartAttached){KL.end();uartAttached=false;}
  // Leave the other session's channel alone: its UART owns that TX pin.
  const int reserved=kReservedChannel();
  for(int i=0;i<4;i++)if(i!=reserved&&relayGpioUsable(K_TX[i])){pinMode(K_TX[i],OUTPUT);digitalWrite(K_TX[i],HIGH);}
}
void initRelayRouting(){
  allRelaysOff();
  for(int i=0;i<4;i++)if(relayGpioUsable(K_RX[i]))pinMode(K_RX[i],INPUT_PULLUP); // diagnostic fallback for TLIN1027 open-drain RXD
  selectedKline=-1;
  TX_PIN=K_TX[0];RX_PIN=K_RX[0];
#if defined(CONFIG_IDF_TARGET_ESP32P4) && T1N_BOARD_R12
  // No CAN driver yet: hold the transceiver recessive so it never loads the bus.
  digitalWrite(T1N_CAN_TX_PIN,HIGH);pinMode(T1N_CAN_TX_PIN,OUTPUT);pinMode(T1N_CAN_RX_PIN,INPUT);
  pinMode(T1N_IGNITION_SENSE_PIN,INPUT);
  activity("R12 wiring: CR2 OBD7 TX51/RX52, EGS OBD11 TX4/RX49, ABS OBD9 TX23/RX2; HVAC/cluster channel not fitted; CAN TX28/RX30 idle; ignition sense GPIO3");
#elif defined(CONFIG_IDF_TARGET_ESP32P4)
  activity("P4 wiring: CR2=chip1/OBD7, HVAC=chip2/OBD15, EGS=chip3/OBD11, ABS=chip4/OBD9");
#else
  activity("Four-channel wiring: CR2=chip1/OBD7, HVAC=chip2/OBD15, EGS=chip3/OBD11, ABS=chip4/OBD9");
#endif
}
bool selectRelayForModule(ModuleId m){
  int idx=relayIndexForModule(m);
  if(idx<0){lastError="No TLIN1027 channel assigned to "+moduleName(m);activity(lastError);return false;}
  allRelaysOff();
  TX_PIN=K_TX[idx];
  RX_PIN=K_RX[idx];
  selectedKline=idx;
  pinMode(RX_PIN,INPUT_PULLUP); // TLIN1027 RXD is open drain; external 1k-10k preferred
  digitalWrite(TX_PIN,HIGH); // recessive idle before any UART activity
  activity("Selected TLIN channel "+String(idx+1)+" OBD"+String(K_OBD[idx])+
           " RX GPIO"+String(RX_PIN)+" TX GPIO"+String(TX_PIN));
  return true;
}
// Passive voltage-logic inspection: READS ONLY RXD and TXD, never drives an ECU output.
String klineLogicJson(){
  String s="{\"lines\":[";
  for(int i=0;i<4;i++){
    if(i)s+=",";
    s+="{\"obdPin\":"+(K_OBD[i]==255?String("null"):String(K_OBD[i]))+
       ",\"module\":\""+jsonEscape(K_MODULE[i]==255?String("Unconnected"):moduleName((ModuleId)K_MODULE[i]))+"\""+
       ",\"rxGpio\":"+(K_RX[i]==255?String("null"):String(K_RX[i]))+
       ",\"txGpio\":"+(K_TX[i]==255?String("null"):String(K_TX[i]))+
       ",\"rxHigh\":"+String(relayGpioUsable(K_RX[i])&&digitalRead(K_RX[i])==HIGH?1:0)+
       ",\"txHigh\":"+String(relayGpioUsable(K_TX[i])&&digitalRead(K_TX[i])==HIGH?1:0)+"}";
  }
#if defined(CONFIG_IDF_TARGET_ESP32P4) && T1N_BOARD_R12
  s+="],\"ignitionSense\":{\"gpio\":"+String(T1N_IGNITION_SENSE_PIN)+",\"high\":"+String(digitalRead(T1N_IGNITION_SENSE_PIN)==HIGH?1:0)+"}";
  s+=",\"can\":{\"txGpio\":"+String(T1N_CAN_TX_PIN)+",\"rxGpio\":"+String(T1N_CAN_RX_PIN)+",\"driver\":false}}";
  return s;
#else
  return s+"]}";
#endif
}
String relayDiagnosticsJson(){
  String s="{\"activeLow\":0,\"channels\":[";
  for(int i=0;i<4;i++){
    if(i)s+=",";
    s+="{\"relay\":"+String(i+1)+",\"gpio\":"+(K_RX[i]==255?String("null"):String(K_RX[i]))+
      ",\"txGpio\":"+(K_TX[i]==255?String("null"):String(K_TX[i]))+",\"obdPin\":"+(K_OBD[i]==255?String("null"):String(K_OBD[i]))+
      ",\"module\":"+String(K_MODULE[i])+",\"commandedOn\":"+
      String(selectedKline==i?1:0)+",\"readback\":-1,\"expected\":\"UART RX/TX\"}";
  }
  return s+"]}";
}
bool manualRelayTest(int idx,String &result){
  // Old relay-test API cannot test always-wired TLIN channels.
  result="No relays installed; channel tests are unavailable. Use module Connect to test communication.";
  return false;
}
