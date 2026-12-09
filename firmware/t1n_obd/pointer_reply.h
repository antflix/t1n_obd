#pragma once
#include <stddef.h>
#include <stdint.h>
enum class PointerReply { Accepted, Rejected, Uncertain };
inline PointerReply classifyPointerReply(const uint8_t* p, size_t n, uint8_t service, uint8_t expected) {
  // 73 23 was observed on this vehicle when 31 23 02 moved the needles.
  if (n >= 2 && p[1] == 0x23 && (p[0] == expected || (service == 0x31 && p[0] == 0x73))) return PointerReply::Accepted;
  if (n >= 3 && p[0] == 0x7f && p[1] == service && p[2] != 0x78) return PointerReply::Rejected;
  return PointerReply::Uncertain;
}
