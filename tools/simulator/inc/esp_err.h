#pragma once
#include <stdlib.h>
#include <string.h>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_NO_MEM 0x101
#define ESP_ERR_INVALID_SIZE 0x104
#define ESP_ERR_TIMEOUT 0x107
size_t strlcpy(char *d, const char *s, size_t n);
#define esp_err_to_name(e) ((e) ? "Fehler" : "ESP_OK")
