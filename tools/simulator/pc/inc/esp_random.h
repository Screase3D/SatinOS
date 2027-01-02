#pragma once
#include <sys/random.h>
#define esp_fill_random(z, n) ((void)!getrandom(z, n, 0))
