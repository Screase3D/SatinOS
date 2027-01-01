#pragma once
typedef void *TaskHandle_t;
#define pdTRUE 1
#define pdMS_TO_TICKS(x) (x)
#define xTaskCreatePinnedToCore(f, n, s, a, p, h, k) do { (void)f; (void)(h); } while (0)
#define xTaskNotifyGive(h) ((void)(h))
static inline void ulTaskNotifyTake(int a, unsigned t) {}
