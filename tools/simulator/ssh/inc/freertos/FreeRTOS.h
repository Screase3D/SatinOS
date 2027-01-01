/* FreeRTOS mit Threads nachgebildet, so weit sys_terminal.c es braucht */
#pragma once
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#define portMAX_DELAY 0xffffffff
#define pdPASS 1
#define pdMS_TO_TICKS(x) (x)
typedef pthread_mutex_t *SemaphoreHandle_t;
static inline SemaphoreHandle_t xSemaphoreCreateMutex(void) { SemaphoreHandle_t m = malloc(sizeof *m); pthread_mutex_init(m, NULL); return m; }
#define xSemaphoreTake(m, t) pthread_mutex_lock(m)
#define xSemaphoreGive(m) pthread_mutex_unlock(m)
static inline int faden(void (*f)(void *), void *a, size_t stack)
{
    pthread_t t;
    pthread_attr_t w;
    pthread_attr_init(&w);
    pthread_attr_setdetachstate(&w, PTHREAD_CREATE_DETACHED);
    return !pthread_create(&t, &w, (void *(*)(void *))(void *)f, a);
}
#define xTaskCreatePinnedToCore(f, n, s, a, p, h, k) faden(f, a, s)
#define vTaskDelete(x) pthread_exit(NULL)
#define vTaskDelay(ms) usleep((ms) * 1000)
