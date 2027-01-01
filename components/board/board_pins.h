/* Alle Pins des CrowPanel Advanced 9" V1.2. Nur hier eintragen. Quelle: docs/HARDWARE.md */
#pragma once

#define PIN_LCD_BACKLIGHT 31
#define PIN_LCD_POWER     29
#define PIN_LCD_RESET     41

#define PIN_I2C_SDA       45
#define PIN_I2C_SCL       46
#define PIN_TOUCH_RESET   40
#define PIN_TOUCH_INT     42

#define LDO_MIPI_CHANNEL  3
#define LDO_MIPI_MV       2500
#define LDO_IO_CHANNEL    4 /* VDDPST_5: GPIO 45/46 und microSD */
#define LDO_IO_MV         3300
