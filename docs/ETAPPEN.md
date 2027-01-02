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

Aus v0.5.0-beta.1. Rückmeldung des Nutzers: „Ansonsten scheint soweit alles gut“, aber ein Foto zu öffnen dauert ein paar
Sekunden. Ohne Haken steht, was nicht ausdrücklich rückgemeldet ist.

- [x] Fotos: ansehen
- [ ] Bild drehen per PPA
- [ ] Fotos: Alben, Vergrößern, Diashow
- [ ] Dateien: mehrere auf einmal, Verschieben, Ordner, Fortschritt, Texte bearbeiten
- [ ] Eigener Hintergrund, freie Akzentfarbe, Startseite, Leiste, Reihenfolge der Apps, Ruhemodus-Stile
- [ ] Bildschirmfoto, WLAN als QR-Code, Updates in den Einstellungen

Mit v0.6.0-beta.1 gebaut, **am Gerät noch nicht gelaufen**: Fotos zeigen sofort die Vorschau und werden dann scharf, Nachbarfotos
liegen schon bereit, die SD-Karte läuft mit 20 statt 10 MHz und liest in größeren Blöcken. Am Gerät messen: Dauer bis zum scharfen
Bild, Lesefehler der Karte im Protokoll.

Noch nicht gebaut:

- [ ] Akkustand, sobald das Protokoll des Ladecontrollers geklärt ist

## 4. PC: Bildschirm und Messwerte

Vom Nutzer so gewünscht: klein anfangen, erst der Bildschirm, dann die Messwerte, danach gemeinsam weitersehen.

v0.6.0-beta.1 läuft am Gerät. Rückmeldung des Nutzers: „das funktioniert sehr gut“, USB und WLAN gehen, Messwerte werden angezeigt, rund
15 Bilder je Sekunde bei schneller Bewegung (Monitor 3440 × 1440).

- [x] Windows-Programm `SatinOS.exe` verbindet sich per USB ohne Treiber
- [x] Dasselbe per WLAN mit Kopplung über eine Zahl
- [x] Bildschirm des PCs am Display
- [x] Messwerte des PCs
- [ ] Monitor wählen, füllen, strecken (nicht ausdrücklich rückgemeldet)
- [ ] 30 Bilder je Sekunde. Ursachen und Gegenmittel in `docs/ARCHITEKTUR.md`, Abschnitt Tempo. Mit 0.7 neu messen, getrennt nach USB und
  WLAN: Bilder je Sekunde, MB/s, „öffnen“ und „zeigen“ stehen im Vollbild oben rechts

**Abnahme:** Messwerte stehen in der Doku. Ziel: mindestens 30 Bilder pro Sekunde per USB. Kabel ziehen, PC schlafen legen und WLAN
verlieren bringen das Display nicht aus dem Tritt.

## 5. PC: bedienen und erweitern

Mit v0.7.0-beta.1 gebaut. Rückmeldung des Nutzers: Der Zusatzmonitor funktioniert, das Bild dort wechselte aber etwa einmal je Sekunde
zwischen schlechter und guter Qualität (behoben in 0.7.1, vom Nutzer am Gerät bestätigt). Ohne Haken steht, was nicht rückgemeldet ist. Geprüft im Simulator, unter Wine und auf einem Windows-Server von GitHub.
Dort traf der Finger auf den Punkt genau, und der Zusatzmonitor ließ sich mit dem Virtual Display Driver 25.7.23 und 26.12.3 einrichten und
aufnehmen. Das Wiedereinschalten ist nur mit 26.12.3 geprüft. Eine ältere `SatinOS.exe` hat sich
dort selbst auf die veröffentlichte 0.7.0-beta.1 aktualisiert.

- [ ] PC vom Display aus bedienen: Touch oder Maus im Bild, Leisten mit einem Wisch vom oberen Rand
- [ ] Seite „Steuern“: Lautstärke, Ton und Mikrofon stumm, Wiedergabe, Windows-Tasten
- [ ] Ansicht 1:1, die dem Mauszeiger folgt
- [x] Zusatzmonitor mit 1024 × 600
- [ ] SatinOS.exe aktualisiert sich selbst
- [ ] Aus 0.7.2: Karte „PC“, Öffnen beim Verbinden, Messwerte bleiben an, Warnung bei heißer Grafikkarte
- [ ] Nur ein Fenster oder einen festen Ausschnitt zeigen (noch nicht gebaut)

## 6. Gaming und weitere Cyberdeck-Tools

- [ ] Spielübersicht mit echten Werten, Pult mit Profilen, Boss-Timer, Lautstärke je Programm

## 7. Bevor die Beta endet

Vom Nutzer am 02.01.2027 gewünscht. „Ansatz“ ist beim Lesen des Codes aufgefallen und noch **nicht geprüft**.

In 0.7.3 gebaut, am Gerät noch nicht geprüft: Touch (abgerollte Tipps), Puffer für Musik, Aufnahme, getrennte Lautstärken, runde Vorschaubilder.

- [ ] **Fotos:** Foto und Vorschau sind eckig und liegen auf abgerundetem Glas. Ansatz: Bilder mit demselben Radius beschneiden, die Fläche
  ganz füllen, kein Glasrand
- [ ] **Aufnahme leise und undeutlich.** Ansatz: `aufnahme()` verstärkt fest um 4 und schreibt im selben Task auf die Karte. Stockt sie, fehlen
  Stücke. Also Lesen und Schreiben trennen, Gleichanteil und Rumpeln filtern, Pegel automatisch regeln
- [ ] **Ton manchmal abgehackt.** Ansatz: Lesen, Dekodieren und Ausgeben laufen in einem Task, der DMA-Puffer hat Standardgröße (rund 33 ms bei
  44,1 kHz). Also größerer Puffer und Vorrat im PSRAM. Erst klären, ob es bei Musik, Tönen oder beidem auftritt
- [ ] **Lautstärke getrennt** für Musik, Mitteilungen, Wecker und Tippen. Bisher gibt es nur `laut`
- [ ] **Touch:** Empfindlichkeit und Trefferflächen weiter verbessern
- [ ] **Akku:** Was liefert 0x2F mit angestecktem Akku? Danach Ladestand, Warnung und Energiesparen bei Akkubetrieb
- [ ] **Ausschalten und Tiefschlaf.** In 0.8.0 gebaut, am Gerät noch nicht geprüft: Neustart, dann schläft das Gerät noch vor dem Display ein
  (`sys_ausschalten()`), geweckt von der Uhr kurz vor dem nächsten Wecker. Offen: Verbrauch im Schlaf und Ganggenauigkeit der Uhr. Der Touch-Interrupt liegt auf GPIO 42, aus dem Tiefschlaf wecken beim P4 aber nur GPIO 0 bis 15.
  Ein Fingertipp reicht dort also nicht. Vorher klären, womit das Gerät sonst aufwacht (Uhrzeit, RESET) und was die Platine im Schlaf noch zieht. Ganz stromlos
  macht nur der Schalter
- [ ] Weitere notwendige Apps, Funktionen fürs System und für die Windows-Verbindung

Vorschläge dazu, noch nicht bestätigt:

- System: Energieprofile, Absturzbericht nach einem Neustart
- Apps: Passwortgenerator (Einheitenrechner ist seit 0.8.0 im Rechner)
- PC: Zwischenablage und Dateien austauschen, Medientitel mit Steuerung, Lautstärke je Programm, eigene Knöpfe mit Profilen, nur ein Fenster
  zeigen, PC sperren oder per Netzwerk wecken
- Vor der ersten Version ohne Beta: Dauerlauf über mehrere Tage mit Blick auf freien Speicher, offene Haken oben am Gerät abnehmen

## Zurückgestellt

Alles, was fremde Dienste oder Freigaben braucht: Smarthome, Drucker, MQTT, Nachrichten, Wetter, Assistent.
