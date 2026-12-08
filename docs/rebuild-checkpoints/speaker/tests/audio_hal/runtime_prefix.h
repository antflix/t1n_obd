#define CONFIG_IDF_TARGET_ESP32P4 1
#include "release_profile.h"
#include "fake_hal.h"
#include "audible_bridge.h"
#include <cstdio>
#define portMUX_TYPE int
#define portMUX_INITIALIZER_UNLOCKED 0
static int lockDepth=0;
#define portENTER_CRITICAL(x) ((void)(x),++lockDepth)
#define portEXIT_CRITICAL(x) ((void)(x),--lockDepth)
#define pdTRUE 1
#define pdPASS 1
#define portMAX_DELAY 0xffffffff
struct Queue {std::vector<unsigned char> bytes;};
static Queue q;using QueueHandle_t=Queue*;
static bool taskAvailable=true,audioTaskAvailable=true,queueAvailable=true;
static QueueHandle_t xQueueCreate(int n,size_t size){assert(n==1);q.bytes.resize(size);return queueAvailable?&q:nullptr;}
static int xQueueOverwrite(QueueHandle_t queue,const void *p){memcpy(queue->bytes.data(),p,queue->bytes.size());return 1;}
static int xQueueReceive(QueueHandle_t,void*,uint32_t){return 0;}
static void vQueueDelete(QueueHandle_t){}
static int xTaskCreate(void(*)(void*),const char*name,int stack,void*,int priority,void*){
 assert(priority==1);if(std::string(name)=="alert-audio"){assert(stack==4096);return audioTaskAvailable?pdPASS:0;}
 return taskAvailable?pdPASS:0;
}
static uint32_t now=1;static uint32_t millis(){assert(lockDepth==0);return now;}
static std::vector<unsigned char> nvs;static bool nvsFailure=false;
struct Preferences {
 bool begin(const char*,bool){assert(lockDepth==0);return true;}
 size_t getBytesLength(const char*){return nvs.size();}
 size_t getBytes(const char*,void*p,size_t n){if(nvs.size()!=n)return 0;memcpy(p,nvs.data(),n);return n;}
 size_t putBytes(const char*,const void*p,size_t n){nvs.assign((const unsigned char*)p,(const unsigned char*)p+n);return nvsFailure?0:n;}
 void end(){}
};
struct ValueState {double value=0;uint32_t updatedMs=0;bool valid=false;};
static ValueState engCoolant,engOilTemp,engBattery,engRail,engBoost,engLowFuel,engIntake,engRpm,engSpeed;
