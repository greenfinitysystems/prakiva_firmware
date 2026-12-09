#pragma once
#include <cstddef>
constexpr int ESP_OK=0;
struct nvs_stats_t {size_t used_entries,free_entries,available_entries,total_entries,namespace_count;};
int nvs_get_stats(const char*,nvs_stats_t*);
