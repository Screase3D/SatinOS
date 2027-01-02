/* FreeRTOS mit Threads nachgebildet, mit Wartezeiten, so weit sys_pc.c es braucht. Ein Tick ist 1 ms wie am Gerät. */
#pragma once
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#define portMAX_DELAY 0xffffffffu
#define pdPASS 1
#define pdMS_TO_TICKS(x) (x)
typedef struct { pthread_mutex_t m; pthread_cond_t c; int da; } *SemaphoreHandle_t;
static inline SemaphoreHandle_t sem_neu(int da)
{
    SemaphoreHandle_t s = calloc(1, sizeof *s);
    pthread_mutex_init(&s->m, NULL);
    pthread_cond_init(&s->c, NULL);
    s->da = da;
    return s;
}
#define xSemaphoreCreateMutex() sem_neu(1)
#define xSemaphoreCreateBinary() sem_neu(0)
static inline int xSemaphoreTake(SemaphoreHandle_t s, uint32_t ms)
{
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    t.tv_sec += ms / 1000;
    if ((t.tv_nsec += ms % 1000 * 1000000L) >= 1000000000L) t.tv_nsec -= 1000000000L, t.tv_sec++;
    pthread_mutex_lock(&s->m);
    while (!s->da && (ms == portMAX_DELAY ? pthread_cond_wait(&s->c, &s->m) : pthread_cond_timedwait(&s->c, &s->m, &t)) == 0) { }
    const int ok = s->da;
    s->da = 0;
    pthread_mutex_unlock(&s->m);
    return ok;
}
static inline void xSemaphoreGive(SemaphoreHandle_t s)
{
    pthread_mutex_lock(&s->m);
    s->da = 1;
    pthread_cond_signal(&s->c);
    pthread_mutex_unlock(&s->m);
}
static inline int faden(void (*f)(void *), void *a)
{
    pthread_t t;
    return !pthread_create(&t, NULL, (void *(*)(void *))(void *)f, a) && !pthread_detach(t);
}
#define xTaskCreatePinnedToCore(f, n, s, a, p, h, k) faden(f, a)
#define vTaskDelete(x) pthread_exit(NULL)
#define vTaskDelay(ms) usleep((ms) * 1000)
