# SatinOS: Übergabe

Eigenes Betriebssystem für das Elecrow CrowPanel Advanced 9" (ESP32-P4, Platine V1.2, ohne Kamera, 1024 × 600).
Stand: Etappe 0 gemessen, Etappe 1 in Arbeit. Was fertig ist, steht in `docs/ETAPPEN.md`.

Sprache mit dem Nutzer: Deutsch, direkt und technisch genau. Er hat viel Erfahrung mit ESP32, 3D-Druck und Heimserver.

## Zuerst lesen

- `docs/HARDWARE.md`: Pins, Zeiten, Stolpersteine. **Chip-Revision vor dem ersten Build prüfen.**
- `docs/ETAPPEN.md`: Reihenfolge und Abnahmen
- `docs/ARCHITEKTUR.md`: Flash, Updates, Grafik, WLAN, PC-Verbindung
- `docs/RELEASE.md`: Versionen veröffentlichen, Signaturschlüssel
- `design/README.md`: Bildschirme und Regeln

## Vom Nutzer entschieden

- Vollwertiges, eigenständiges OS mit vielen Einstellungen und Funktionen. Es muss ohne PC nützlich sein.
- Zusätzlich per USB mit dem PC verbunden.
- Schwerpunkte: Bildschirm teilen, Cyberdeck-Tools, Hilfen beim Gaming.
- Modernes, grafisch anspruchsvolles Design. Der Entwurf in `design/` ist die Vorlage.
- **Keine** Apps für Würfel, Hexapod oder Drum-Pads.
- Updates per OTA aus den Releases dieses Repos.
- Name: SatinOS. Repo öffentlich.

## Vorschläge, noch nicht bestätigt

Bei Abweichungen kurz nachfragen: ESP-IDF 5.5.x mit LVGL 9, Ordneraufbau, signierte Images, Virtual Display Driver für den
Zusatzmonitor, Reihenfolge der Etappen ab Etappe 2, Lizenz (noch keine gewählt).

## Arbeitsregeln

- **Nichts als getestet bezeichnen, was nicht auf dem Gerät lief.** Kompiliert ist nicht getestet.
- Der Entwurf ist verbindlich. Maße aus `design/prototype/*.html` übernehmen und das Ergebnis neben `design/screens/*.jpg`
  halten. Was auf dem Gerät nicht geht, ansprechen statt still vereinfachen.
- Keine erfundenen Werte auf dem Display. Fehlt eine Quelle, bleibt das Feld weg oder zeigt einen Strich. Das gilt
  besonders für den Akkustand, siehe `docs/HARDWARE.md`.
- `partitions.csv` nach v0.1 nicht mehr ändern. Das geht nicht per OTA.
- Keine Zugangsdaten, Schlüssel oder Adressen aus dem Heimnetz ins Repo. Es ist öffentlich.
- Keine eFuses brennen (Secure Boot, Flash-Verschlüsselung, HMAC-Schlüssel) ohne ausdrückliches Ja. Das ist endgültig.
- Espressifs fertigen Windows-Treiber für `usb_extend_screen` nicht installieren und nicht empfehlen. Begründung in
  `docs/ARCHITEKTUR.md`.
- Widerspricht ein Messwert der Doku, gilt der Messwert. Doku im selben Commit nachziehen.

## Technische Leitplanken

- Pins nur in `components/board`, Farben und Abstände nur in `components/ui` aus `design/tokens.json`.
- Kein Weichzeichnen in Echtzeit, sondern vorberechnete weiche Hintergründe.
- Große Puffer ins PSRAM. `CONFIG_ESP_HOSTED_MEMPOOL_PREFER_SPIRAM=y` ist Pflicht.
- Das System startet auch ohne SD-Karte, ohne WLAN und ohne PC.
- Jede App gibt beim Schließen ihren Speicher vollständig frei.

## Bauen ohne Rechner

GitHub Actions baut jeden Push (`.github/workflows/firmware.yml`). Sitzungen in der Cloud pushen ihren Zweig und lesen dort das
Ergebnis. Versionen herausgeben: `docs/RELEASE.md`. Ein grüner Lauf heißt nur „baut“, nicht „am Gerät getestet“.

- Aus der Cloud ist das Gerät nicht erreichbar. Getestet wird mit einer Beta-Version, die der Nutzer am Display über
  Einstellungen > Updates (Kanal Beta) installiert. Was er zurückmeldet, zählt als Messwert.
- Releases sind öffentlich: nur nach ausdrücklichem Ja des Nutzers auslösen.
- Commits mit GitHub-noreply-Adresse anlegen, nie mit einer echten E-Mail-Adresse.
- `dependencies.lock` und die Version der Komponentenverwaltung in `firmware.yml` gehören zusammen (derzeit 2.5.3).

## Bauen unter Windows

Repo in einen kurzen Pfad ohne Leerzeichen klonen, zum Beispiel `C:\dev\SatinOS`.

```
idf.py set-target esp32p4
idf.py build
idf.py -p COMx flash monitor
```

Nur ein Programm kann den COM-Port halten. Mit angestecktem Akku RESET drücken, wenn das Werkzeug auf den Chip wartet.

## Rund ums Gerät

Es gibt ein 3D-gedrucktes Gehäuse mit Kickstand und Platz für einen LiPo 505060 (rund 2000 mAh). Im Akkubetrieb ist die
Helligkeit der größte Verbraucher, deshalb dort begrenzen. Temperatur und Ladezustand überwacht die Firmware bisher nicht.
