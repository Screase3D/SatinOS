#include "sys_zeit.h"

#include <stdlib.h>
#include <sys/time.h>
#include <time.h>

#include "esp_log.h"
#include "esp_netif_sntp.h"

static void gestellt(struct timeval *tv)
{
    struct tm z;
    localtime_r(&tv->tv_sec, &z);
    ESP_LOGI("zeit", "gestellt auf %04d-%02d-%02d %02d:%02d:%02d", z.tm_year + 1900, z.tm_mon + 1, z.tm_mday,
             z.tm_hour, z.tm_min, z.tm_sec);
}

void sys_zeit_start(void)
{
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
    tzset();
}

void sys_zeit_holen(void)
{
    static bool laeuft;
    if (laeuft) return;
    esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    cfg.sync_cb = gestellt;
    laeuft = esp_netif_sntp_init(&cfg) == ESP_OK;
}
