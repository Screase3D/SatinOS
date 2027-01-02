#pragma once
#include <stdlib.h>
#include <string.h>
#define MALLOC_CAP_SPIRAM 0
#define heap_caps_malloc(n, c) malloc(n)
#define heap_caps_free free
static inline void *heap_caps_aligned_calloc(size_t a, size_t n, size_t g, int c) { void *p = aligned_alloc(a, n * g); if (p) memset(p, 0, n * g); return p; }
