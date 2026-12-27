#pragma once
// ESP32-P4 / ER-TFT050B1-1-5517 display test shared by scanner and bench build.
// Display-end pin n maps to breakout pin 41-n with the current ribbon.
#include <Arduino.h>
#include <Wire.h>
#include "gsl1680.h"
#include "gsl_panel_firmware.h"
#include "release_profile.h"
#include "p4_boot_logo.h"

static constexpr int LCD_DATA[8] = {24,48,47,46,33,32,27,26}; // display pins 15-22
static constexpr int LCD_RD=31, LCD_WR=29, LCD_CS=50, LCD_RS=5, LCD_RESET=T1N_BOARD_R12?25:3;
static constexpr int TOUCH_INT=23, TOUCH_SDA=22, TOUCH_SCL=21, TOUCH_RESET=20;
static Gsl1680 touch(Wire);
static bool lcdReady=false, touchReady=false;
// Expose startup progress to the web API even when serial is unavailable.
static volatile int lcdTestStage=0, lcdInitialStatus=-1, lcdRegisterCheck=-1;
static volatile int touchTestStage=0, touchProbeResult=-1;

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
  lcdInitialStatus=status;
  lcdTestStage=1;
  Serial.printf("LT7381 initial status: 0x%02X\n",status);
  if (status==0xff || !waitStatus(0x02,0,500)) return false;
  // Test a readable/writable width register before sending configuration.
  uint8_t old=regRead(0x54); regWrite(0x54,0x40); uint8_t check=regRead(0x54); regWrite(0x54,old);
  lcdRegisterCheck=check;
  lcdTestStage=2;
  Serial.printf("LT7381 bus register test: 0x%02X\n",check);
  if(check!=0x40) return false;
  // Vendor's 1024x600 example: 51 MHz pixel clock, 100 MHz core/memory.
  regWrite(0x05,0xca); regWrite(0x06,102);
  regWrite(0x07,0x8a); regWrite(0x08,100);
  regWrite(0x09,0x8a); regWrite(0x0a,100);
  regWrite(0x00,0x80); delay(2);
  regWrite(0xe0,0x29); regWrite(0xe1,0x03); reg16(0xe2,0x01e6); regWrite(0xe4,1);
  lcdTestStage=3;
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
  lcdTestStage=4;
  return true;
}
static void rectangle(uint16_t x0,uint16_t y0,uint16_t x1,uint16_t y1,uint16_t color) {
  regWrite(0xd2,color>>8); regWrite(0xd3,color>>3); regWrite(0xd4,color<<3);
  reg16(0x68,x0); reg16(0x6a,y0); reg16(0x6c,x1); reg16(0x6e,y1);
  regWrite(0x76,0xe0);
  uint32_t start=millis(); while((regRead(0x76)&0x80) && millis()-start<500) delay(1);
}

static volatile uint32_t touchStartAttempts=0;
static uint32_t touchLastAttemptMs=0;
// Reset the GSL1680 and load its panel firmware. Wire must already be started.
static bool p4TouchStart() {
  touchStartAttempts++; touchLastAttemptMs=millis();
  digitalWrite(TOUCH_RESET,LOW); delay(20); digitalWrite(TOUCH_RESET,HIGH); delay(50);
  Wire.beginTransmission(0x40);
  touchProbeResult=Wire.endTransmission();
  const bool present=touchProbeResult==0;
  Serial.printf("GSL1680 I2C address 0x40: %s (attempt %lu)\n",present?"ACK":"no response",(unsigned long)touchStartAttempts);
  if(!present) return false;
  touchTestStage=3;
  touchReady=touch.begin(GSL_PANEL_FIRMWARE,sizeof(GSL_PANEL_FIRMWARE)/sizeof(GSL_PANEL_FIRMWARE[0]));
  if(touchReady) touchTestStage=4;
  Serial.printf("GSL1680 panel firmware: %s (stage %d, I2C %d)\n",touchReady?"running":"failed",touch.failureStage,touch.lastI2cError);
  return touchReady;
}
// Called from the display task: keep retrying a failed touch start, slowly,
// because each attempt blocks the UI for the length of the upload.
static void p4TouchRetryTick() {
  if(touchReady||touchTestStage<2||millis()-touchLastAttemptMs<10000)return;
  p4TouchStart();
}

// Boot screen until the dashboard starts: the AntLink logo, white on the
// dashboard's navy, from hardware rectangle fills (p4_boot_logo.h).
static void p4DrawBootLogo() {
  constexpr uint16_t navy=(0x08>>3)<<11|(0x13>>2)<<5|(0x1e>>3), white=(0xf0>>3)<<11|(0xf6>>2)<<5|(0xfb>>3);
  rectangle(0,0,1023,599,navy);
  const uint16_t x0=(1024-P4_BOOT_LOGO_W)/2, y0=(600-P4_BOOT_LOGO_H)/2;
  for(uint16_t i=0;i<P4_BOOT_LOGO_RECTS;i++){
    const uint16_t *r=P4_BOOT_LOGO[i];
    rectangle(x0+r[0],y0+r[1],x0+r[0]+r[2]-1,y0+r[1]+r[3]-1,white);
  }
}
static void p4DisplayTestBegin() {
  lcdReady=lcdBegin();
  if(lcdReady) {
    Serial.println("LT7381 register check passed; drawing the AntLink logo");
    p4DrawBootLogo();
  } else Serial.println("LT7381 not detected; display may be disconnected");
  // Rewired scanner polls touch and reserves GPIO23 for ABS TX.
#if !T1N_REWIRED_AUDIO
  pinMode(TOUCH_INT,INPUT);
#endif
  pinMode(TOUCH_RESET,OUTPUT);
  touchTestStage=1;
  if(Wire.begin(TOUCH_SDA,TOUCH_SCL,50000)) {
    touchTestStage=2;
    // The panel firmware upload (about 1,800 I2C writes) has been seen to fail
    // part-way on some boots; retry here, then from the display task.
    for(int i=0;i<3&&!touchReady;i++)p4TouchStart();
  } else Serial.println("Touch I2C failed to start");
}

static void p4DisplayTestTick() {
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

}
