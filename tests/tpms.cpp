// Bluetooth tire sensor decoding, checked against packets captured from the
// van's rear-right sensor and the readings the maker's app showed for them.
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "tpms.h"
using namespace tpms;

static size_t hex(const char *s, uint8_t *out) {
  size_t n = 0;
  for (; s[0] && s[1]; s += 2) { unsigned v; sscanf(s, "%2x", &v); out[n++] = uint8_t(v); }
  return n;
}
static bool near(float a, float b, float tol) { return fabsf(a - b) <= tol; }

int main() {
  uint8_t p[96];
  Reading r{};
  {  // 39.7 psi, 20 C, 2.96 V (app 17:41:25)
    const size_t n = hex("0201060303b0fb12ffac00ae574b021500ff060ab2ff020075aa", p);
    assert(parse(p, n, r));
    const uint8_t addr[6] = {0xAA, 0x75, 0x00, 0x02, 0xFF, 0xB2};
    assert(!memcmp(r.addr, addr, 6));
    assert(r.pressure && near(r.psi, 39.7f, 0.05f) && near(r.tempC, 20, 0.01f) && near(r.volts, 2.96f, 0.005f));
    assert(near(adjusted(r.psi, r.tempC), 39.7f, 0.05f));
  }
  {  // 40.6 psi at 19 C, 2.95 V; the app adjusts it to 40.8
    const size_t n = hex("0201060303b0fb12ffac00ad594a021500ff060ab2ff020075aa", p);
    assert(parse(p, n, r));
    assert(near(r.psi, 40.6f, 0.05f) && near(r.tempC, 19, 0.01f) && near(r.volts, 2.95f, 0.005f));
    assert(near(adjusted(r.psi, r.tempC), 40.8f, 0.05f));
    assert(near(adjusted(35.1f, 19), 35.3f, 0.05f));
  }
  {  // Sensor off the valve: no pressure
    const size_t n = hex("0201060303b0fb12ffac00ae004b011500ff040ab2ff020075aa", p);
    assert(parse(p, n, r));
    assert(!r.pressure && r.psi == 0 && r.status == 1);
  }
  {  // Steady packets from parked sensors carry status 00 and a real pressure
    size_t n = hex("0201060303b0fb12ffac00a85a47001500ff030ab2ff020079f0", p);
    assert(parse(p, n, r) && r.pressure && r.status == 0 && r.addr[0] == 0xF0 && near(r.psi, 41.1f, 0.05f) && near(r.tempC, 14, 0.01f));
    n = hex("0201060303b0fb12ffac00a95146001500ff030ab2ff02007bfb", p);
    assert(parse(p, n, r) && r.addr[0] == 0xFB && near(r.psi, 37.0f, 0.05f) && near(r.volts, 2.91f, 0.005f));
  }
  {  // Falling pressure while air is let out: status 01, pressure still real
    const size_t n = hex("0201060303b0fb12ffac00ae524b011500ff040ab2ff020075aa", p);
    assert(parse(p, n, r) && r.pressure && r.status == 1 && near(r.psi, 37.4f, 0.05f));
  }
  {  // Payload with an older copy appended first: the last block wins
    const size_t n = hex("0201060303b0fb12ffac00ae004b011500ff040ab2ff020075aa0201060303b0fb12ffac00ae574b021500ff060ab2ff020075aa", p);
    assert(parse(p, n, r) && r.pressure && near(r.psi, 39.7f, 0.05f));
  }
  {  // Other devices are ignored: Apple, Victron, truncated
    size_t n = hex("07ff4c0012020002", p); assert(!parse(p, n, r));
    n = hex("1effe1020281662218a081960053dc9c265a5e3872fcdaa11df597178132a6", p); assert(!parse(p, n, r));
    n = hex("0201060303b0fb12ffac00ae57", p); assert(!parse(p, n, r));
  }
  {  // IDs as people type them
    uint8_t id[6];
    assert(parseId("AA:75:00", id) == 3 && id[0] == 0xAA && id[1] == 0x75 && id[2] == 0);
    assert(parseId("aa7500", id) == 3);
    assert(parseId(" fb-7b-00 ", id) == 3 && id[0] == 0xFB);
    assert(parseId("AA:75:00:02:FF:B2", id) == 6);
    assert(parseId("AA:7", id) == 0 && parseId("A:75", id) == 0 && parseId("GG", id) == 0 && parseId("AA750002FFB2C3", id) == 0);
    assert(parseId("", id) == 0);
    const uint8_t addr[6] = {0xAA, 0x75, 0x00, 0x02, 0xFF, 0xB2};
    parseId("AA:75:00", id); assert(matches(id, 3, addr));
    parseId("AA:75:01", id); assert(!matches(id, 3, addr));
    char text[20]; formatId(addr, 3, text, sizeof(text)); assert(!strcmp(text, "AA:75:00"));
    formatId(addr, 6, text, sizeof(text)); assert(!strcmp(text, "AA:75:00:02:FF:B2"));
  }
  {  // Axle comparison with the default 6 psi difference
    AlertSettings a;
    const float adj[4] = {40.0f, 36.5f, 40.0f, NAN};
    const bool flat[4] = {false, false, false, false};
    Level l[4]; levels(adj, flat, a, nullptr, l);
    assert(l[0] == Ok && l[1] == Watch && l[2] == Ok && l[3] == Unknown);
    const float adj2[4] = {40.0f, 33.0f, 0.0f, 40.0f};
    const bool flat2[4] = {false, false, true, false};
    levels(adj2, flat2, a, nullptr, l);
    assert(l[1] == Low && l[2] == Low && l[3] == Ok);
    char why[80];
    lowReason(1, adj2, flat2, a, why, sizeof(why)); assert(!strcmp(why, "Front right tire 33.0 psi, 7.0 below front left"));
    lowReason(2, adj2, flat2, a, why, sizeof(why)); assert(!strcmp(why, "Rear left tire reads 0 psi"));
  }
  {  // Minimums per axle, a tighter difference, and hysteresis on the way back up
    AlertSettings a; a.frontMin = 40; a.rearMin = 50; a.diff = 4;
    assert(validSettings(a));
    const float adj[4] = {41.0f, 41.5f, 49.5f, 52.0f};
    const bool flat[4] = {};
    Level l[4]; levels(adj, flat, a, nullptr, l);
    assert(l[0] == Ok && l[1] == Ok && l[2] == Low && l[3] == Ok);
    char why[80]; lowReason(2, adj, flat, a, why, sizeof(why)); assert(!strcmp(why, "Rear left tire 49.5 psi, under the 50 psi minimum"));
    const bool was[4] = {false, false, true, false};
    const float up[4] = {41.0f, 41.5f, 50.5f, 52.0f};
    levels(up, flat, a, was, l); assert(l[2] == Low);   // within 1 psi of the minimum: still low
    const float upMore[4] = {41.0f, 41.5f, 51.2f, 52.0f};
    levels(upMore, flat, a, was, l); assert(l[2] == Ok);
    const float gap[4] = {44.0f, 40.0f, 51.2f, 52.0f};  // exactly the 4 psi difference
    levels(gap, flat, a, nullptr, l); assert(l[1] == Low);
    a.diff = 1; assert(!validSettings(a)); a.diff = 6; a.rearMin = -1; assert(!validSettings(a));
    assert(trendOf(1) == Falling && trendOf(2) == Rising && trendOf(0) == Steady);
  }
  puts("BLE tire sensors: decoding, IDs, axle comparison, minimums and alert hysteresis PASS");
}
