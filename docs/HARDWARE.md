# Hardware: CrowPanel Advanced 9" ESP32-P4, Platine V1.2

Ohne Kamera. Die Angaben stammen aus Unterlagen und Quelltext. **Am eigenen Gerät gemessen ist nur, was im Abschnitt
„Messwerte“ steht.**

Quellen, in dieser Reihenfolge maßgeblich:

1. [vespassassina/crowpanel-ha](https://github.com/vespassassina/crowpanel-ha) (MIT): ESPHome-Firmware, laut Autor auf
   einer V1.2 getestet
2. [Elecrow-Repo](https://github.com/Elecrow-RD/CrowPanel-Advanced-9inch-ESP32-P4-HMI-AI-Display-1024x600-IPS-Touch-Screen):
   Beispiele unter `example/V1.2/idf-code`
3. Schaltplan V1.2 und Treiberhandbuch im selben Repo unter `Eagle_SCH&PCB/1.2` (das Handbuch ist laut Kopfzeile
   KI-erstellt)

## Messwerte vom eigenen Gerät

Stand 01.01.2027, **ohne Akku**.

| Messung | Ergebnis |
|---|---|
| Chip-Revision | **v1.3**, also unter v3.0. Quarz 40 MHz, Takt mit ESP-IDF-Standard 360 MHz |
| Flash | 16 MB, ID `0xBA4018`, 80 MHz DIO |
| PSRAM | 32 MB, 200 MHz, Speichertest beim Start ok |
| Sicherheit | Secure Boot und Flash-Verschlüsselung aus, alle Schlüsselblöcke leer |
| Leistungsaufnahme | **1,4 W** bei niedrigster, **4,2 W** bei voller Helligkeit, gemessen vom Nutzer an der Anzeige einer Powerbank (USB) |
| I2C GPIO 45/46 | **0x2F** und der Touch (0x5D oder 0x14), siehe unten |
| Touch | GT911, Firmware `0x1060`, meldet 1024 × 600. Beide Adressen über INT beim Reset wählbar |
| C6-Firmware | `esp_hosted` **2.12.3** (direkt abgefragt), Verbindung über SDIO mit 4 Bit und 40 MHz |
| Vorgefundene Firmware | nicht die Werksfirmware, sondern ein eigenes Projekt (`weihnachten`, ESP-IDF v5.5.5) |

Entwicklungsumgebung: ESP-IDF v5.5.4 unter `C:\Espressif`, eingerichtet mit dem ESP-IDF Installation Manager (`eim`).

### I2C-Scan

```
LDO4 aus, Pull-up: SDA=0 SCL=1
LDO4 auf 3300 mV: ESP_OK
LDO4 an, Pull-up: SDA=0 SCL=1
Scan vor Touch-Reset: 0x08 0x2F 0x5D  (3 Treffer, 0 Busfehler)
Scan nach Reset, INT low: 0x2F 0x5D  (2 Treffer, 0 Busfehler)
Touch 0x5D: ESP_OK, Kennung '911', Firmware 0x1060, Aufloesung 1024x600
Scan nach Reset, INT high: 0x14 0x2F  (2 Treffer, 0 Busfehler)
Touch 0x14: ESP_OK, Kennung '911', Firmware 0x1060, Aufloesung 1024x600
```

- **LDO-Kanal 4 auf 3,3 V einschalten, bevor der Bus benutzt wird.** Er speist laut Schaltplan `VDDPST_5`, die
  Versorgung von GPIO 45/46 und microSD. Ohne ihn: 0 Treffer, 112 Busfehler. Mit ihm: 0 Busfehler.
- **0x2F** antwortete in jedem Durchlauf. Nach Ausschluss ist das vermutlich der Akku-Controller STC8H1K08, belegt ist
  das nicht.
- **0x08** kam nur im allerersten Scan vor und danach nie wieder. Es ist die erste abgefragte Adresse, und SDA lag da
  noch auf low. Wahrscheinlich ein Fehltreffer.

### C6-Abfrage

```
transport: Identified slave [esp32c6]
transport: Features supported are: WLAN, HCI over SDIO, BLE only
transport: Version mismatch: Host [2.7.0] < Co-proc [2.12.0] ==> Upgrade host to avoid compatibility issues
C6-Firmware (esp_hosted): 2.12.3
```

### Flashen und Lesen

J1 (CH340K) bevorzugen: automatischer Reset und 921600 Baud funktionieren ohne Akku, rund 620 kbit/s beim Lesen.

Über J16 meldet sich der P4 im Download-Modus als `303A:0012`. Die Verbindung brach dort mehrfach ab, die Ursache ist
offen. Nötig waren `--before no-reset` und der Stub. Unter Windows `PYTHONUTF8=1` setzen, wenn die Ausgabe von esptool
umgeleitet wird.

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

Am eigenen Gerät gemessen: v1.3. Es gilt also die erste Zeile.

**2. Werksfirmware sichern.** Dauert einige Minuten und macht jeden Fehlversuch umkehrbar. Die Datei gehört nicht ins Repo.

```
esptool --chip esp32p4 --port COMx read-flash 0 0x1000000 werksfirmware.bin
```

Elecrow bietet die originale Werksfirmware für V1.1 bis V1.3 im eigenen Repo unter `factory_firmware` an. Noch nicht
ausprobiert.

## Anschlüsse

| Anschluss | Zweck |
|---|---|
| J1, USB-C „UART" (CH340K) | Flashen und Log über UART0. Verbindet sich nichts: BOOT halten, RESET tippen |
| J16, USB-C „USB2.0" | Natives USB des P4: Bild und Messwerte vom PC (WinUSB, `303A:4010`). Am Gerät in Betrieb seit v0.6, Durchsatz noch nicht gemessen |
| J3, PH2.0 | LiPo-Akku, einzellig |
| J4, J6, PH2.0 | Lautsprecher |
| J5 | microSD |

Mit angestecktem Akku läuft die Platine weiter. Der automatische Reset beim Flashen greift dann nicht, also RESET drücken.

## Akku und Laden

Aus Schaltplan und Platinendatei V1.2 (Netzliste) gelesen, **nicht gemessen**. Ob die Bauteile so bestückt sind, ist offen.

- **Laderegler TP4059 (U2)**, R16 = 2 kΩ: rund 500 mA. Kein Temperaturfühler. Kein Pin des P4 führt dorthin, die Firmware kann das Laden
  also nicht abschalten.
- **Mit USB** sperrt Q3 den Akku, das Gerät läuft allein über USB. Der Akku wird dabei nicht ständig entladen und geladen.
- **R17 (5,1 kΩ) liegt zwischen Ladeeingang und Akku, am Laderegler vorbei.** Mit USB fließen deshalb auch nach Ladeende rechnerisch
  rund 0,1 mA in den vollen Akku. Ein Akku ohne eigene Schutzschaltung gehört hier nicht dran, für monatelangen Betrieb an USB
  besser abstecken.
- **Ohne USB** zieht die Platine auch bei ausgeschaltetem SW1 Strom: SW1 trennt nur `VDD5V` hinter Q5. Davor hängen R17 und R18
  (rund 0,26 mA), der Spannungsteiler (0,03 mA) und dauerhaft der Controller STC8H1K08 samt Spannungsregler IC8. Dessen Verbrauch hängt von seiner
  unbekannten Firmware ab. Messen: Amperemeter in die Akkuleitung, SW1 aus, USB ab.

## Pins

| Funktion | GPIO |
|---|---|
| Display-Hintergrundlicht | 31 (PWM 30 kHz, 11 Bit), 29 Versorgungsschalter |
| Display-Reset | 41 |
| Touch GT911 (I2C, 400 kHz) | SDA 45, SCL 46, RST 40, INT 42, Adresse 0x5D oder 0x14. Braucht LDO-Kanal 4 mit 3,3 V |
| WLAN-Chip ESP32-C6 (SDIO, 4 Bit) | CLK 18, CMD 19, D0 bis D3 = 17, 16, 15, 14, EN 32 |
| Lautsprecher NS4168 (I2S) | LRCK 21, BCLK 22, DATA 23, Verstärker 30 (**low = an**) |
| Mikrofon (PDM) | CLK 24, DATA 26, GPIO 20 auf low halten |
| microSD (SDMMC, 1 Bit, 20 MHz) | CLK 43, CMD 44, D0 39 |
| UART0 (Log, J1) | TX 37, RX 38 |
| UART1-Buchse J2 | TX 47, RX 48 |
| UART3-Buchse J10 | TX 34, RX 33 |
| Funkmodul-Sockel | SPI 8/7/6, 9, 10, 27, 28 |
| Freie Stiftleiste J7 | 2 bis 5, 25, 49 bis 54 |

Die SDIO-Datenleitungen sind gegenüber V1.0 gespiegelt. Mit der alten Reihenfolge startet das Board in einer Schleife neu.

## Display

**Drehen im Panel geht nicht:** Das MADCTL-Register (`esp_lcd_panel_mirror`) nimmt der EK79007 an, das Bild bleibt aber, wie
es ist (am Gerät gesehen mit v0.4). Gedreht wird deshalb mit der PPA.

Panel EK79007, 1024 × 600, RGB565, MIPI-DSI mit 2 Lanes zu 900 Mbit/s. Die DSI-Einheit braucht LDO-Kanal 3 mit 2,5 V.

| | Back Porch | Sync | Front Porch |
|---|---|---|---|
| horizontal | 160 | 10 | 160 |
| vertikal | 23 | 1 | 12 |

Pixeltakt 52 MHz, das ist Espressifs 60-Hz-Vorgabe für den EK79007. Gemessen: 16,562 ms je Bild, also 60,4 Hz. Das ist die
Obergrenze für jede Animation. Elecrows V1.2-Beispiel nimmt 51 MHz mit Sync 70 und 10, damit waren es 55,9 Hz. Rand, Farben, Bewegung und
Helligkeitsregelung am Testbild per Auge geprüft, aber noch mit 55,9 Hz. Mit 60,4 Hz steht der Blick aufs Panel aus.

**Beobachten: Flackern.** Mit 55,9 Hz flackerte das Bild anfangs sichtbar, auch am starken Netzteil und in allen Schritten
des Flackertests gleich. Später hörte es bei laufendem Gerät auf, ohne Neustart und ohne neue Firmware. Die Ursache ist nicht
belegt. Die Datenseite war in beiden Zuständen gleich: gleichmäßige Bildabstände, kein Unterlauf, keine Fehlerbits der
DSI-Verbindung, im Ruhezustand kein Neuzeichnen. Seitdem läuft das Panel mit 60,4 Hz. Kommt es wieder, hilft in Testbauten der
Flackertest unter Einstellungen > System, und wichtig ist, ob das Gerät gerade kalt eingeschaltet wurde.

Touch-Genauigkeit, mit dem Finger auf Kreuze getippt: 18 Treffer auf alle 9 Ziele, im Mittel 5 px zu weit rechts und
3 px zu tief, höchstens 19 px daneben. Ohne Korrektur reichte das im Alltag nicht (Rückmeldung zu v0.2.0-beta.1), seit
v0.3 wird der Versatz ausgeglichen und lässt sich nachkalibrieren. Im Leerlauf
meldet der GT911 selten eine Berührung genau auf der äußersten Pixelreihe: einmal 803,0 kurz nach dem Start, einmal
1023,481 in einem Leerlauf von 18 Minuten. Die Firmware übergeht deshalb Berührungen, die dort beginnen.

## Speicher

16 MB Flash, 32 MB PSRAM (hex, 200 MHz), 768 KB interner RAM. Auf Chips unter v3.0 sind vor dem Start des Schedulers nur
etwa 147 KB intern frei, und `esp_hosted` belegt davon rund 125 KB. Deshalb
`CONFIG_ESP_HOSTED_MEMPOOL_PREFER_SPIRAM=y` setzen, sonst bricht ein größeres Image bei jedem Start ab.

## SD-Karte

Der SDMMC-Controller hat zwei Steckplätze: Slot 1 gehört dem Funkchip, Slot 0 der Karte (eine Datenleitung, seit v0.6 20 statt 10 MHz). Beide
dürfen gleichzeitig laufen, solange die Karte mit `deinit_slot` und nicht mit dem ganzen Controller abgemeldet wird. Das
macht `SDMMC_HOST_DEFAULT` in ESP-IDF 5.5 von selbst. Karten brauchen FAT32, exFAT kann ESP-IDF nicht. Mit 10 MHz am
Gerät erkannt und gelesen, 20 MHz sind dort noch nicht geprüft.

## Versionen in Elecrows V1.2-Beispielen

ESP-IDF 5.5.4, LVGL 9.1.0, esp_lvgl_port 2.6.0, esp_lcd_ek79007 1.0.2, esp_lcd_touch_gt911 1.1.3, esp_hosted 2.7.0,
esp_wifi_remote 0.16.1.

## Widersprüche und offene Fragen

| Thema | Stand |
|---|---|
| **Akkustand** | Die Spannung misst ein eigener Controller (STC8H1K08), nicht der P4. Er hängt laut Schaltplan am selben I2C-Bus wie der Touch, aber Protokoll und Adresse sind nicht dokumentiert. Im Scan antwortet 0x2F, vermutlich dieser Controller. **Offen:** Protokoll und ob er eine Spannung liefert. Dafür mit angestecktem Akku messen. Ausweichlösung: Spannungsteiler an einen freien ADC-Pin |
| GPIO 29 | Im Schaltplan ist der zugehörige Transistor Q11 als nicht bestückt markiert und mit R184 überbrückt. crowpanel-ha schaltet den Pin trotzdem (high = an). Mitschalten schadet nicht |
| Display-Reset | Elecrow lässt GPIO 41 ungenutzt, crowpanel-ha benutzt ihn. Beides soll funktionieren |
| C6-Firmware | Auf dem Gerät läuft 2.12.3, also bereits die neuere Version von Elecrow. Elecrows Beispiele nutzen `esp_hosted` 2.7.0, das sich verbindet, aber vor der Abweichung warnt. Für SatinOS eine `esp_hosted`-Version ab 2.12 wählen und damit prüfen. |
| Audio-Codecs ES8311, ES7210 | Im Schaltplan vorhanden, ihre I2S-Leitungen laut crowpanel-ha aber über unbestückte Widerstände getrennt. Nicht verwenden |

## Grenzen des Boards

- WLAN nur 2,4 GHz. Die Funkanalyse sieht keine 5-GHz-Netze.
- Bluetooth nur LE: keine Bluetooth-Kopfhörer und keine Controller mit klassischem Bluetooth.
- Keine eigene Uhr mit Pufferbatterie nachgewiesen. Uhrzeit per NTP, ohne WLAN von Hand.
