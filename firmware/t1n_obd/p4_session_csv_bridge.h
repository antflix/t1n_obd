#pragma once
#include <freertos/semphr.h>
#include <esp_system.h>
#include "session_csv.h"
struct P4SessionCsvMutex {
 StaticSemaphore_t storage{};SemaphoreHandle_t handle=nullptr;
 void begin(){handle=xSemaphoreCreateMutexStatic(&storage);}
 bool tryLock(){return handle&&xSemaphoreTake(handle,0)==pdTRUE;}
 void unlock(){xSemaphoreGive(handle);}
};
static P4SessionCsvMutex p4SessionCsvMutex;
static session_csv::Mailbox<P4SessionCsvMutex> p4SessionCsvMailbox(p4SessionCsvMutex);
// Main task owns the serial. It changes at connection admission, even if a
// reconnect completes between two display publications. Exhaustion fails closed.
static uint32_t p4SessionCsvConnection=1;
static uint32_t p4SessionCsvAdmittedAt=0;
static inline void p4SessionCsvKey(char *out){
 uint8_t bytes[16];esp_fill_random(bytes,sizeof(bytes));
 for(unsigned i=0;i<sizeof(bytes);i++)snprintf(out+i*2,3,"%02x",bytes[i]);
}
