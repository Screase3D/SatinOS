# Architektur

Vorschlag aus der Entwurfsphase. Was davon fest entschieden ist, steht in `CLAUDE.md`.

## Aufbau

```
components/board     Pins, Display, Touch, Licht, Ton, SD, Akku
components/ui        Design-Werte, Karten, Leiste, Tastatur, Hintergründe
components/system    Einstellungen (NVS), WLAN, Uhrzeit, Mitteilungen, App-Verwaltung, Updates
apps/<name>          Je App ein Ordner mit einheitlicher Schnittstelle: starten, pausieren, beenden
companion/           Windows-Programm
main/                Nur der Start
```

Basis: ESP-IDF 5.5.x und LVGL 9. Pins stehen an genau einer Stelle, in `components/board`.

## Flash

| Bereich | Größe | Inhalt |
|---|---|---|
| Bootloader | bis 0x10000 | Partitionstabelle liegt bei `0x10000` |
| nvs | 48 KB | Einstellungen, Zugangsdaten |
| ota_0, ota_1 | je 6 MB | Zwei Firmware-Plätze |
| assets | 3,75 MB | Schriften, Hintergründe, Töne |
| coredump | 128 KB | Absturzbericht |

Auf die SD-Karte kommen Fotos, Musik und Mitschnitte. Das System muss auch ohne Karte starten.

Die Aufteilung lässt sich später **nur per USB** ändern. Sie muss also vor der ersten OTA-Version stimmen.

## Updates von GitHub

1. Ein Tag `v*` startet GitHub Actions. Der Lauf baut, signiert und legt das Image als Release-Datei ab. Bedienung und
   Schlüssel stehen in `docs/RELEASE.md`.
2. Das Display fragt `https://api.github.com/repos/Screase3D/SatinOS/releases/latest`. Dieser Weg liefert nur stabile
   Releases. Der Beta-Kanal liest `/releases` und nimmt auch Vorabversionen.
3. Es lädt das Image in den freien Platz, prüft die Signatur und startet neu.
4. Die neue Version testet sich selbst: Display, Touch, WLAN. Erst danach meldet sie sich als gültig. Sonst startet der
   Bootloader wieder die alte.

Stolpersteine:

- GitHub verlangt einen `User-Agent` und leitet den Download auf eine sehr lange Adresse um. Die HTTP-Puffer von
  `esp_https_ota` auf 4096 Byte stellen.
- Zertifikate über das Bündel von ESP-IDF prüfen (`esp_crt_bundle`), nicht ein einzelnes fest eintragen.
- Ohne Anmeldung sind 60 API-Anfragen pro Stunde erlaubt. Einmal täglich suchen reicht.
- Dateiname mit Chip-Generation, zum Beispiel `satinos-crowpanel9-p4rev1.bin`, damit nie das falsche Image geladen wird.
- Das Programm läuft aus dem PSRAM (`CONFIG_SPIRAM_XIP_FROM_PSRAM`), damit das Bild beim Schreiben in den Flash nicht
  stehen bleibt. Am Gerät mit einem echten Update noch zu prüfen.
- Nötige Optionen: `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE` und für Releases `CONFIG_SECURE_SIGNED_APPS_NO_SECURE_BOOT`.
  Der Signaturschlüssel liegt als GitHub-Secret und als eigene Sicherung offline. Geht er verloren, hilft nur noch USB.
  Kein Hardware-Secure-Boot: Das brennt Sicherungen im Chip und ist endgültig.

## Grafik

- Echtes Weichzeichnen in Echtzeit ist zu teuer. Jeder Hintergrund liegt deshalb zweimal als JPEG in der Firmware, scharf
  und weichgezeichnet, und wird beim Start ins PSRAM entpackt (je 1,8 MB).
- Jede Seite bekommt daraus beim Aufbau ein fertiges Hintergrundbild, in dem Glasflächen, Ränder, Schatten und Leuchten
  schon stecken. Es wird einmal beim Start gerechnet und bleibt im PSRAM (1,2 MB je Seite). Gerechnet wird in 24 Bit, danach mit Dithering auf 16 Bit. Gemessen am Startbildschirm: ein volles Bild
  dauert rund 80 ms statt 200 ms mit LVGL-Schatten, und die Schatten zeigen keine Stufen mehr.
- Grenze davon: Diese Glasflächen stehen fest. Für bewegtes Glas (Einblendungen, Listen) braucht es noch einen Weg.
- Der JPEG-Decoder des P4 erwartet den eingeschränkten Helligkeitsumfang (Y 16 bis 235). Normale JPEGs kommen zu dunkel
  heraus. `tools/assets/erzeugen.py` gleicht das aus. Für Fotos und die Bildübertragung vom PC ist das noch zu lösen.
- Dreh- und Kopierarbeit an die Grafikeinheit (PPA) und DMA2D geben, JPEG mit dem Hardware-Decoder öffnen.
- Ziel: 30 Bilder pro Sekunde bei Übergängen, Reaktion auf Tippen unter 100 ms. Messen, nicht schätzen.
- Schriften vorgerendert, große Ziffern nur mit den nötigen Zeichen. Schriften, Icons und Hintergründe erzeugt
  `tools/assets/erzeugen.py`, die Ergebnisse liegen eingecheckt in `components/ui/assets`.
- Bild vom Gerät holen: Mit `CONFIG_SATINOS_ENTWICKLUNG` schickt das Display auf das Zeichen `F` über J1 ein JPEG des
  sichtbaren Bilds. So lässt es sich direkt neben `design/screens` halten. In Releases ausschalten.

## WLAN

- Der ESP32-C6 hängt über `esp_hosted` am P4. Gemessen: Funkchip 5 s nach dem Einschalten bereit, Suche 2,5 s. Die
  Oberfläche wartet darauf nicht.
- Ab Werk startet `esp_hosted` das ganze Gerät neu, wenn der C6 ausfällt. Das ist abgeschaltet
  (`CONFIG_ESP_HOSTED_TRANSPORT_RESTART_ON_FAILURE`), das Display läuft dann ohne WLAN weiter.
- Zugangsdaten liegen in `nvs` auf dem P4, bis zu acht Netze. Sie sind dort **nicht verschlüsselt**: Wer das Gerät in der
  Hand hat, kann sie auslesen. Verschlüsseln ginge nur mit einem eFuse-Schlüssel, und der ist endgültig.

## Verbindung zum PC

| Aufgabe | Ansatz |
|---|---|
| Bild zum Display | Windows-Programm nimmt Monitor, Fenster oder Ausschnitt auf und schickt JPEG-Bilder. Das Display öffnet sie mit dem Hardware-Decoder |
| Weg | USB zuerst (J16, High Speed), danach WLAN. Dasselbe Bildformat für beide |
| Echter Zusatzmonitor | Windows braucht dafür einen virtuellen Monitor, zum Beispiel [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver) (bietet signierte Pakete). Das eigene Programm überträgt dessen Bild |
| Touch und Tasten an den PC | USB-HID, kein Treiber nötig |
| Spielwerte | [Pixel-Monitor](https://github.com/Screase3D/Pixel-Monitor) liest GPU- und CPU-Werte schon aus und taugt als Vorlage |

> [!WARNING]
> **Den fertigen Windows-Treiber aus Espressifs Beispiel `usb_extend_screen` nicht installieren.** Espressif warnt selbst
> davor: Das Paket trägt fremde Test-Zertifikate als vertrauenswürdig ein und schaltet die automatische Aktualisierung
> der Stammzertifikate ab ([Warnung und Hilfe zum Entfernen](https://github.com/espressif/esp-iot-solution/blob/master/examples/usb/device/usb_extend_screen/windows_driver/README.md)).
> Der Firmware-Teil des Beispiels ist davon nicht betroffen und als Vorlage gut: Bild, Touch und Ton über ein Kabel,
> laut Espressif 1024 × 600 mit 60 Bildern pro Sekunde auf dem P4.

Zum Vergleich per WLAN: [esp32-video-stream](https://github.com/dmatking/esp32-video-stream) nennt 30 Bilder pro Sekunde
auf einem P4-Board mit 1024 × 600.

Das Pult sendet normale Tastendrücke. Makros mit mehreren Aktionen können Anti-Cheat-Systeme auslösen, deshalb je Profil
abschaltbar machen.

## Zum Nachlesen

- [esp-brookesia](https://github.com/espressif/esp-brookesia): Oberfläche mit App-Verwaltung, Elecrows Werksfirmware baut
  darauf auf
- [ESP32_P4_Launcher](https://github.com/giltal/ESP32_P4_Launcher): startet Programme von der SD-Karte
- [OTA-Doku für den ESP32-P4](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32p4/api-reference/system/ota.html)
