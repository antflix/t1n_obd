#include <assert.h>
#include "p4_saved_trend.h"
using namespace p4_saved_trend;
int main() {
  // Sparse and irregular change records: actual UTC placement, not index.
  const uint32_t now=2100000000;
  const Plot plot{now-100, now, -20, 20, 101, 101};
  HistoryRecord r{1,now-100,1,-10,10,0,1,0};
  Mark m{};
  assert(project(plot,r,m) && m.x==0 && m.top==25 && m.middle==50 && m.bottom==75);
  r.epoch=now-90;
  assert(project(plot,r,m) && m.x==10);
  r.epoch=now-2;
  assert(project(plot,r,m) && m.x==98);
  r.epoch=now; r.minimum=-200; r.maximum=200;
  assert(project(plot,r,m) && m.x==100 && m.top==0 && m.bottom==100);
  r.epoch=now+1;
  assert(!project(plot,r,m));
  r.epoch=now-101;
  assert(!project(plot,r,m));
  r.epoch=now; r.average=NAN;
  assert(!project(plot,r,m));
  r.average=201;
  assert(!project(plot,r,m));
  r.average=0;
  assert(!project({now,now,-20,20,101,101},r,m));
  assert(!project({now-1,now,0,0,101,101},r,m));
  assert(!project({now-1,now,-20,20,1,101},r,m));
  assert(project({1609459200UL,4102444799UL,-20,20,1024,400},r,m) && m.x==201);
}
