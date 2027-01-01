#include "sys_pin.h"

#include <stdio.h>
#include <string.h>

#include "esp_random.h"
#include "mbedtls/sha256.h"
#include "sys_werte.h"

/* 16 Zeichen Salz, dann 64 Zeichen Streuwert */
static void streuen(const char *salz, const char *pin, char ziel[65])
{
    unsigned char h[32];
    char text[64];
    const int n = snprintf(text, sizeof text, "%.16s%s", salz, pin);
    mbedtls_sha256((const unsigned char *)text, n, h, 0);
    for (int runde = 0; runde < 2000; runde++) mbedtls_sha256(h, sizeof h, h, 0);
    for (int i = 0; i < 32; i++) sprintf(ziel + 2 * i, "%02x", h[i]);
}

bool sys_pin_da(void)
{
    char g[96];
    sys_wert_text("pin", g, sizeof g);
    return strlen(g) == 80;
}

bool sys_pin_stimmt(const char *pin)
{
    char g[96], h[65];
    sys_wert_text("pin", g, sizeof g);
    if (strlen(g) != 80) return true;
    streuen(g, pin, h);
    return !strcmp(g + 16, h);
}

void sys_pin_setzen(const char *pin)
{
    char g[96] = "";
    if (pin) {
        snprintf(g, sizeof g, "%08lx%08lx", (unsigned long)esp_random(), (unsigned long)esp_random());
        streuen(g, pin, g + 16);
    }
    sys_wert_text_setzen("pin", g);
}
