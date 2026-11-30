// Standalone hardware test of the scanner display and onboard microSD.
#include <Arduino.h>
#include <SD_MMC.h>
#include "../t1n_obd/p4_display_test.h"

void setup() {
  Serial.begin(115200);
  p4DisplayTestBegin();
  bool mounted=SD_MMC.begin("/sdcard",false,false,SDMMC_FREQ_DEFAULT);
  if(mounted) Serial.printf("Onboard SD mounted: %llu MiB\n",SD_MMC.totalBytes()/1048576ULL);
  else Serial.println("Onboard SD not mounted (no card or unsupported filesystem)");
}
void loop() { p4DisplayTestTick(); delay(100); }
