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
- [x] Startbildschirm mit echter Uhrzeit, WLAN mit Bildschirmtastatur, automatische Anmeldung (am Gerät geprüft)
- [x] GitHub Actions baut und signiert jede Version (erstes Release: v0.1.0-beta.1)
- [ ] Update suchen, laden, installieren, zurückkehren (v0.1.0-beta.1 kam am 2027-01-01 per
  OTA aufs Gerät. Selbsttest und Rückkehr nach Absturz und nach Neustart in der Probezeit am Gerät geprüft, dafür per USB
  eingespielt. Offen: kaputte Version per OTA, Strom ziehen beim Laden, Knopf „Zur vorherigen Version“, nachts
  installieren)

**Abnahme:** v0.1.1 kommt per OTA an. Eine absichtlich kaputte Testversion startet nicht, und das Display kehrt von selbst
zur vorherigen zurück. Strom ziehen während des Ladens schadet nicht.

## 2. Eigenständiges System (v0.2)

Vom Nutzer vorgezogen: erst das OS, der PC kommt danach. Alles hier ist gebaut und im Simulator (`tools/simulator`) bedient
und angesehen. v0.2.0-beta.1 läuft am Gerät, Rückmeldung des Nutzers: „funktioniert schon sehr gut“, aber der Touch reagierte
manchmal nicht oder ungenau (siehe Etappe 3). Einzelne Punkte sind noch nicht rückgemeldet, deshalb ohne Haken.

- [ ] Ruhemodus mit Termin und Wecker, eigene Helligkeit, Display ganz aus, Nachtruhe
- [ ] Startbildschirm, App-Übersicht, Schnellzugriff, Mitteilungen mit Einblendung
- [ ] Uhr: Wecker, Timer, Stoppuhr, Weltuhr
- [ ] Kalender mit Wiederholung und Erinnerung, Aufgaben, Notizen, Rechner
- [ ] Musik von der SD-Karte, Rekorder mit dem eingebauten Mikrofon
- [ ] Dateien: intern und SD-Karte, ansehen, umbenennen, kopieren, löschen
- [ ] Zehn Einstellungsbereiche: WLAN, Anzeige, Design, Ton, Mitteilungen, Datum und Zeit, Sicherheit, Speicher, Updates,
  System
- [ ] PIN, Sicherung auf SD-Karte und zurück, Werkseinstellungen
- [ ] Tools: Auslastung, WLAN-Kanäle, Ping, Geräte im Netz, offene Dienste, PC aufwecken, I2C-Suche

Am Gerät zuerst prüfen, weil im Simulator nicht zu sehen:

1. Lautsprecher: Lautstärke, Knacken, Musik während man durch Seiten wechselt
2. Mikrofon: Pegel und Rauschen
3. SD-Karte: einstecken, auswerfen, im Betrieb ziehen
4. Bild drehen: Bild und Touch
5. Dauer der Seitenwechsel und freier schneller Speicher (Tools > System)
6. Erster Start nach dem Update: Der interne Speicher wird dabei einmal angelegt

**Abnahme:** Das Display ist eine Woche ohne PC im Alltag nutzbar und läuft dabei ohne Neustart durch.

## 3. Rund ums System

v0.4.0-beta.1 (enthält 0.3) läuft am Gerät. Rückmeldung des Nutzers: „läuft schon sehr gut“, Touch besser, Zugriff aus dem
Browser funktioniert, die SD-Karte wird erkannt. Gemeldeter Fehler: Bei „Bild drehen“ drehte sich nur der Touch (behoben in
0.5, siehe `docs/HARDWARE.md`). Ohne Haken steht, was nicht ausdrücklich rückgemeldet ist.

Aus v0.3.0-beta.1:

- [x] Touch: eigene Abfrage, Werkskorrektur, Kalibrierung, Fangbereich (`docs/ARCHITEKTUR.md`, Abschnitt Touch)
- [ ] Gerätetest, Protokoll, Absturzbericht, Stiftleiste J7 schalten und messen
- [x] Zugriff aus dem Browser: Bildschirm ansehen und bedienen
- [ ] Zugriff aus dem Browser: Dateien, Notizen, Bericht
- [ ] Abenddimmung, Wecker mit eigener Lautstärke, gespeicherte und verborgene Netze

Aus v0.4.0-beta.1:

- [ ] Terminal: SSH (am PC gegen OpenSSH und dropbear geprüft), Anmeldung mit Passwort und Schlüssel, Kurzbefehle
- [ ] Serielle Konsole an J2 und J10
- [ ] Suche über alles, Ersteinrichtung

Am Gerät zuerst prüfen: Dauer der Anmeldung per SSH, Tempo bei viel Ausgabe (`journalctl`), freier schneller Speicher
während einer Sitzung, WLAN-Abriss mitten in der Sitzung, serielle Konsole an einem zweiten ESP32.

Mit v0.5.0-beta.1 gebaut und am PC geprüft, **am Gerät noch nicht gelaufen**:

- [ ] Bild drehen per PPA
- [ ] Fotos: Alben, Vollbild, Vergrößern, Diashow
- [ ] Dateien: mehrere auf einmal, Verschieben, Ordner, Fortschritt, Texte bearbeiten
- [ ] Eigener Hintergrund, freie Akzentfarbe, Startseite, Leiste, Reihenfolge der Apps, Ruhemodus-Stile
- [ ] Bildschirmfoto, WLAN als QR-Code, Updates in den Einstellungen

Am Gerät zuerst prüfen: Bild und Touch gedreht, auch bei Animationen. Dauer, bis ein großes Handyfoto (12 Megapixel) steht,
und ob die Oberfläche dabei flüssig bleibt. Kopieren vieler Dateien und Karte ziehen mittendrin. Speicher nach einer langen
Diashow (Tools > System).

Noch nicht gebaut:

- [ ] Akkustand, sobald das Protokoll des Ladecontrollers geklärt ist

## 4. Messung Bildübertragung

Das größte technische Risiko, deshalb vor der Oberfläche dafür.

- [ ] JPEG-Bilder vom PC per USB anzeigen, Bildrate und Verzögerung messen
- [ ] Dasselbe per WLAN
- [ ] Entscheidung zu Bildformat und virtuellem Monitor in `docs/ARCHITEKTUR.md` festhalten

**Abnahme:** Messwerte stehen in der Doku. Ziel: mindestens 30 Bilder pro Sekunde per USB.

## 5. Bildschirm teilen

- [ ] Windows-Programm mit Auswahl: ganzer Bildschirm, Fenster, Ausschnitt
- [ ] Touch an den PC, Zusatzmonitor

## 6. Gaming und weitere Cyberdeck-Tools

- [ ] Spielübersicht mit echten Werten, Pult mit Profilen, Boss-Timer, Lautstärke je Programm

## Zurückgestellt

Alles, was fremde Dienste oder Freigaben braucht: Smarthome, Drucker, MQTT, Nachrichten, Wetter, Assistent.
