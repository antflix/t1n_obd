#pragma once
#include "audible_board.h"
namespace audible {
struct PlaybackFrame {Voice voice{};uint32_t startedMs=0;};
// Audio worker only. A finite wall-clock lease also silences audio when the
// diagnostic task stalls. Busy writes cannot extend a voice or replay it later.
struct BoundedPlayback {
 TonePlayer player;
 bool active=false;
 void step(const PlaybackFrame &frame,uint32_t now,AudioAdapter &output){
  const auto &voice=frame.voice;
  if(voice.priority==Priority::None||!voice.durationMs||voice.durationMs>AlertMs||
     voice.volume>MaxVolume||
     (uint32_t)(now-frame.startedMs)>=voice.durationMs||!output.ready()){
   if(active){output.stop();player.pending=player.offset=0;active=false;}
   return;
  }
  active=true;player.step(voice,output);
 }
};
}
