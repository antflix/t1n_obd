#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "drive_log_sequence.h"

int main(){
  using namespace drive_log;
  const auto empty=[](uint32_t){return false;};
  assert(nextAvailable(0,0,empty)==1);
  assert(nextAvailable(0,41,empty)==42);
  assert(nextAvailable(UINT32_MAX,41,empty)==42);
  assert(nextAvailable(3,99999,empty)==4);
  assert(nextAvailable(0,99999,[](uint32_t i){return i<=3;})==4);
  assert(nextAvailable(99998,99999,[](uint32_t i){return i==99999||i==1;})==2);
  uint32_t checks=0;
  assert(!nextAvailable(99999,99999,[&](uint32_t i){
    assert(i>0&&i<=MaxSequence);checks++;return true;
  }));
  assert(checks==MaxNameProbes);
  puts("Drive log sequence: initial cursor, wrap, collisions, corrupt cursor and bounded failure PASS");
}
