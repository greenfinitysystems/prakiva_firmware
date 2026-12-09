#pragma once
#include <cstddef>
constexpr unsigned MALLOC_CAP_SPIRAM=1,MALLOC_CAP_8BIT=2,MALLOC_CAP_INTERNAL=4;
struct multi_heap_info_t {size_t total_free_bytes,total_allocated_bytes,minimum_free_bytes,largest_free_block;};
inline void heap_caps_get_info(multi_heap_info_t *out,unsigned){*out={200000,100000,190000,150000};}
inline size_t heap_caps_get_total_size(unsigned){return 300000;}
inline size_t heap_caps_get_free_size(unsigned){return 200000;}
inline size_t heap_caps_get_minimum_free_size(unsigned){return 190000;}
inline size_t heap_caps_get_largest_free_block(unsigned){return 150000;}
