#pragma once
#include <stdint.h>
#define portMAX_DELAY 0xffffffff
typedef void *SemaphoreHandle_t;
static inline SemaphoreHandle_t xSemaphoreCreateMutex(void) { return (void *)1; }
#define xSemaphoreTake(a, b) ((void)0)
#define xSemaphoreGive(a) ((void)0)
