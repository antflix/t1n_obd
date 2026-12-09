#pragma once
#include <stdlib.h>
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
#define MALLOC_CAP_INTERNAL 4
static inline void *heap_caps_malloc(size_t n,int caps){
  if(getenv("P4_NATIVE_NO_UI_MEMORY"))return NULL;
  if((caps&MALLOC_CAP_SPIRAM)&&getenv("P4_NATIVE_NO_PSRAM"))return NULL;
  return malloc(n);
}
