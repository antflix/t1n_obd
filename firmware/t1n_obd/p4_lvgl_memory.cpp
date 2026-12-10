#include "p4_lvgl_memory.h"
#include <esp_heap_caps.h>

static void *pool;
static size_t poolSize;
static int poolLocation;

extern "C" void *t1n_lvgl_pool_alloc(size_t size) {
  if (pool) return size == poolSize ? pool : nullptr;
  if (!size) return nullptr;
  void *memory = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  int location = 1;
  if (!memory) {
    memory = heap_caps_malloc(size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    location = 2;
  }
  if (!memory) return nullptr;
  pool = memory;
  poolSize = size;
  poolLocation = location;
  return pool;
}

extern "C" int t1n_lvgl_pool_location(void) { return poolLocation; }

// The touchscreen trend trace is too large for internal RAM; PSRAM or nothing.
extern "C" void *t1n_trace_alloc(size_t size) {
  return size ? heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) : nullptr;
}
