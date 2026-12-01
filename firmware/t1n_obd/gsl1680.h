#pragma once
#include <Arduino.h>
#include <Wire.h>

// The firmware words are specific to the touch sensor's electrode layout.
// Supply the array from the ER-TFT050B1-1-5517 manufacturer example.
struct GslFirmwareWord { uint8_t reg; uint32_t value; };
struct GslTouch { uint8_t id; uint16_t x, y; };

class Gsl1680 {
 public:
  explicit Gsl1680(TwoWire &bus): bus_(bus) {}
  int failureStage=0;
  int lastI2cError=0;
  uint32_t readyValue=0;
  bool begin(const GslFirmwareWord *firmware, size_t count) {
    if (!firmware || !count) return false;
    const uint8_t zero=0, hold=0x88, reset=0x04, clearTouches=0x03;
    const uint8_t clear[4]={0,0,0,0};
    failureStage=1; if(!write(0xe0,&hold,1)) return false; delay(1);
    failureStage=2; if(!write(0x80,&clearTouches,1)) return false; delay(1);
    failureStage=3; if(!write(0xe4,&reset,1)) return false; delay(1);
    failureStage=4; if(!write(0xe0,&zero,1)) return false; delay(1);
    failureStage=5; if(!write(0xe0,&hold,1)) return false; delay(1);
    failureStage=6; if(!write(0xe4,&reset,1)) return false; delay(1);
    failureStage=7; if(!write(0xbc,clear,4)) return false; delay(1);
    for(size_t i=0;i<count;++i) {
      uint32_t value=firmware[i].value;
      uint8_t bytes[4]={(uint8_t)value,(uint8_t)(value>>8),(uint8_t)(value>>16),(uint8_t)(value>>24)};
      failureStage=1000+i; if(!write(firmware[i].reg,bytes,4)) return false;
    }
    failureStage=8; if(!write(0xe0,&zero,1)) return false;
    delay(80);
    uint8_t ready[4]={0,0,0,0};
    failureStage=9; if(!read(0xb0,ready,4)) return false;
    readyValue=(uint32_t)ready[0]|((uint32_t)ready[1]<<8)|((uint32_t)ready[2]<<16)|((uint32_t)ready[3]<<24);
    failureStage=10;
    if(readyValue!=0x5a5a5a5a) return false;
    failureStage=0; return true;
  }
  bool readTouch(GslTouch *points, size_t capacity, uint8_t &count) {
    uint8_t raw[24]; count=0;
    if(!points || !read(0x80,raw,sizeof(raw))) return false;
    if(raw[0]>5) return false;
    count=min((size_t)raw[0],capacity);
    for(uint8_t i=0;i<count;++i) {
      const uint8_t *p=raw+4+4*i;
      points[i].x=(uint16_t)p[0]|((uint16_t)(p[1]&0x0f)<<8);
      points[i].y=(uint16_t)p[2]|((uint16_t)(p[3]&0x0f)<<8);
      points[i].id=p[3]>>4;
    }
    return true;
  }
 private:
  bool write(uint8_t reg,const uint8_t *data,size_t len) {
    bus_.beginTransmission(0x40); bus_.write(reg); bus_.write(data,len);
    lastI2cError=bus_.endTransmission();
    return lastI2cError==0;
  }
  bool read(uint8_t reg,uint8_t *data,size_t len) {
    bus_.beginTransmission(0x40); bus_.write(reg);
    if(bus_.endTransmission()!=0 || bus_.requestFrom((uint8_t)0x40,(uint8_t)len)!=(int)len) return false;
    for(size_t i=0;i<len;++i) data[i]=bus_.read();
    return true;
  }
  TwoWire &bus_;
};
