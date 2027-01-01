# Hardware: CrowPanel Advanced 9" ESP32-P4, Platine V1.2

Ohne Kamera. Alle Angaben stammen aus Unterlagen und Quelltext, **noch nichts davon ist am eigenen Gerät gemessen**.

Quellen, in dieser Reihenfolge maßgeblich:

1. [vespassassina/crowpanel-ha](https://github.com/vespassassina/crowpanel-ha) (MIT): ESPHome-Firmware, laut Autor auf
   einer V1.2 getestet
2. [Elecrow-Repo](https://github.com/Elecrow-RD/CrowPanel-Advanced-9inch-ESP32-P4-HMI-AI-Display-1024x600-IPS-Touch-Screen):
   Beispiele unter `example/V1.2/idf-code`
3. Schaltplan V1.2 und Treiberhandbuch im selben Repo unter `Eagle_SCH&PCB/1.2` (das Handbuch ist laut Kopfzeile
   KI-erstellt)

## Vor dem ersten Flashen

**1. Chip-Revision auslesen.** Der ESP32-P4 existiert in zwei Generationen, unter und ab Revision 3.0. Ein Image für die
falsche Generation startet nicht, das Gerät bleibt aber per USB rettbar.

```
esptool --chip esp32p4 --port COMx chip-id
```

| Revision | `sdkconfig.defaults` |
|---|---|
| unter v3.0 | `CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y` und `CONFIG_ESP32P4_REV_MIN_100=y` |
| ab v3.0 | Option nicht setzen |

Elecrows V1.2-Beispiele und crowpanel-ha laufen auf Chips unter v3.0. Das ist ein Hinweis, kein Beweis fürs eigene Gerät.

**2. Werksfirmware sichern.** Dauert einige Minuten und macht jeden Fehlversuch umkehrbar. Die Datei gehört nicht ins Repo.

```
esptool --chip esp32p4 --port COMx read-flash 0 0x1000000 werksfirmware.bin
```

## Anschlüsse

| Anschluss | Zweck |
|---|---|
| J1, USB-C „UART" (CH340K) | Flashen und Log über UART0. Verbindet sich nichts: BOOT halten, RESET tippen |
| J16, USB-C „USB2.0" | Natives USB des P4: Zusatzmonitor, HID, Daten zum PC |
| J3, PH2.0 | LiPo-Akku, einzellig |
| J4, J6, PH2.0 | Lautsprecher |
| J5 | microSD |

Mit angestecktem Akku läuft die Platine weiter. Der automatische Reset beim Flashen greift dann nicht, also RESET drücken.

## Pins

| Funktion | GPIO |
|---|---|
| Display-Hintergrundlicht | 31 (PWM 30 kHz, 11 Bit), 29 Versorgungsschalter |
| Display-Reset | 41 |
| Touch GT911 (I2C, 400 kHz) | SDA 45, SCL 46, RST 40, INT 42, Adresse 0x5D oder 0x14 |
| WLAN-Chip ESP32-C6 (SDIO, 4 Bit) | CLK 18, CMD 19, D0 bis D3 = 17, 16, 15, 14, EN 32 |
| Lautsprecher NS4168 (I2S) | LRCK 21, BCLK 22, DATA 23, Verstärker 30 (**low = an**) |
| Mikrofon (PDM) | CLK 24, DATA 26, GPIO 20 auf low halten |
| microSD (SDMMC, 1 Bit, 10 MHz) | CLK 43, CMD 44, D0 39 |
| UART0 (Log, J1) | TX 37, RX 38 |
| UART1-Buchse J2 | TX 47, RX 48 |
| UART3-Buchse J10 | TX 34, RX 33 |
| Funkmodul-Sockel | SPI 8/7/6, 9, 10, 27, 28 |
| Freie Stiftleiste J7 | 2 bis 5, 25, 49 bis 54 |

Die SDIO-Datenleitungen sind gegenüber V1.0 gespiegelt. Mit der alten Reihenfolge startet das Board in einer Schleife neu.

## Display

Panel EK79007, 1024 × 600, RGB565, MIPI-DSI mit 2 Lanes zu 900 Mbit/s. Die DSI-Einheit braucht LDO-Kanal 3 mit 2,5 V.

| | Back Porch | Sync | Front Porch |
|---|---|---|---|
| horizontal | 160 | 70 | 160 |
| vertikal | 23 | 10 | 12 |

Pixeltakt 51 MHz. Daraus ergeben sich rechnerisch rund 56 Bilder pro Sekunde als Obergrenze für jede Animation.

## Speicher

16 MB Flash, 32 MB PSRAM (hex, 200 MHz), 768 KB interner RAM. Auf Chips unter v3.0 sind vor dem Start des Schedulers nur
etwa 147 KB intern frei, und `esp_hosted` belegt davon rund 125 KB. Deshalb
`CONFIG_ESP_HOSTED_MEMPOOL_PREFER_SPIRAM=y` setzen, sonst bricht ein größeres Image bei jedem Start ab.

## Versionen in Elecrows V1.2-Beispielen

ESP-IDF 5.5.4, LVGL 9.1.0, esp_lvgl_port 2.6.0, esp_lcd_ek79007 1.0.2, esp_lcd_touch_gt911 1.1.3, esp_hosted 2.7.0,
esp_wifi_remote 0.16.1.

## Widersprüche und offene Fragen

| Thema | Stand |
|---|---|
| **Akkustand** | Die Spannung misst ein eigener Controller (STC8H1K08), nicht der P4. Er hängt laut Schaltplan am selben I2C-Bus wie der Touch, aber Protokoll und Adresse sind nicht dokumentiert. Ob sich eine Prozentanzeige auslesen lässt, zeigt erst ein I2C-Scan. Ausweichlösung: Spannungsteiler an einen freien ADC-Pin |
| GPIO 29 | Im Schaltplan ist der zugehörige Transistor Q11 als nicht bestückt markiert und mit R184 überbrückt. crowpanel-ha schaltet den Pin trotzdem (high = an). Mitschalten schadet nicht |
| Display-Reset | Elecrow lässt GPIO 41 ungenutzt, crowpanel-ha benutzt ihn. Beides soll funktionieren |
| C6-Firmware | Die Werksversion reicht crowpanel-ha. Elecrow bietet eine neuere (2.12.3) an. Vor einem Wechsel prüfen, ob sie zur verwendeten `esp_hosted`-Version passt |
| Audio-Codecs ES8311, ES7210 | Im Schaltplan vorhanden, ihre I2S-Leitungen laut crowpanel-ha aber über unbestückte Widerstände getrennt. Nicht verwenden |

## Grenzen des Boards

- WLAN nur 2,4 GHz. Die Funkanalyse sieht keine 5-GHz-Netze.
- Bluetooth nur LE: keine Bluetooth-Kopfhörer und keine Controller mit klassischem Bluetooth.
- Keine eigene Uhr mit Pufferbatterie nachgewiesen. Uhrzeit per NTP, ohne WLAN von Hand.
