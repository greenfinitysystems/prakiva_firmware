#pragma once
#include <cstddef>
#include <cstdint>
constexpr unsigned ESP_PARTITION_TYPE_APP=0,ESP_PARTITION_TYPE_DATA=1,ESP_PARTITION_SUBTYPE_ANY=255,ESP_PARTITION_SUBTYPE_DATA_NVS=2;
struct esp_partition_t {uint32_t address,size;char label[17];};
struct FakeIterator {size_t index;};
using esp_partition_iterator_t=FakeIterator*;
const esp_partition_t *esp_partition_find_first(unsigned,unsigned,const char*);
esp_partition_iterator_t esp_partition_find(unsigned,unsigned,const char*);
esp_partition_iterator_t esp_partition_next(esp_partition_iterator_t);
const esp_partition_t *esp_partition_get(esp_partition_iterator_t);
int esp_partition_read(const esp_partition_t*,size_t,void*,size_t);
