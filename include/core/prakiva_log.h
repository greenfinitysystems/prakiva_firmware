#pragma once
#include <Arduino.h>

// 0=off, 1=error, 2=warning, 3=info, 4=debug. Disabled arguments are not
// evaluated, and their format strings are absent from the compiled call sites.
#ifndef PRAKIVA_DEVELOPER_BUILD
#define PRAKIVA_DEVELOPER_BUILD 0
#endif
#ifndef PRAKIVA_LOG_LEVEL
#if PRAKIVA_DEVELOPER_BUILD
#define PRAKIVA_LOG_LEVEL 4
#else
#define PRAKIVA_LOG_LEVEL 3
#endif
#endif
#if PRAKIVA_LOG_LEVEL < 0 || PRAKIVA_LOG_LEVEL > 4
#error "PRAKIVA_LOG_LEVEL must be between 0 and 4"
#endif

#if PRAKIVA_LOG_LEVEL >= 1
#define PRAKIVA_LOGE(tag, format, ...) do { Serial.printf("[E][%s] " format "\n", tag, ##__VA_ARGS__); } while (0)
#else
#define PRAKIVA_LOGE(...) do {} while (0)
#endif
#if PRAKIVA_LOG_LEVEL >= 2
#define PRAKIVA_LOGW(tag, format, ...) do { Serial.printf("[W][%s] " format "\n", tag, ##__VA_ARGS__); } while (0)
#else
#define PRAKIVA_LOGW(...) do {} while (0)
#endif
#if PRAKIVA_LOG_LEVEL >= 3
#define PRAKIVA_LOGI(tag, format, ...) do { Serial.printf("[I][%s] " format "\n", tag, ##__VA_ARGS__); } while (0)
#else
#define PRAKIVA_LOGI(...) do {} while (0)
#endif
#if PRAKIVA_LOG_LEVEL >= 4
#define PRAKIVA_LOGD(tag, format, ...) do { Serial.printf("[D][%s] " format "\n", tag, ##__VA_ARGS__); } while (0)
#else
#define PRAKIVA_LOGD(...) do {} while (0)
#endif
