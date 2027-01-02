# Architektur

Vorschlag aus der Entwurfsphase. Was davon fest entschieden ist, steht in `CLAUDE.md`.

## Aufbau

```
components/board     Pins, Display, Touch, Licht, Ton, SD, Akku
components/ui        Design-Werte, Karten, Leiste, Tastatur, Hintergründe
components/system    Einstellungen (NVS), WLAN, Uhrzeit, Ton, Speicher, Mitteilungen, Netzwerk, Updates
components/minimp3   MP3-Decoder
main/                Nur der Start
tools/simulator      Oberfläche am PC bedienen und prüfen
windows/             Programm für den PC (C++, eine .exe ohne Installation)
```

Eine App ist eine Datei `components/ui/ui_<name>.c` mit einer Funktion, die die Seite aufbaut. Eingetragen wird sie in
`ui_leiste.c` (Tabelle `SEITEN`) und `ui_apps.c`. Beim Verlassen löscht LVGL die Seite samt Timern. Was weiterlaufen soll
(Wecker, Erinnerungen, Musik), hängt am Sekundentakt in `ui_dienst.c` oder an einem eigenen Task in `components/system`.

Basis: ESP-IDF 5.5.x und LVGL 9. Pins stehen an genau einer Stelle, in `components/board`.

## Flash

| Bereich | Größe | Inhalt |
|---|---|---|
| Bootloader | bis 0x10000 | Partitionstabelle liegt bei `0x10000` |
| nvs | 48 KB | Einstellungen, Zugangsdaten |
| ota_0, ota_1 | je 6 MB | Zwei Firmware-Plätze |
| assets | 3,75 MB | Interner Speicher (LittleFS) unter `/daten`: Notizen, Termine, Aufgaben, Wecker, Aufnahmen. Der Name ist historisch und per OTA nicht zu ändern |
| coredump | 128 KB | Absturzbericht |

Auf die SD-Karte (`/sd`) kommen Musik, Aufnahmen und Sicherungen. Das System muss auch ohne Karte starten.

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
  schon stecken. Die letzten zehn bleiben im PSRAM (je 1,2 MB), Seiten mit gleicher Aufteilung teilen sich eins. Deshalb
  für neue Seiten zuerst `UI_KARTE_GANZ`, `UI_KARTE_LINKS` und `UI_KARTE_RECHTS` nehmen. Gerechnet wird in 24 Bit, danach mit Dithering auf 16 Bit. Gemessen am Startbildschirm: ein volles Bild
  dauert rund 80 ms statt 200 ms mit LVGL-Schatten, und die Schatten zeigen keine Stufen mehr.
- Grenze davon: Diese Glasflächen stehen fest. Bewegtes (Einblendungen, Rückfragen) ist deshalb deckend.
- Listen legen nur so viele Zeilen an, wie ins Bild passen (`ui_liste.c`), und füllen sie beim Rollen neu. Tausend
  Musiktitel kosten damit so viel wie zehn.
- Texte nur über `ui_text_setzen` ändern. Es zeichnet nur, wenn sich wirklich etwas geändert hat. Im Leerlauf soll eine
  Seite nichts zeichnen, der Simulator gibt die Bildpunkte je Sekunde aus.
- Der JPEG-Decoder des P4 erwartet den eingeschränkten Helligkeitsumfang (Y 16 bis 235). Normale JPEGs kommen zu dunkel
  heraus. `tools/assets/erzeugen.py` gleicht das aus. Für Fotos gilt der eigene Dekoder (nächster Abschnitt), Bilder
  vom PC kommen schon im passenden Umfang an (`docs/PC-PROTOKOLL.md`).
- „Bild drehen“: Das Panel kann es nicht. LVGL zeichnet dann aufrecht in einen eigenen Puffer (1,2 MB), die PPA kopiert das
  geänderte Band verdreht in das unsichtbare Bild (`board_bild.c`). Ungedreht kostet es nichts.
- Eigenes Foto als Hintergrund: einmal auf 1024 × 600 zugeschnitten als `/daten/hintergrund.jpg`. Die weiche Fassung wird
  beim Laden gerechnet, danach ist es ein Hintergrund wie jeder andere.
- Dreh- und Kopierarbeit an die Grafikeinheit (PPA) und DMA2D geben, JPEG mit dem Hardware-Decoder öffnen.
- Ziel: 30 Bilder pro Sekunde bei Übergängen, Reaktion auf Tippen unter 100 ms. Messen, nicht schätzen.
- Schriften vorgerendert, große Ziffern nur mit den nötigen Zeichen. Schriften, Icons und Hintergründe erzeugt
  `tools/assets/erzeugen.py`, die Ergebnisse liegen eingecheckt in `components/ui/assets`.
- Bild vom Gerät holen: Mit `CONFIG_SATINOS_ENTWICKLUNG` schickt das Display auf das Zeichen `F` über J1 ein JPEG des
  sichtbaren Bilds. So lässt es sich direkt neben `design/screens` halten. In Releases ausschalten.

## Bilder und lange Arbeit

- `sys_bild.c` liest JPEG (normal und progressiv, mit EXIF-Lage), PNG und BMP zeilenweise und verkleinert dabei. Ein Foto
  mit 12 Megapixeln liegt so nie ganz im Speicher (Ausnahme: progressive JPEGs, die brauchen ihre Koeffizienten). Der
  Dekoder in Hardware kann weder progressiv noch große Bilder in Streifen, und seine Farben stimmen nicht.
- `sys_lader.c` rechnet in einem eigenen Task mit niedriger Priorität auf Kern 0. Die Oberfläche bestellt über `ui_bild.c`
  und bekommt das Ergebnis im LVGL-Task. Wer weiterblättert, bricht den alten Auftrag ab.
- Fotos öffnen in zwei Schritten: erst die Vorschau, groß gezogen, dann das scharfe Bild. Das nächste und das vorige Foto lädt die
  App im Voraus. Was von der SD-Karte länger als 250 ms braucht, legt der Lader verkleinert unter `SatinOS/.vorschau` auf die
  Karte, beim nächsten Mal kommt es von dort. Höchstens 2048 Dateien, danach werden alte überschrieben.
- Kopieren, Verschieben, Löschen: `sys_speicher_arbeit()`, ebenfalls ein eigener Task. Gleicher Name am Ziel ergibt
  „Name (2)“, überschrieben wird nie. `make bilddatei` im Simulator prüft beides, auch mit beschädigten Dateien.

## Touch

- Der GT911 meldet sich über INT, ein eigener Task auf Kern 0 (`board_touch.c`) holt jede Messung sofort ab. Bis v0.2 las
  der LVGL-Task selbst, kurze Tipper während eines Seitenaufbaus gingen dabei verloren.
- Die Schlange zwischen Task und Oberfläche fasst Bewegungen zusammen, schluckt aber nie ein Auflegen oder Loslassen. Setzt
  der Kontakt unter 25 ms aus, gilt der Finger als liegen geblieben. Ein zweiter Finger lenkt nicht ab.
- Korrektur je Achse mit Faktor und Versatz. Ab Werk gilt der gemessene Versatz (5 px nach links, 3 px nach oben), die
  Kalibrierung auf neun Kreuze rechnet eine Ausgleichsgerade.
- `ui_finger.c`: Wer bis 24 px neben ein Element tippt, erwischt das nächste. Bis 8 px Verrutschen bleibt ein Tipp ein Tipp.
  Was vor dem Zeichnen einer neuen Seite aufgelegt wurde, löst auf ihr nichts aus.
- Regeln für neue Elemente: mindestens 52 px hoch, `ui_bei_tipp` benutzen, nicht auf `PRESSED` reagieren, wenn die Fläche in
  einem Rollfeld liegt. Hat eine Zeile nur ein Bedienelement, reagiert die ganze Zeile.

## Zugriff aus dem Browser

- `sys_web.c` mit `esp_http_server`, die Seite liegt als eine Datei in `components/system/web`. Ausprobieren am PC:
  `make web && bau/web` in `tools/simulator`.
- Läuft nur, wenn eingeschaltet, und schaltet sich nach 30 Minuten Ruhe ab. Der Code steht nur am Display, nach fünf falschen
  Versuchen ist eine Minute Pause. Danach gilt ein zufälliges Cookie, höchstens vier Browser zugleich.
- Die Verbindung ist **nicht verschlüsselt** (HTTP). Wer im selben Netz mithört, sieht Code und Inhalte. Das steht auf der
  Seite am Gerät. Erreichbar sind nur `/daten` und `/sd`, WLAN-Passwörter und PIN liegen woanders (NVS).
- Das Bildschirmbild kommt aus dem Hardware-JPEG-Encoder, kurz nach dem Kopieren ist die Oberfläche wieder frei.

## Terminal

- `sys_vt.c` ist ein eigener Emulator für `xterm-256color` in reinem C, ohne LVGL und ohne FreeRTOS. Verglichen mit tmux:
  vim, nano, less, top und verschachteltes tmux sehen gleich aus.
- `sys_terminal.c` hält **eine** Sitzung in einem eigenen Task (Kern 0, 16 KB Stack, am PC gemessener Bedarf rund 9 KB). Sie
  läuft weiter, wenn man die App verlässt. Verlauf: 1000 Zeilen im PSRAM.
- `ui_terminal.c` vergleicht alle 33 ms Zeile für Zeile und zeichnet nur geänderte. Im Leerlauf zeichnet es nichts.
- SSH kommt aus `components/libssh2` (1.11.1, BSD-Lizenz, siehe `COPYING`) mit mbedTLS. Abweichungen vom Original: eigene
  `libssh2_config.h` und eine Zeile in `mbedtls.c`, ohne die private EC-Schlüssel aus dem Speicher abgelehnt werden.
- mbedTLS kann kein ed25519 und kein curve25519. Der Server braucht deshalb einen ECDSA- oder RSA-Hostschlüssel und
  `ecdh-sha2-nistp256` oder eine DH-Gruppe. Das ist bei OpenSSH und dropbear die Voreinstellung.
- Der Schlüssel des Servers wird beim ersten Mal bestätigt und gemerkt. Ist er später ein anderer, warnt die Seite und
  verbindet erst nach Zustimmung.
- Serverliste, gespeicherte Passwörter und der eigene Schlüssel (ECDSA P-256) liegen **unverschlüsselt** im NVS, im Bereich
  `ssh`. Über den Browserzugriff und in der Sicherung auf der SD-Karte sind sie nicht enthalten.
- Gespeicherte Befehle stehen in `befehle.txt` im internen Speicher, eine Zeile je Befehl.

## Suche

`ui_suche.c` baut beim Öffnen ein Verzeichnis im PSRAM auf und gibt es beim Verlassen frei. Dateien und Notizen liest es in
Häppchen von höchstens 6 ms, damit das Tippen nicht stockt. Grenzen: 3000 Einträge, 2 MB Text. Neue Einstellungszeilen
gehören in die Tabelle `EINSTELLUNG` in `ui_einstellungen.c`. Der Simulator prüft, ob jeder Eintrag dort wirklich steht.

## Diagnose

- `sys_protokoll.c` schreibt das Log in einen Ring im PSRAM mit. Die letzten 3000 Byte liegen zusätzlich in einem Bereich, der
  einen Neustart übersteht. Nach einem Absturz kommt daraus und aus dem Coredump `/daten/absturz.txt`.
- „Bericht speichern“ legt alles in eine Textdatei. Sie enthält WLAN-Namen und Adressen aus dem Log, also nicht ins Repo damit.

## Ton

- Ein Task auf Kern 0 mischt Töne und Musik und schreibt sie auf I2S. Ohne Ton ist die Ausgabe ganz aus.
- Wecker haben eine eigene Lautstärke (ab Werk 70 %), auch wenn das Gerät stumm ist. Der Timer klingelt mindestens mit 40 %.
- Aufnahmen sind WAV mit 16 kHz, mono. Intern bleibt immer ein halbes Megabyte frei.

## Sicherheit

- Die PIN sperrt die Oberfläche nach jedem Ruhemodus, auf Wunsch erst nach 5 bis 30 Minuten. Gespeichert ist nur ein gesalzener Streuwert. Die Daten selbst sind
  **nicht verschlüsselt**, das steht auch so in den Einstellungen.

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
| Bild zum Display | Gebaut: Das Windows-Programm nimmt einen Monitor auf und schickt JPEG-Bilder. Das Display öffnet sie mit dem Hardware-Decoder |
| Weg | Gebaut: USB (J16, High Speed) und WLAN, dasselbe Protokoll für beide (`docs/PC-PROTOKOLL.md`) |
| Messwerte | Gebaut: Auslastung, Takt, Speicher, Netz, Laufwerke, dazu Temperatur und Leistung von NVIDIA-Karten |
| Zusatzmonitor | Gebaut: Den Monitor stellt der [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver) (MIT, signiert), den der Nutzer selbst installiert. `zusatz.cpp` trägt dort 1024 × 600 ein und schaltet ihn ein und aus |
| Touch und Tasten an den PC | Gebaut: über dasselbe Protokoll statt USB-HID, damit es auch im WLAN geht. Das Programm gibt Finger, Maus und feste Tasten an Windows weiter |
| Später: Spielwerte | [Pixel-Monitor](https://github.com/Screase3D/Pixel-Monitor) liest GPU- und CPU-Werte schon aus und taugt als Vorlage |

**Am Display.** `sys_pc.c` hält den Stand und die Puffer, `sys_pc_usb.c` und `sys_pc_netz.c` sind die Wege, `sys_pc_jpeg.c` der
Decoder. Die Puffer (je zwei für JPEG und fertiges Bild, zusammen 3,5 MB) gibt es nur, solange das Bild zu sehen ist. Liegt nichts über dem Bild, bringt
es `board_bild_direkt()` per PPA an LVGL vorbei auf den Schirm. Sonst zeichnet LVGL es mit dem Prozessor, das ist deutlich langsamer.

**Tempo.** Gemessen mit v0.6 am Gerät: rund 15 Bilder je Sekunde bei schneller Bewegung, Monitor 3440 × 1440. Vermutete
Bremsen, in 0.7 angegangen, Wirkung am Gerät noch nicht gemessen:

- TinyUSB nahm je Übertragung nur 512 Byte an. `CFG_TUD_VENDOR_RX_NEED_ZLP=1` (`CMakeLists.txt`) macht daraus 8 KB. Dafür muss der PC
  jede Übertragung mit einem kurzen Paket beenden (`SHORT_PACKET_TERMINATE` in `weg.cpp`).
- LVGL malte jedes Bild mit dem Prozessor, siehe oben.
- Der PC schickte über USB immer volle Güte. Jetzt regelt er auf beiden Wegen Güte und Farbauflösung, in Ruhe kommt ein scharfes Bild nach.
  In 0.7.0 pulsierte dadurch am Gerät das ganze Bild, wenn sich einmal je Sekunde eine Kleinigkeit änderte. Seit 0.7.1 gibt es weniger Güte
  nur in anhaltender Bewegung (`bewegt()` in `sitzung.cpp`).

**Am PC.** `windows/` ist reines Win32 mit C++20 und braucht keine Laufzeit dazu. Aufnahme über DXGI Desktop Duplication, verkleinert
wird auf der Grafikkarte, GDI ist der Ausweichweg. Der JPEG-Encoder ist ein eigener mit SSE2 (am Bau-Rechner 1,4 bis 4,4 ms je
Bild). Messwerte kommen von PDH, D3DKMT und NVML.

- **CPU-Temperatur fehlt mit Absicht.** Windows gibt sie nur über einen Kernel-Treiber her. Solche Treiber sind ein
  Sicherheitsrisiko und stören Anti-Cheat.
- **SmartScreen.** Die .exe trägt kein Zertifikat, Windows warnt deshalb nach dem Herunterladen im Browser. Seit 2024 hilft dagegen auch ein
  gekauftes Zertifikat nicht sofort, der Ruf wächst erst mit der Zahl der Nutzer. Deshalb hält sich das Programm selbst aktuell:
  `update.cpp` lädt neue Versionen direkt, prüft sie und tauscht sich aus. Solche Dateien tragen keine Internet-Markierung,
  die Warnung kommt also nur beim allerersten Mal. Übernommen wird nur, was mit dem Schlüssel der Firmware unterschrieben ist
  (RSA-PSS über Name, Version und SHA-256, Datei `SatinOS.exe.sig`) und neuer ist als die laufende Version.
- Finger kommen über `InjectTouchInput` an, klappt das nicht, über die Maus. Fenster mit Administratorrechten nehmen beides nicht an,
  das ist eine Schutzgrenze von Windows.
- Der Zusatzmonitor braucht einmal Administratorrechte, um die Auflösung einzutragen (`SatinOS.exe --zusatz`). Ein- und Ausschalten geht danach ohne.
- Kopiergeschützte Videos bleiben in der Aufnahme schwarz, das macht Windows so.
- `SatinOS.exe --selbsttest bericht.txt` prüft Aufnahme, Shader, Encoder, Messwerte, Verschlüsselung, Unterschrift, Finger und Maus ohne Display. Das läuft bei
  jedem Push auf einem Windows-Server von GitHub.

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
