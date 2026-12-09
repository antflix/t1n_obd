#pragma once
#include <stdint.h>
#include <stddef.h>
#include <initializer_list>
#include "audible_alerts.h"
namespace audible {
// Waveshare ESP32-P4-WIFI6, NOT WIFI6-DB, Touch-LCD or DEV-KIT.
// Official 12_I2SCodec/main/example_config.h, linked in docs/audible-alerts.md.
constexpr int CodecSda=7,CodecScl=8,Mclk=13,Bclk=12,Ws=10,Dout=9,Din=11,Pa=53;
constexpr uint8_t CodecAddress=0x18;
enum class HardwareStatus:uint8_t {PinConflict,RevisionUnverified,DriverOff,Ready,Failed};
struct PinUse {int pin;const char *owner;};
struct HardwareCheck {HardwareStatus status;int pin;const char *owner;};
inline HardwareCheck checkHardware(const PinUse *uses,size_t n,bool revisionVerified){
 for(size_t i=0;i<n;i++)for(int audio:{CodecSda,CodecScl,Mclk,Bclk,Ws,Dout,Din,Pa})
  if(uses[i].pin==audio)return {HardwareStatus::PinConflict,audio,uses[i].owner};
 return {revisionVerified?HardwareStatus::DriverOff:HardwareStatus::RevisionUnverified,-1,nullptr};
}
// Narrow future backend boundary. Implement with the official es8311/esp_codec_dev
// and IDF I2S after the pin/revision blocker is resolved. Only a dedicated audio
// worker may call this interface: no caller holds a display/I2C/snapshot lock.
// write() MUST return immediately (IDF timeout 0), support short writes/Busy,
// and stop() MUST flush queued PCM before the next priority begins.
enum class Write:uint8_t {Ok,Busy,Failed};
struct AudioAdapter {
 virtual ~AudioAdapter()=default;
 virtual bool ready()const=0;
 virtual Write write(const int16_t *mono,size_t count,size_t &accepted)=0;
 virtual void stop()=0;
};
struct DisabledAdapter final:AudioAdapter {
 bool ready()const override{return false;}
 Write write(const int16_t*,size_t,size_t &accepted)override{accepted=0;return Write::Failed;}
 void stop()override{} // No GPIO, I2C, I2S, amplifier enable, probes or PCM at boot.
};
// Bounded worker-side renderer, 5 ms per step at 16 kHz / mono / signed 16 bit.
// It is compiled for host fixtures; this blocked board starts no audio worker.
struct TonePlayer {
 static constexpr size_t Chunk=80;
 int16_t pcm[Chunk]{};uint32_t serial=0,position=0,phase=0;size_t pending=0,offset=0;bool failed=false;
 void step(const Voice &v,AudioAdapter &output){
  if(v.serial!=serial){output.stop();serial=v.serial;position=phase=0;pending=offset=0;}
  if(failed||!output.ready()||v.priority==Priority::None)return;
  if(position>=v.durationMs*16&&!pending){output.stop();return;}
  if(!pending){
   for(size_t i=0;i<Chunk;i++,position++){
    uint32_t ms=position/16;bool gate=true;uint32_t hz=660;
    if(v.tone==Tone::Critical){const uint32_t sweep=ms%1200;hz=680+(sweep<600?sweep:1200-sweep);}
    else ms%=1000;
    if(v.tone==Tone::Double){gate=ms<120||(ms>=220&&ms<340);hz=880;}
    else if(v.tone==Tone::Low){gate=ms<300;hz=440;}
    else if(v.tone==Tone::Chime){hz=ms<150?660:880;gate=ms<350;}
    phase+=hz;phase%=16000;
    ms=position/16;
    uint32_t end=v.durationMs;uint32_t ramp=ms<5?ms:ms+5>end?(end>ms?end-ms:0):5;
    int amplitude=32767*v.volume/100*ramp/5;
    pcm[i]=gate&&ms<end?(phase<8000?amplitude:-amplitude):0;
   }pending=Chunk;offset=0;
  }
  size_t accepted=0;const Write result=output.write(pcm+offset,pending,accepted);
  if(result==Write::Failed||accepted>pending){failed=true;output.stop();pending=0;return;}
  offset+=accepted;pending-=accepted;
 }
};
}
