#pragma once
#include <stdbool.h>
#include "esp_lcd_panel_io.h"
#include "esp_lcd_touch.h"

esp_err_t board_touch_start(esp_lcd_panel_io_handle_t io, esp_lcd_touch_handle_t touch);
void board_touch_drehen(bool kopfueber);
