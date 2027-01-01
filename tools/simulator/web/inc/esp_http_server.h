/* Kleiner Ersatz für esp_http_server am PC, nur was sys_web.c benutzt. Eine Anfrage je Verbindung. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>
#include "esp_err.h"
typedef void *httpd_handle_t;
enum { HTTP_GET, HTTP_POST };
#define HTTPD_SOCK_ERR_TIMEOUT -3
typedef struct { int fd, method; size_t content_len; char uri[4096], kopf[8192], *rest; int rest_n; char status[40], typ[60], felder[4096]; bool gesendet, stueckweise; } httpd_req_t;
typedef struct { const char *uri; int method; esp_err_t (*handler)(httpd_req_t *); } httpd_uri_t;
typedef struct { int task_priority, core_id, stack_size, max_open_sockets, max_uri_handlers, max_resp_headers; bool lru_purge_enable; int recv_wait_timeout, send_wait_timeout; } httpd_config_t;
#define HTTPD_DEFAULT_CONFIG() (httpd_config_t){ 0 }
esp_err_t httpd_start(httpd_handle_t *h, const httpd_config_t *c);
esp_err_t httpd_stop(httpd_handle_t h);
esp_err_t httpd_register_uri_handler(httpd_handle_t h, const httpd_uri_t *u);
int httpd_req_recv(httpd_req_t *r, char *z, size_t n);
esp_err_t httpd_req_get_cookie_val(httpd_req_t *r, const char *name, char *z, size_t *n);
esp_err_t httpd_req_get_url_query_str(httpd_req_t *r, char *z, size_t n);
esp_err_t httpd_query_key_value(const char *q, const char *k, char *z, size_t n);
esp_err_t httpd_resp_set_type(httpd_req_t *r, const char *t);
esp_err_t httpd_resp_set_hdr(httpd_req_t *r, const char *f, const char *w);
esp_err_t httpd_resp_send(httpd_req_t *r, const char *t, ssize_t n);
esp_err_t httpd_resp_send_chunk(httpd_req_t *r, const char *t, ssize_t n);
esp_err_t httpd_resp_sendstr(httpd_req_t *r, const char *t);
esp_err_t httpd_resp_send_custom_err(httpd_req_t *r, const char *status, const char *t);
esp_err_t httpd_resp_send_500(httpd_req_t *r);
