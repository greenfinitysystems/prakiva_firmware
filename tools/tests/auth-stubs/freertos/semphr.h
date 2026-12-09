#pragma once
#include <freertos/FreeRTOS.h>
#include <mutex>
using SemaphoreHandle_t=std::mutex*;
SemaphoreHandle_t xSemaphoreCreateMutex();
int xSemaphoreTake(SemaphoreHandle_t,uint32_t);
void xSemaphoreGive(SemaphoreHandle_t);
void vSemaphoreDelete(SemaphoreHandle_t);
