#pragma once
using gpio_num_t = int;
constexpr int ESP_OK = 0;
int gpio_set_level(gpio_num_t pin, unsigned level);
