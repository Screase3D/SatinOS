#include "sys_zeit.h"

#include <stdlib.h>
#include <sys/time.h>
#include <time.h>

#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "sys_werte.h"

static void gestellt(struct timeval *tv)
{
    struct tm z;
    localtime_r(&tv->tv_sec, &z);
    ESP_LOGI("zeit", "gestellt auf %04d-%02d-%02d %02d:%02d:%02d", z.tm_year + 1900, z.tm_mon + 1, z.tm_mday,
             z.tm_hour, z.tm_min, z.tm_sec);
}

const char *const SYS_ZONEN_NAMEN[SYS_ZONEN] = { "Berlin", "London", "Lissabon", "Athen", "Istanbul", "Dubai", "Delhi",
                                                 "Singapur", "Tokio", "Sydney", "New York", "Los Angeles" };
static const char *const REGELN[SYS_ZONEN] = {
    "CET-1CEST,M3.5.0,M10.5.0/3", "GMT0BST,M3.5.0/1,M10.5.0", "WET0WEST,M3.5.0/1,M10.5.0", "EET-2EEST,M3.5.0/3,M10.5.0/4",
    "<+03>-3", "<+04>-4", "IST-5:30", "<+08>-8", "JST-9", "AEST-10AEDT,M10.1.0,M4.1.0/3", "EST5EDT,M3.2.0,M11.1.0",
    "PST8PDT,M3.2.0,M11.1.0",
};
static int s_zone;

static void zone(int i)
{
    setenv("TZ", REGELN[i], 1);
    tzset();
}

void sys_zeit_start(void)
{
    s_zone = sys_wert("zone", 0);
    if (s_zone < 0 || s_zone >= SYS_ZONEN) s_zone = 0;
    zone(s_zone);
}

int sys_zone(void) { return s_zone; }

void sys_zone_setzen(int i)
{
    s_zone = i;
    zone(i);
    sys_wert_setzen("zone", i);
}

void sys_zeit_stellen(int jahr, int monat, int tag, int stunde, int minute)
{
    struct tm z = { .tm_year = jahr - 1900, .tm_mon = monat - 1, .tm_mday = tag, .tm_hour = stunde, .tm_min = minute, .tm_isdst = -1 };
    const struct timeval t = { .tv_sec = mktime(&z) };
    settimeofday(&t, NULL);
}

void sys_zeit_in(int i, struct tm *ziel)
{
    const time_t t = time(NULL);
    zone(i);
    localtime_r(&t, ziel);
    zone(s_zone);
}

static bool s_laeuft;

void sys_zeit_holen(void)
{
    if (s_laeuft || !sys_wert("zeit_auto", 1)) return;
    esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    cfg.sync_cb = gestellt;
    s_laeuft = esp_netif_sntp_init(&cfg) == ESP_OK;
}

void sys_zeit_auto(bool an)
{
    sys_wert_setzen("zeit_auto", an);
    if (an) sys_zeit_holen();
    else if (s_laeuft) esp_netif_sntp_deinit();
    if (!an) s_laeuft = false;
}
