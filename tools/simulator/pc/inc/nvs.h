#pragma once
#include "esp_err.h"
typedef int nvs_handle_t;
enum { NVS_READONLY, NVS_READWRITE };
esp_err_t nvs_open(const char *b, int art, nvs_handle_t *h);
esp_err_t nvs_get_blob(nvs_handle_t h, const char *k, void *z, size_t *n);
esp_err_t nvs_set_blob(nvs_handle_t h, const char *k, const void *d, size_t n);
esp_err_t nvs_get_str(nvs_handle_t h, const char *k, char *z, size_t *n);
esp_err_t nvs_set_str(nvs_handle_t h, const char *k, const char *t);
esp_err_t nvs_erase_key(nvs_handle_t h, const char *k);
#define nvs_commit(h) ((void)(h))
#define nvs_close(h) ((void)(h))
