#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_nimble_mem.h"
static unsigned calls,free_calls;static uint32_t requested_caps;static int fail;
static unsigned char memory[128];
void *heap_caps_malloc(size_t size,uint32_t caps){assert(size<=sizeof(memory));++calls;requested_caps=caps;return fail?NULL:memory;}
void *heap_caps_calloc(size_t n,size_t size,uint32_t caps){void *p=heap_caps_malloc(n*size,caps);if(p)memset(p,0,n*size);return p;}
void heap_caps_free(void *p){assert(p==memory);++free_calls;}
int main(void){
 const uint32_t expected=MALLOC_CAP_8BIT|(EXPECT_PSRAM?MALLOC_CAP_SPIRAM:MALLOC_CAP_INTERNAL);
 assert(nimble_platform_mem_malloc(16)==memory);assert(calls==1&&requested_caps==expected);nimble_platform_mem_free(memory);
 memset(memory,0xa5,sizeof(memory));assert(nimble_platform_mem_calloc(4,8)==memory);assert(calls==2&&requested_caps==expected);for(int i=0;i<32;++i)assert(memory[i]==0);nimble_platform_mem_free(memory);assert(free_calls==2);
 fail=1;assert(nimble_platform_mem_malloc(16)==NULL);assert(calls==3&&requested_caps==expected);
 assert(nimble_platform_mem_calloc(4,8)==NULL);assert(calls==4&&requested_caps==expected);
 printf("NimBLE actual allocator passed: caps=0x%x, malloc/calloc/free and no allocation-failure fallback.\n",expected);
}
