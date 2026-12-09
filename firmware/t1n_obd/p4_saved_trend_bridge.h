#pragma once
#include <freertos/semphr.h>
#include "p4_saved_trend_job.h"
#include "p4_saved_trend_mailbox.h"
struct P4HistoryMutex {
  StaticSemaphore_t storage{};
  SemaphoreHandle_t handle=nullptr;
  void begin(){handle=xSemaphoreCreateMutexStatic(&storage);}
  bool tryLock(){return handle&&xSemaphoreTake(handle,0)==pdTRUE;}
  void unlock(){xSemaphoreGive(handle);}
};
static P4HistoryMutex p4HistoryMutex;
static P4SavedTrendMailbox<P4SavedTrendJob,P4HistoryMutex> p4HistoryBridge(p4HistoryMutex);
