#pragma once
#include <cstdint>
constexpr uint8_t ESP_IMAGE_HEADER_MAGIC=0xe9;
struct esp_partition_pos_t {uint32_t offset,size;};
struct esp_image_metadata_t {uint32_t image_len;};
int esp_image_get_metadata(const esp_partition_pos_t*,esp_image_metadata_t*);
