#pragma once
#include <cstddef>
constexpr int ESP_OK=0;
struct esp_partition_t {};
int esp_partition_read(const esp_partition_t*,size_t,void*,size_t);
void delay(unsigned long);
