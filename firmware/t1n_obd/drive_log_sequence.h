#pragma once
#include <stdint.h>

namespace drive_log {
constexpr uint32_t MaxSequence=99999;
constexpr uint32_t MaxNameProbes=128;

// A saved cursor is the last successful writer, even when the 5-digit
// sequence has wrapped. A directory scan is only an initial fallback.
template<class Exists>
uint32_t nextAvailable(uint32_t saved,uint32_t scanned,Exists exists){
  uint32_t seq=saved&&saved<=MaxSequence?saved:(scanned<=MaxSequence?scanned:0);
  for(uint32_t attempt=0;attempt<MaxNameProbes;attempt++){
    seq=seq==MaxSequence?1:seq+1;
    if(!exists(seq))return seq;
  }
  // Bounded failure: do not overwrite a file if lookup found no free name.
  return 0;
}
}
