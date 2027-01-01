# Etappen

Jede Etappe endet mit einer Abnahme **am Gerät**. Erst dann gilt sie als fertig. Ab Etappe 1 kommt jede weitere Version
per OTA.

## 0. Gerät kennenlernen

- [x] Chip-Revision auslesen und in `docs/HARDWARE.md` eintragen
- [x] Flash sichern (Werksfirmware war schon durch ein eigenes Projekt ersetzt)
- [x] ESP-IDF 5.5.x unter Windows einrichten, Hello World flashen, Log lesen
- [x] I2C-Scan auf GPIO 45/46: Welche Adressen antworten außer dem Touch? Entscheidet über die Akkuanzeige
- [x] Version der C6-Firmware auslesen
- [ ] Mit angestecktem Akku prüfen, was Adresse 0x2F liefert

**Abnahme:** Die offenen Fragen in `docs/HARDWARE.md` sind beantwortet, Ergebnisse samt Log eingetragen.

## 1. Start, WLAN, Update (v0.1)

- [x] Display, Touch, Hintergrundlicht, LVGL (am Gerät geprüft, Messwerte in `docs/HARDWARE.md`)
- [ ] Hintergründe, Schriften, Leiste, Karten nach `design/` (Startbildschirm und Einstellungen laufen am
  Gerät. Drei weitere Hintergründe folgen mit ihren Bereichen)
- [ ] Startbildschirm mit echter Uhrzeit, Ruhemodus (Uhrzeit über das Netz läuft am Gerät. Ruhemodus mit Einstellung
  „Ausschalten nach“ ist gebaut, aber nur am PC gerendert und mit dem Entwurf verglichen, am Gerät noch nicht. Der
  Druckfortschritt kommt mit seiner Quelle, die Kachel zum Öffnen mit dem Schnellzugriff in Etappe 3)
- [ ] Einstellungen: WLAN (mit Bildschirmtastatur), Anzeige, System (läuft am Gerät, auch das
  Verbinden und die automatische Anmeldung nach einem Neustart)
- [x] GitHub Actions baut und signiert bei jedem Tag (erstes Release: v0.1.0-beta.1)
- [ ] Update suchen, laden, installieren, zurückkehren (v0.1.0-beta.1 kam am 2027-01-01 per
  OTA aufs Gerät. Selbsttest und Rückkehr nach Absturz und nach Neustart in der Probezeit am Gerät geprüft, dafür per USB
  eingespielt. Offen: kaputte Version per OTA, Strom ziehen beim Laden, Knopf „Zur vorherigen Version“, nachts
  installieren)

**Abnahme:** v0.1.1 kommt per OTA an. Eine absichtlich kaputte Testversion startet nicht, und das Display kehrt von selbst
zur vorherigen zurück. Strom ziehen während des Ladens schadet nicht.

## 2. Messung Bildübertragung

Das größte technische Risiko, deshalb früh und noch ohne schöne Oberfläche.

- [ ] JPEG-Bilder vom PC per USB anzeigen, Bildrate und Verzögerung messen
- [ ] Dasselbe per WLAN
- [ ] Entscheidung zu Bildformat und virtuellem Monitor in `docs/ARCHITEKTUR.md` festhalten

**Abnahme:** Messwerte stehen in der Doku. Ziel: mindestens 30 Bilder pro Sekunde per USB.

## 3. Vollständiges System

- [ ] Alle zehn Einstellungsbereiche, Design mit Live-Vorschau, Schnellzugriff
- [ ] Mitteilungen, App-Bibliothek, App-Wechsler, Ersteinrichtung
- [ ] Uhr, Notizen, Dateien, Musik

**Abnahme:** Das Display ist eine Woche ohne PC im Alltag nutzbar und läuft dabei ohne Neustart durch.

## 4. Bildschirm teilen

- [ ] Windows-Programm mit Auswahl: ganzer Bildschirm, Fenster, Ausschnitt
- [ ] Touch an den PC, Zusatzmonitor, Pi Deck und Server per VNC

## 5. Gaming

- [ ] Spielübersicht mit echten Werten, Pult mit Profilen, Boss-Timer, Lautstärke je Programm

## 6. Cyberdeck-Tools

- [ ] Terminal (SSH), Netzwerk-Scan, Funkanalyse, serieller Monitor, I2C-Scanner, MQTT, PC aufwecken

## 7. Weitere Apps und Assistent

- [ ] Kalender, Aufgaben, Rechner, Wetter, Webradio, Fotos, Sprachmemo, Lesen, Nachrichten
- [ ] Assistent, zuerst über den Heimserver
