#pragma once
#include "abs_off_qualification.h"
// Only compiled into the explicitly selected pump-pulse research profile.
namespace abs_pulse {
static constexpr uint8_t kOn[]={0x31,0x23,0,0xff,0x22,0xff,0x22,0,0,0xff,0x22,0xff,0x22};
static constexpr uint32_t kOffDueMs=2000;
static constexpr uint8_t On=abs_off::Count,During=abs_off::Count+1,Count=abs_off::Count+2;
}
