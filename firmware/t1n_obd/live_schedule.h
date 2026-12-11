#pragma once
#include <stdint.h>
// Engine live-group order. Every other request reads group 0x10 (RPM, speed,
// boost, coolant, intake, accelerator), so the gauges refresh about once a
// second. The other requests cycle a weighted list: rail pressure (0x12) just
// before the targets (0x30) so actual and target are close in time, and fuel
// (0x28) as often, for MPG. The slow groups (0x13, 0x18, 0x20, 0x22) come
// around every 32 requests. A disabled group is skipped.
static constexpr uint8_t LIVE_FAST_GROUP=0x10;
static constexpr uint8_t LIVE_OTHER_ORDER[]={0x12,0x30,0x28,0x13, 0x12,0x30,0x28,0x18,
                                             0x12,0x30,0x28,0x20, 0x12,0x30,0x28,0x22};
static constexpr unsigned LIVE_OTHER_COUNT=sizeof(LIVE_OTHER_ORDER)/sizeof(*LIVE_OTHER_ORDER);
// slot advances by one per request. Returns 0 when no group is enabled.
template <typename Enabled> inline uint8_t liveScheduleNext(uint32_t &slot,Enabled enabled) {
  for(unsigned tries=0;tries<2*LIVE_OTHER_COUNT+2;tries++){
    const uint32_t s=slot++;
    const uint8_t id=(s&1u)==0?LIVE_FAST_GROUP:LIVE_OTHER_ORDER[(s>>1)%LIVE_OTHER_COUNT];
    if(enabled(id))return id;
  }
  return 0;
}
