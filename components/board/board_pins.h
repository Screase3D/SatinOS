/* Alle Pins des CrowPanel Advanced 9" V1.2. Nur hier eintragen. Quelle: docs/HARDWARE.md */
#pragma once

#define PIN_LCD_BACKLIGHT 31
#define PIN_LCD_POWER     29
#define PIN_LCD_RESET     41

#define PIN_I2C_SDA       45
#define PIN_I2C_SCL       46
#define PIN_TOUCH_RESET   40
#define PIN_TOUCH_INT     42

#define PIN_TON_LRCK      21
#define PIN_TON_BCLK      22
#define PIN_TON_DATA      23
#define PIN_TON_AUS       30 /* Verstärker NS4168, low = an */
#define PIN_MIKRO_CLK     24
#define PIN_MIKRO_DATA    26
#define PIN_MIKRO_LR      20 /* auf low halten */

#define PIN_SD_CLK        43
#define PIN_SD_CMD        44
#define PIN_SD_D0         39

#define LDO_MIPI_CHANNEL  3
#define LDO_MIPI_MV       2500
#define LDO_IO_CHANNEL    4 /* VDDPST_5: GPIO 45/46 und microSD */
#define LDO_IO_MV         3300

#define PINS_J7           { 2, 3, 4, 5, 25, 49, 50, 51, 52, 53, 54 }
#define PIN_FUNK_RESET    32 /* EN des ESP32-C6, steht auch in sdkconfig.defaults */
#define PIN_J2_TX         47
#define PIN_J2_RX         48
#define PIN_J10_TX        34
#define PIN_J10_RX        33
