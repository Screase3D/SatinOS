#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#define heap_caps_malloc(n,c) malloc(n)
#define heap_caps_aligned_calloc(a,n,g,c) calloc(n,g)
#define heap_caps_calloc(a,b,c) calloc(a,b)
#define ESP_LOGI(t,...) (printf(__VA_ARGS__),puts(""))
#define ESP_LOGE ESP_LOGI
typedef void *QueueHandle_t,*SemaphoreHandle_t;
#define portMAX_DELAY -1
#define pdPASS 1
#define pdMS_TO_TICKS(x) x
#define vTaskDelay(x) ((void)0)
#define vTaskDelete(x) return
#define xSemaphoreTake(a,b) ((void)0)
#define xSemaphoreGive(a) ((void)0)
#define xSemaphoreCreateMutex() ((void*)1)
#define xQueueCreate(a,b) ((void*)1)
#define xQueueReceive(a,b,c) 0
#define xQueueSend(a,b,c) 1
#define xTaskCreate(a,b,c,d,e,f) ((a)(d),1)
#define xTaskCreatePinnedToCore(a,b,c,d,e,f,g) ((void)a)
static inline uint32_t esp_random(void){return rand();}
