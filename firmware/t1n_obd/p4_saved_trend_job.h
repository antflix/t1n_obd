// Staged main-loop adapter. Include after 36_history.ino.
// This class is not shared between tasks. A mailbox must copy its view before
// LVGL consumes it; callers must compare its generation with current selection.
#pragma once
struct P4SavedTrendJob {
  enum class State : uint8_t { None, Reading, Empty, Ready, Unavailable,
                                ClockRequired, Busy, Failed, Invalid };
  enum class Range : uint8_t { Hour, Day, Week, Month, All };
  struct Point { uint32_t epoch; float minimum, average, maximum; };
  struct View {
    uint32_t generation=0, start=0, end=0;
    uint16_t count=0;
    State state=State::None;
    bool truncated=false;
  };
  View view{};
  Point points[HISTORY_QUERY_LIMIT];
  static constexpr auto owner=HistoryQuery::Owner::Handheld;
  const char *id=nullptr, *range=nullptr;
  uint32_t started=0;
  // Match the existing LVGL metric order to keys already used by forEachSensor.
  bool start(uint32_t generation,uint8_t metric,Range window,uint32_t tick){
    static const char *const keys[]={"coolant","oilTemp","battery","rail",
      "boost","lowFuel","railTarget","boostTarget","intake","fuelTemp","egtPre",
      "egtPost","load","egr","boostDuty","fuelQty","rpm","speed",
      "","","fuelRate","pedal1","drvCurrent","atmos",
      "","","","","","","maf","mafTarget"};  // MPG is derived; transmission not saved
    static const char *const ranges[]={"1h","24h","7d","30d","all"};
    if(!generation||metric>=sizeof(keys)/sizeof(*keys)||
       (unsigned)window>=sizeof(ranges)/sizeof(*ranges)||!*keys[metric])return false;
    cancel();
    view.generation=generation;view.state=State::Reading;started=tick;
    id=keys[metric];range=ranges[(unsigned)window];return true;
  }
  void cancel(){
    if(view.state==State::Reading)hQueryState.finish(owner,view.generation);
    view=View{};
  }
  void poll(uint32_t tick){
    if(view.state!=State::Reading)return;
    auto &q=hQueryState;
    using Result=HistoryQuery::Result;
    const auto status=q.request(owner,view.generation,0,id,range);
    const bool timedOut=(uint32_t)(tick-started)>=45000UL;
    switch(status){
      case Result::Busy: if(timedOut)view.state=State::Busy;return;
      case Result::Loading:
        if(timedOut){view.state=State::Failed;q.finish(owner,view.generation);}
        return;
      case Result::Unavailable: view.state=State::Unavailable;break;
      case Result::BadClock: view.state=State::ClockRequired;break;
      case Result::InvalidRange: case Result::InvalidSensor: view.state=State::Invalid;break;
      case Result::Failed: view.state=State::Failed;break;
      case Result::Ready:
        view.count=q.count;view.truncated=q.truncated;
        view.start=q.after;view.end=q.now;
        for(unsigned i=0;i<q.count;i++){
          const auto &r=hQuery[q.count-1-i].record;
          points[i]={r.epoch,r.minimum,r.average,r.maximum};
        }
        if(!view.start && view.count)view.start=points[0].epoch;
        view.state=q.count?State::Ready:State::Empty;
        break;
    }
    q.finish(owner,view.generation);
  }
};
