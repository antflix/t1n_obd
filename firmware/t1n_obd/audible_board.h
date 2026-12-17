#pragma once
#include <stdint.h>
#include <stddef.h>
#include <initializer_list>
#include <math.h>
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
// Alert tones, synthesized at 16 kHz. Sine notes with a short fade-in and a
// smooth decay, so nothing clicks or buzzes on the small speaker; the notes
// sit at 0.8-1.6 kHz, where a small speaker is loudest. A pattern repeats
// every cycle ms. The critical siren sweeps continuously.
constexpr uint32_t SampleRate=16000;
struct Note {uint16_t startMs,hz;uint16_t attackMs,holdMs;float decayMs,gain;};
struct Pattern {const Note *notes;uint8_t count;uint16_t cycleMs;};
// Chime: a two-note doorbell. Double beep: two short beeps. Soft pulse: a
// gentle swell on a fifth. Rising notes: three quick notes going up.
static constexpr Note ChimeNotes[]={{0,1319,4,0,450,.85f},{0,2638,4,0,140,.15f},{300,1047,4,0,650,.9f},{300,2094,4,0,180,.15f}};
static constexpr Note DoubleNotes[]={{0,1175,6,90,20,1},{170,1175,6,90,20,1}};
static constexpr Note PulseNotes[]={{0,784,180,160,220,.55f},{0,1175,180,160,220,.45f}};
static constexpr Note RisingNotes[]={{0,1047,4,0,260,.9f},{130,1319,4,0,260,.9f},{260,1568,4,0,450,.95f}};
static constexpr Pattern Patterns[]={{ChimeNotes,4,2000},{DoubleNotes,2,1200},{PulseNotes,2,1400},{RisingNotes,3,1800}};
static_assert(sizeof(Patterns)/sizeof(*Patterns)==(size_t)Tone::Count,"A pattern for every tone");
inline float sineQ32(uint32_t phase){
 // 256-step table with linear interpolation; built once.
 static float table[257];static bool ready=false;
 if(!ready){for(int i=0;i<=256;i++)table[i]=sinf(6.28318531f*i/256.0f);ready=true;}
 const uint32_t i=phase>>24;const float f=(phase&0xFFFFFF)/16777216.0f;
 return table[i]+(table[i+1]-table[i])*f;
}
inline uint32_t phaseStep(float hz){return uint32_t(hz*4294967296.0/SampleRate);}
// One sample, -1..1, of a pattern tone at sample n since the voice started.
inline float patternSample(Tone tone,uint32_t n){
 const Pattern &p=Patterns[(uint8_t)tone<(uint8_t)Tone::Count?(uint8_t)tone:0];
 const uint32_t cycle=uint32_t(p.cycleMs)*(SampleRate/1000);
 const uint32_t at=n%cycle;
 float sum=0;
 for(uint8_t k=0;k<p.count;k++){
  const Note &note=p.notes[k];const uint32_t start=uint32_t(note.startMs)*(SampleRate/1000);
  if(at<start)continue;
  const uint32_t d=at-start;const float ms=d*(1000.0f/SampleRate);
  float env;
  if(ms<note.attackMs)env=note.attackMs<20?ms/note.attackMs:0.5f-0.5f*cosf(3.14159265f*ms/note.attackMs);
  else if(ms<note.attackMs+note.holdMs)env=1;
  else env=expf(-(ms-note.attackMs-note.holdMs)/note.decayMs);
  if(env<0.002f)continue;
  sum+=note.gain*env*sineQ32(d*phaseStep(note.hz));
 }
 // Soft limit overlapping notes: unchanged below 0.7, then a smooth knee to 1.
 const float a=fabsf(sum);if(a<=0.7f)return sum;
 const float y=0.7f+0.3f*tanhf((a-0.7f)/0.3f);return sum<0?-y:y;
}
// Critical siren: a 700-1400 Hz sweep up and back every 1.2 s, with a little
// third harmonic so it cuts through road noise. phase carries between samples.
inline float sirenSample(uint32_t n,uint32_t &phase){
 const uint32_t ms=(n/(SampleRate/1000))%1200;
 const float hz=700.0f+700.0f*(ms<600?ms/600.0f:(1200-ms)/600.0f);
 phase+=phaseStep(hz);
 return 0.8f*sineQ32(phase)+0.2f*sineQ32(phase*3);
}
// Bounded worker-side renderer, 5 ms per step at 16 kHz / mono / signed 16 bit.
struct TonePlayer {
 static constexpr size_t Chunk=80;
 int16_t pcm[Chunk]{};uint32_t serial=0,position=0,phase=0;size_t pending=0,offset=0;bool failed=false;
 // Peak level at full volume, leaving headroom so the amplifier never clips.
 static constexpr float Peak=0.85f*32767;
 static int16_t render(const Voice &v,uint32_t n,uint32_t &phase){
  const float x=v.tone==Tone::Critical?sirenSample(n,phase):patternSample(v.tone,n);
  // 20 ms fade at the very start and end of the voice.
  const uint32_t end=v.durationMs*(SampleRate/1000),fade=20*(SampleRate/1000);
  float g=1;if(n<fade)g=float(n)/fade;if(n+fade>end)g=n<end?float(end-n)/fade:0;
  return int16_t(x*g*Peak*v.volume/100);
 }
 void step(const Voice &v,AudioAdapter &output){
  if(v.serial!=serial){output.stop();serial=v.serial;position=phase=0;pending=offset=0;}
  if(failed||!output.ready()||v.priority==Priority::None)return;
  if(position>=v.durationMs*(SampleRate/1000)&&!pending){output.stop();return;}
  if(!pending){
   for(size_t i=0;i<Chunk;i++,position++)pcm[i]=render(v,position,phase);
   pending=Chunk;offset=0;
  }
  size_t accepted=0;const Write result=output.write(pcm+offset,pending,accepted);
  if(result==Write::Failed||accepted>pending){failed=true;output.stop();pending=0;return;}
  offset+=accepted;pending-=accepted;
 }
};
}
