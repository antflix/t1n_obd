#include <cassert>
#include <initializer_list>
#include <cstdio>
#include "audible_playback.h"
using namespace audible;
struct Fake final : AudioAdapter {
 size_t samples=0; int loudness=0, stops=0; bool ready() const override {return true;}
 Write write(const int16_t* data,size_t n,size_t& accepted) override {
  for(size_t i=0;i<n;++i) if(abs(data[i])>loudness) loudness=abs(data[i]);
  accepted=n;samples+=n;return Write::Ok;
 }
 void stop() override {++stops;}
};
int main(){
 Settings settings;settings.volume=100;uint8_t store[SettingsBytes];Settings loaded;
 assert(encode(settings,store,sizeof store)&&decode(store,sizeof store,loaded)&&loaded.volume==100);
 settings.volume=101;assert(!validSettings(settings));settings.volume=100;
 Episode episodes[EpisodeCount]={};Scheduler scheduler;
 scheduler.tick(episodes,settings,0,true);
 assert(scheduler.preview(episodes,settings,10,true));
 scheduler.tick(episodes,settings,11,true);
 assert(scheduler.voice.priority==Priority::Preview&&scheduler.voice.durationMs==15000&&scheduler.voice.volume==100);
 settings.enabled=true;
 episodes[0]={"hot",1,true,false,true};scheduler.tick(episodes,settings,20,true);
 assert(scheduler.voice.priority==Priority::Critical&&scheduler.voice.durationMs==15000&&scheduler.voice.volume==100);
 for(auto tone:{Tone::Critical,Tone::Chime,Tone::Double,Tone::Low}){
  Fake hardware;BoundedPlayback playback;
  PlaybackFrame frame{{1,Priority::Critical,tone,100,15000},20};
  for(uint32_t elapsed=0;elapsed<15000;elapsed+=5){
   if(elapsed%1000==0)hardware.loudness=0;
   playback.step(frame,20+elapsed,hardware);
   if(elapsed%1000==500)assert(hardware.loudness==32767);
  }
  assert(hardware.samples==240000);
  playback.step(frame,15020,hardware);
  assert(!playback.active&&hardware.stops==2&&hardware.samples==240000);
 }
 scheduler.tick(episodes,settings,15020,true);assert(scheduler.voice.priority==Priority::None);
 episodes[0]={};episodes[3]={"custom1",1,true,false,true};scheduler.tick(episodes,settings,15021,true);
 assert(scheduler.voice.priority==Priority::Custom&&scheduler.voice.durationMs==15000);
 puts("15 s critical/custom/preview; periodic PCM throughout; 100% save and playback; critical priority");
}
