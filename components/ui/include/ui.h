#pragma once

#include "esp_err.h"

/* Hintergründe laden und den Startbildschirm zeigen. board_init() muss vorher gelaufen sein. */
esp_err_t ui_starten(void);
