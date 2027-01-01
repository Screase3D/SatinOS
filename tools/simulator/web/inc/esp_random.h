#include <stdint.h>
#include <stdlib.h>
static inline uint32_t esp_random(void) { return (uint32_t)rand() << 16 ^ rand(); }
#define MALLOC_CAP_INTERNAL 0
#define MALLOC_CAP_DMA 0
