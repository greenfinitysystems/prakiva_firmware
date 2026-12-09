#pragma once
#include <cstdlib>
constexpr unsigned MALLOC_CAP_SPIRAM=1,MALLOC_CAP_8BIT=2,MALLOC_CAP_INTERNAL=4;
extern bool hostAllocationFail;
inline void *heap_caps_malloc(size_t size,unsigned){return hostAllocationFail?nullptr:malloc(size);}
inline void *heap_caps_realloc(void *pointer,size_t size,unsigned){return hostAllocationFail?nullptr:realloc(pointer,size);}
inline void heap_caps_free(void *pointer){free(pointer);}
