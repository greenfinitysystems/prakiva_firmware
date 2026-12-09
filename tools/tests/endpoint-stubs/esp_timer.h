#pragma once
#include <cstdint>
inline int64_t esp_timer_get_time(){return int64_t(millis())*1000;}
