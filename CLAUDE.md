# SatinOS: Übergabe

Eigenes Betriebssystem für das Elecrow CrowPanel Advanced 9" (ESP32-P4, Platine V1.2, ohne Kamera, 1024 × 600).
Stand: v0.6 (Bildschirm und Messwerte vom Windows-PC) läuft am Gerät. v0.7 (PC bedienen, Zusatzmonitor, schnelleres Bild)
wartet auf den Test am Gerät. Was fertig ist, steht in `docs/ETAPPEN.md`.

Sprache mit dem Nutzer: Deutsch, direkt und technisch genau. Er hat viel Erfahrung mit ESP32, 3D-Druck und Heimserver.

## Zuerst lesen

- `docs/HARDWARE.md`: Pins, Zeiten, Stolpersteine. **Chip-Revision vor dem ersten Build prüfen.**
- `docs/ETAPPEN.md`: Reihenfolge und Abnahmen
- `docs/ARCHITEKTUR.md`: Flash, Updates, Grafik, WLAN, PC-Verbindung
- `docs/PC-PROTOKOLL.md`: wie Display und Windows-Programm miteinander reden
- `docs/RELEASE.md`: Versionen veröffentlichen, Signaturschlüssel
- `design/README.md`: Bildschirme und Regeln

## Vom Nutzer entschieden

- Vollwertiges, eigenständiges OS mit vielen Einstellungen und Funktionen. Es muss ohne PC nützlich sein.
- Zusätzlich per USB mit dem PC verbunden.
- Schwerpunkte: Bildschirm teilen, Cyberdeck-Tools, Hilfen beim Gaming.
- Modernes, grafisch anspruchsvolles Design. Der Entwurf in `design/` war die Anfangsidee und ist nicht bindend: bauen,
  was sinnvoll ist.
- Das OS steht, jetzt kommt der PC dazu: klein anfangen (Bildschirm, Messwerte), dann Schritt für Schritt mehr. Was als
  Nächstes kommt, mit dem Nutzer klären.
- Vorerst keine Integrationen mit fremden Diensten (Smarthome, Drucker und Ähnliches).
- Immer auf Leistung und Speicher des ESP achten.
- Alles immer auch nach `main` pushen. Releases dürfen ohne Rückfrage raus, der Nutzer ist der einzige Anwender.
- **Keine** Apps für Würfel, Hexapod oder Drum-Pads. Auch keine Spiele und kein Malprogramm, auf Wichtiges konzentrieren.
- Laufend an Bedienbarkeit und Aufbau der Oberfläche arbeiten. Regeln für Trefferflächen: `docs/ARCHITEKTUR.md`, Touch.
- Updates per OTA aus den Releases dieses Repos.
- Name: SatinOS. Repo öffentlich.

## Vorschläge, noch nicht bestätigt

Bei Abweichungen kurz nachfragen: ESP-IDF 5.5.x mit LVGL 9, Ordneraufbau, signierte Images, Virtual Display Driver für den
Zusatzmonitor, Reihenfolge der Etappen ab Etappe 2, Lizenz (noch keine gewählt).

## Arbeitsregeln

- **Nichts als getestet bezeichnen, was nicht auf dem Gerät lief.** Kompiliert ist nicht getestet.
- Änderungen am PC-Protokoll auf beiden Seiten machen und mit `make pc` prüfen: `tools/simulator/README.md`.
- Jede Änderung an der Oberfläche im Simulator bedienen und ansehen, bevor sie rausgeht: `tools/simulator/README.md`.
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
- Release aus der Cloud: `docs/RELEASE.md`, Abschnitt „Eine Version herausgeben“. Danach prüfen, ob es wirklich erschienen ist.
- Commits mit GitHub-noreply-Adresse anlegen, nie mit einer echten E-Mail-Adresse.
- `dependencies.lock` und die Version der Komponentenverwaltung in `firmware.yml` gehören zusammen (derzeit 2.5.3).

## Programm für Windows

`make -C windows -j8` baut unter Linux mit MinGW (`g++-mingw-w64-x86-64-posix`) eine `SatinOS.exe`. Jedes Release enthält sie samt
Unterschrift `SatinOS.exe.sig`, mit der sich das Programm selbst aktualisiert. Ein anderer Signaturschlüssel muss auch in `windows/update.cpp`.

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
