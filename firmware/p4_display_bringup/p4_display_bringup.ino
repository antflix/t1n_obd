// ESP32-P4 / ER-TFT050B1-1-5517 standalone display bring-up.
// Bench image: it does not start the scanner, Wi-Fi, or ECU communication.
// GPIO map is the user's annotated breakout-board image (FFC pin -> GPIO).
#include <Arduino.h>
#include <Wire.h>
#include <SD_MMC.h>
#include "gsl1680.h"
#include "gsl_panel_firmware.h"

static constexpr int LCD_DATA[8] = {23,50,26,49,27,5,32,4}; // FFC 15-22
static constexpr int LCD_RD=20, LCD_WR=31, LCD_CS=21, LCD_RS=30, LCD_RESET=22;
static constexpr int TOUCH_INT=46, TOUCH_SDA=7, TOUCH_SCL=48, TOUCH_RESET=24;
static Gsl1680 touch(Wire);
static bool lcdReady=false, touchReady=false;

static void lcdDirection(uint8_t mode) {
  for (auto pin : LCD_DATA) pinMode(pin, mode);
}
static void lcdWrite(bool data, uint8_t value) {
  digitalWrite(LCD_CS, LOW);
  digitalWrite(LCD_RS, data ? HIGH : LOW);
  for (int bit=0; bit<8; ++bit) digitalWrite(LCD_DATA[bit], (value >> bit) & 1);
  delayMicroseconds(1);
  digitalWrite(LCD_WR, LOW); delayMicroseconds(1); digitalWrite(LCD_WR, HIGH);
  digitalWrite(LCD_CS, HIGH);
}
static uint8_t lcdRead(bool data) {
  lcdDirection(INPUT);
  digitalWrite(LCD_RS, data ? HIGH : LOW);
  digitalWrite(LCD_CS, LOW); digitalWrite(LCD_RD, LOW); delayMicroseconds(2);
  uint8_t value=0;
  for (int bit=0; bit<8; ++bit) value |= (digitalRead(LCD_DATA[bit]) ? 1 : 0) << bit;
  digitalWrite(LCD_RD, HIGH); digitalWrite(LCD_CS, HIGH);
  lcdDirection(OUTPUT);
  return value;
}
static void regWrite(uint8_t reg, uint8_t value) { lcdWrite(false,reg); lcdWrite(true,value); }
static uint8_t regRead(uint8_t reg) { lcdWrite(false,reg); return lcdRead(true); }
static void reg16(uint8_t reg, uint16_t value) { regWrite(reg,value); regWrite(reg+1,value>>8); }
static bool waitStatus(uint8_t mask, uint8_t expected, uint32_t timeoutMs) {
  uint32_t start=millis();
  do { if ((lcdRead(false)&mask)==expected) return true; delay(1); } while (millis()-start<timeoutMs);
  return false;
}

// Register initialization follows the LT7381 controller sequence and the
// 1024x600 timings recorded from the manufacturer's example in the project
// notes. Panel timing and readback still require physical verification.
static bool lcdBegin() {
  pinMode(LCD_CS,OUTPUT); pinMode(LCD_RD,OUTPUT); pinMode(LCD_WR,OUTPUT);
  pinMode(LCD_RS,OUTPUT); pinMode(LCD_RESET,OUTPUT);
  digitalWrite(LCD_CS,HIGH); digitalWrite(LCD_RD,HIGH); digitalWrite(LCD_WR,HIGH);
  lcdDirection(OUTPUT);
  digitalWrite(LCD_RESET,LOW); delay(100); digitalWrite(LCD_RESET,HIGH); delay(150);
  uint8_t status=lcdRead(false);
  Serial.printf("LT7381 initial status: 0x%02X\n",status);
  if (status==0xff || !waitStatus(0x02,0,500)) return false;
  // Test a readable/writable width register before sending configuration.
  uint8_t old=regRead(0x54); regWrite(0x54,0x40); uint8_t check=regRead(0x54); regWrite(0x54,old);
  Serial.printf("LT7381 bus register test: 0x%02X\n",check);
  if(check!=0x40) return false;
  // Vendor's 1024x600 example: 51 MHz pixel clock, 100 MHz core/memory.
  regWrite(0x05,0xca); regWrite(0x06,102);
  regWrite(0x07,0x8a); regWrite(0x08,100);
  regWrite(0x09,0x8a); regWrite(0x0a,100);
  regWrite(0x00,0x80); delay(2);
  regWrite(0xe0,0x29); regWrite(0xe1,0x03); reg16(0xe2,0x01e6); regWrite(0xe4,1);
  if(!waitStatus(0x04,0x04,500)) { Serial.println("LT7381 SDRAM not ready"); return false; }
  // 8-bit host; panel RGB interface; panel timings from the vendor example.
  regWrite(0x01,(regRead(0x01)&~0x19)|0x10);
  regWrite(0x12,0x80); regWrite(0x13,0x00);
  regWrite(0x14,127); regWrite(0x15,0); regWrite(0x16,16); regWrite(0x17,4);
  regWrite(0x18,19); regWrite(0x19,1); reg16(0x1a,599); reg16(0x1c,19);
  regWrite(0x1e,11); regWrite(0x1f,2);
  for(uint8_t r=0x20;r<=0x23;r++)regWrite(r,0);
  reg16(0x24,1024); reg16(0x26,0); reg16(0x28,0);
  for(uint8_t r=0x50;r<=0x53;r++)regWrite(r,0);
  reg16(0x54,1024); reg16(0x56,0); reg16(0x58,0);
  reg16(0x5a,1024); reg16(0x5c,600); regWrite(0x5e,1);
  regWrite(0x85,0x0a); regWrite(0x88,100); regWrite(0x8a,100);
  regWrite(0x8c,100); regWrite(0x8e,100); regWrite(0x86,0x33);
  regWrite(0x12,0xc0);
  return true;
}
static void rectangle(uint16_t x0,uint16_t y0,uint16_t x1,uint16_t y1,uint16_t color) {
  regWrite(0xd2,color>>8); regWrite(0xd3,color>>3); regWrite(0xd4,color<<3);
  reg16(0x68,x0); reg16(0x6a,y0); reg16(0x6c,x1); reg16(0x6e,y1);
  regWrite(0x76,0xe0);
  uint32_t start=millis(); while((regRead(0x76)&0x80) && millis()-start<500) delay(1);
}
void setup() {
  Serial.begin(115200); delay(500);
  Serial.println("T1N P4 display bring-up: no ECU traffic");
  lcdReady=lcdBegin();
  if(lcdReady) {
    Serial.println("LT7381 register check passed; drawing color bars");
    rectangle(0,0,340,599,0xf800); rectangle(341,0,681,599,0x07e0); rectangle(682,0,1023,599,0x001f);
  } else Serial.println("LT7381 did not respond; check display power and FFC orientation");
  pinMode(TOUCH_INT,INPUT); pinMode(TOUCH_RESET,OUTPUT);
  digitalWrite(TOUCH_RESET,LOW); delay(20); digitalWrite(TOUCH_RESET,HIGH); delay(50);
  if(Wire.begin(TOUCH_SDA,TOUCH_SCL,100000)) {
    Wire.beginTransmission(0x40);
    bool present=Wire.endTransmission()==0;
    Serial.printf("GSL1680 I2C address 0x40: %s\n",present?"ACK":"no response");
    if(present) {
      touchReady=touch.begin(GSL_PANEL_FIRMWARE,sizeof(GSL_PANEL_FIRMWARE)/sizeof(GSL_PANEL_FIRMWARE[0]));
      Serial.printf("GSL1680 panel firmware: %s\n",touchReady?"running":"failed");
    }
  } else Serial.println("Touch I2C failed to start");
  bool mounted=SD_MMC.begin("/sdcard",false,false,SDMMC_FREQ_DEFAULT);
  if(mounted) Serial.printf("Onboard SD mounted: %llu MiB\n",SD_MMC.totalBytes()/1048576ULL);
  else Serial.println("Onboard SD not mounted (no card or unsupported filesystem)");
}
void loop() {
  if(touchReady) {
    GslTouch points[5]; uint8_t count;
    if(touch.readTouch(points,5,count) && count) {
      Serial.printf("Touch: %u,%u id %u\n",points[0].x,points[0].y,points[0].id);
      if(lcdReady && points[0].x<1024 && points[0].y<600) {
        uint16_t x=points[0].x, y=points[0].y;
        rectangle(x,y,min((int)x+8,1023),min((int)y+8,599),0xffff);
      }
    }
  }
  delay(100);
}
