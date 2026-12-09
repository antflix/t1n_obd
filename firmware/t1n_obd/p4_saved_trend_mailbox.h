#pragma once
#include <string.h>

// Present exactly one request and one immutable result to the display task.
// Use a nonblocking mutex, not an interrupt-masking spinlock, for record copies.
// Lock must provide tryLock()/unlock(). Main and display never see job internals.
template<class Job,class Lock> class P4SavedTrendMailbox {
  using State=typename Job::State;
public:
  using Range=typename Job::Range;
  using View=typename Job::View;
  using Point=typename Job::Point;
private:
  struct Request { uint32_t token=0; uint8_t metric=0; Range range=Range::Hour; bool cancel=true; };
  Lock &lock;
  Request requested{};
  uint32_t seen=0, published=0;
  View result{};
  Point records[HISTORY_QUERY_LIMIT];
  Job job;
public:
  explicit P4SavedTrendMailbox(Lock &mutex):lock(mutex){}
  // Zero means the lock was contended; UI defers rather than blocking.
  uint32_t submit(uint8_t metric,Range range,bool cancel=false){
    if(!lock.tryLock())return 0;
    if(++requested.token==0)++requested.token;
    requested.metric=metric;requested.range=range;requested.cancel=cancel;
    auto resultToken=requested.token;
    lock.unlock();return resultToken;
  }
  // Display task only. Never transfers an old selection or partial result.
  bool read(uint32_t token,View &out,Point *dest,unsigned capacity){
    if(!token||!lock.tryLock())return false;
    const bool ready=requested.token==token&&published==token&&
      result.count<=capacity&&(!result.count||dest);
    if(ready){
      out=result;
      if(out.count)memcpy(dest,records,out.count*sizeof(Point));
    }
    lock.unlock();return ready;
  }
  // Main task only. No file work while holding the mailbox mutex.
  void tick(uint32_t now){
    if(!lock.tryLock())return;
    Request next=requested;lock.unlock();
    if(next.token==seen&&(next.cancel||next.token==published))return;
    if(next.token!=seen){
      seen=next.token;
      if(next.cancel)job.cancel();
      else if(!job.start(next.token,next.metric,next.range,now)){
        job.cancel();job.view.state=State::Invalid;job.view.generation=next.token;
      }
    }
    if(next.cancel)return;
    job.poll(now);
    if(job.view.state==State::Reading||!lock.tryLock())return;
    if(requested.token==next.token){
      result=job.view;
      if(result.count)memcpy(records,job.points,result.count*sizeof(Point));
      published=next.token;
    }
    lock.unlock();
  }
};
