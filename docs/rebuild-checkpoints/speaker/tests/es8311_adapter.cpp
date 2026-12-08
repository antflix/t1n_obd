#include "fake_hal.h"
#include "audible_es8311.h"
#include "audible_playback.h"
#include <cstdio>
using namespace audible;
int main(){
 fake::reset();std::map<std::string,int> beginCalls;
 {
  Es8311Adapter output;assert(output.begin()&&output.ready());
  assert(!fake::amp&&!fake::writes&&!fake::channels&&fake::bus&&fake::allocations==1);
  // These clock/format/volume values come from the actual upstream driver.
  assert(fake::registers[0x01]==0x3f&&fake::registers[0x02]==0&&fake::registers[0x08]==0xff);
  assert(fake::registers[0x09]==12&&fake::registers[0x0a]==12&&fake::registers[0x32]==255);
  beginCalls=fake::calls;output.shutdown();fake::clean();
 }
 unsigned injected=0;
 for(const auto &entry:beginCalls)for(int call=1;call<=entry.second;call++){
  if(entry.first=="amp-high"||!entry.second)continue;
  fake::reset();fake::failOn[entry.first]=call;
  {Es8311Adapter output;assert(!output.begin()&&!output.ready()&&output.error()!=ESP_OK);fake::clean();}
  injected++;
 }
 fake::reset();fake::partialInit=true;fake::failOn["bus-init"]=1;
 {Es8311Adapter output;assert(!output.begin());fake::clean();}
 fake::reset();fake::externalBus=true;
 {Es8311Adapter output;assert(!output.begin()&&fake::calls["bus-init"]==0&&fake::calls["bus-deinit"]==0);}
 fake::externalBus=false;fake::clean();
 fake::reset();fake::shortRead=true;
 {Es8311Adapter output;assert(!output.begin());fake::clean();}
 fake::reset();
 {
  Es8311Adapter output;assert(output.begin());const auto codecCalls=fake::calls["codec-write"]+fake::calls["codec-read"];
  BoundedPlayback playback;PlaybackFrame frame{{1,Priority::Preview,Tone::Double,5,180},100};
  fake::writeMode=1;playback.step(frame,100,output);assert(!fake::amp&&playback.player.pending==80);
  fake::writeMode=2;for(uint32_t now=105;now<170;now+=5)playback.step(frame,now,output);
  assert(fake::amp==1&&fake::writes>0&&fake::maxAmplitude<=1638);
  fake::writeMode=3;playback.step(frame,170,output);assert(output.ready());
  const int deletes=fake::calls["tx-delete"];
  frame={{2,Priority::Critical,Tone::Critical,10,900},175};playback.step(frame,175,output);
  assert(fake::calls["tx-delete"]==deletes+1&&fake::channels==1);
  // Mute/ack/critical replacement uses serial changes; None erases pending DMA.
  frame.voice={3,Priority::None,Tone::Chime,0,0};playback.step(frame,180,output);
  assert(!fake::amp&&!fake::channels&&!playback.player.pending);
  frame={{4,Priority::Preview,Tone::Double,5,180},200};playback.step(frame,200,output);
  // Diagnostic scheduler stops updating: worker expires the wall-clock lease.
  playback.step(frame,380,output);assert(!fake::amp&&!fake::channels);
  int writes=fake::writes;playback.step(frame,500,output);assert(fake::writes==writes);
  // Wrap-safe expiry and never allow a delayed old preview to start.
  frame={{5,Priority::Preview,Tone::Double,5,180},0xffffff80};playback.step(frame,70,output);
  assert(fake::writes==writes&&!fake::amp);
  assert(fake::calls["codec-write"]+fake::calls["codec-read"]==codecCalls);
  output.shutdown();fake::clean();
 }
 for(const char *operation:{"tx-new","tx-config","tx-enable","pcm-write","amp-high"}){
  fake::reset();Es8311Adapter output;assert(output.begin());
  fake::failOn[operation]=fake::calls[operation]+1;
  int16_t pcm[80]{};size_t accepted=99;assert(output.write(pcm,80,accepted)==Write::Failed);
  assert(!output.ready()&&!accepted);fake::clean();
 }
 fake::reset();
 {Es8311Adapter output;assert(output.begin());fake::writeMode=4;int16_t pcm[80]{};size_t n;assert(output.write(pcm,80,n)==Write::Failed);fake::clean();}
 for(const char *operation:{"tx-disable","tx-delete","bus-deinit"}){
  fake::reset();Es8311Adapter output;assert(output.begin());int16_t pcm[80]{};size_t n;assert(output.write(pcm,80,n)==Write::Ok);
  fake::failOn[operation]=fake::calls[operation]+1;output.shutdown();assert(output.cleanupFailure()!=ESP_OK);fake::clean();
 }
 // Persistent release errors are reported, bounded, and retain ownership so
 // subsequent explicit shutdown can release it; no silent leaked ready status.
 for(const char *operation:{"tx-disable","tx-delete","bus-deinit"}){
  fake::reset();Es8311Adapter output;assert(output.begin());int16_t pcm[80]{};size_t n;assert(output.write(pcm,80,n)==Write::Ok);
  fake::failOn[operation]=-1;output.shutdown();assert(!output.ready()&&!fake::amp&&output.cleanupFailure()!=ESP_OK);
  fake::failOn.clear();output.shutdown();fake::clean();
 }
 printf("actual ES8311 C + production adapter: %u init fault sites, HAL1 isolation, TX-only exact pins, partial init/read, resource ownership/cleanup errors, zero-timeout/Busy/short/partial writes, DMA preemption, mute/lease/wrap, no runtime codec writes PASS\n",injected);
}
