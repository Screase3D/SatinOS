# Änderungen

Für jede Version ein Abschnitt. Die Aufzählung erscheint im GitHub-Release und auf dem Display, dort nur die ersten vier
Punkte. Also kurz und aus Sicht des Nutzers schreiben. Ohne Abschnitt bricht die Veröffentlichung ab.

## 0.8.0-beta.1

- Neu: Ausschalten unter Einstellungen > System. Zum nächsten Wecker startet das Display von selbst, sonst mit RESET oder dem Schalter
- Neu: Der Rechner rechnet Einheiten um, von Länge und Gewicht über Temperatur und Druck bis zu Daten und Energie

## 0.7.3-beta.1

- Touch: Ein Tipp zählt jetzt auch, wenn der Finger dabei etwas abrollt. Auf rollbaren Seiten wie den Einstellungen ging er bisher oft verloren
- Musik liest in größeren Stücken von der Karte und hat mehr Vorrat, das soll Aussetzer verhindern
- Aufnahmen: Lautstärke regelt sich selbst, Rumpeln wird gefiltert, Lücken bei langsamer SD-Karte werden vermieden
- Eigene Regler für Musik, Mitteilungen und Tippen unter Einstellungen > Ton
- Vorschaubilder von Fotos haben runde Ecken

## 0.7.2-beta.1

- Behoben: WLAN-Symbol mit vollem Punkt, und unter den Messwerten steht jetzt, wie lange der PC schon verbunden ist
- Die Messwerte des PCs bleiben an, der Ruhemodus wartet. Abschaltbar unter Einstellungen > PC
- Neue Karte „PC“ für die Startseite mit Prozessor und Grafikkarte (Einstellungen > Startseite)
- Auf Wunsch öffnen sich Messwerte oder Bildschirm von selbst, sobald sich der PC verbindet
- Auf Wunsch eine Mitteilung, wenn die Grafikkarte zu heiß wird, ab 75, 80, 85 oder 90 °C

## 0.7.1-beta.1

- Behoben: Das Bild vom PC wechselte ständig zwischen unscharf und scharf, wenn sich nur eine Kleinigkeit änderte
- Uhr, Mauszeiger und Tippen kommen jetzt gleich in voller Schärfe, weniger Güte gibt es nur bei anhaltender Bewegung
- Unveränderte Bilder schickt der PC nicht mehr, das entlastet WLAN und Display
- Dafür SatinOS.exe am PC aktualisieren, am Display ändert sich nichts

## 0.7.0-beta.1

- PC vom Display aus bedienen: im Bild tippen und ziehen, als Touch oder Maus. Vorher in SatinOS.exe „Display darf steuern“ einschalten
- Neue Seite „Steuern“: Lautstärke, Ton und Mikrofon stumm, Wiedergabe, Desktop, Task-Manager, Ausschneiden, Sperren
- Zusatzmonitor: ein weiterer Windows-Monitor nur auf dem Display, mit dem freien Virtual Display Driver
- Flüssigeres Bild: größere USB-Pakete, direkte Ausgabe über die Grafikeinheit, Güte passt sich der Bewegung an
- Ansicht 1:1: Punkt für Punkt scharf, der Ausschnitt folgt dem Mauszeiger, gut für sehr breite Monitore
- SatinOS.exe aktualisiert sich ab jetzt selbst. Nur diese Version noch einmal von Hand laden, die Warnung von Windows hängt am Herunterladen im Browser
- Im Vollbild steht oben rechts, wie lange Öffnen und Zeigen eines Bildes dauern
- Noch am Gerät zu testen: alles davon

## 0.6.0-beta.1

- Neu: Bildschirm des Windows-PCs am Display, über USB oder verschlüsselt über WLAN (App PC)
- Messwerte des PCs: Prozessor, Grafikkarte, Speicher, Netzwerk und Laufwerke mit Verlauf
- Dafür SatinOS.exe auf github.com/Screase3D/SatinOS/releases laden und starten, ohne Installation
- Fotos zeigen sofort eine Vorschau und werden dann scharf, das nächste Foto liegt schon bereit
- Mehrere Monitore, Bild einpassen, füllen oder strecken, 15, 30 oder 60 Bilder je Sekunde
- Neue PCs kommen über WLAN nur herein, wenn du am Display dieselbe Zahl bestätigst
- SatinOS.exe ist nicht signiert, Windows warnt deshalb beim ersten Start: „Weitere Informationen“, dann „Trotzdem ausführen“
- Noch am Gerät zu testen: USB, WLAN-Tempo, schnellerer Zugriff auf die SD-Karte

## 0.5.0-beta.1

- Neue App Fotos: Alben, Vollbild mit Wischen, Vergrößern, Diashow, jedes Foto als Hintergrund
- Dateien: mehrere auswählen, kopieren, verschieben, neue Ordner, Vorschau, Texte bearbeiten, Fortschritt mit Abbrechen
- Nach deinem Geschmack: Karten der Startseite, Leiste links, Reihenfolge der Apps, freie Akzentfarbe, vier Ruhemodus-Uhren
- Behoben: „Bild drehen“ dreht jetzt auch das Bild. Updates stehen direkt in den Einstellungen
- Ruhemodus als Große Uhr, Kleine Uhr, Zeigeruhr oder Bilderrahmen mit deinen Fotos, auf Wunsch auf Schwarz
- Design: Farbe aus dem Hintergrund übernehmen, Glasflächen klar bis dicht, eigenes Foto abdunkeln
- Bildschirmfoto im Schnellzugriff, WLAN als QR-Code teilen, Browserzugriff direkt schaltbar
- Die Suche öffnet Bilder gleich in Fotos
- Ein schneller Wisch direkt neben einem Knopf rollt die Seite, statt verloren zu gehen

## 0.4.0-beta.1

- Neue App Terminal: per SSH auf Server, dazu serielle Konsole an den Buchsen J2 und J10
- Suche über alles: Apps, Einstellungen, Notizen mit Inhalt, Termine, Aufgaben und Dateien (Lupe oben bei Apps)
- Ersteinrichtung nach dem ersten Start, erneut unter Einstellungen > System
- Enthält auch alles aus 0.3: genauerer Touch, Kalibrierung, Gerätetest, Zugriff im Browser
- Terminal: Anmeldung mit Passwort oder eigenem Schlüssel, der Schlüssel des Servers wird geprüft und gemerkt
- Terminal: Farben, Programme wie htop, nano und vim, 1000 Zeilen Verlauf, gespeicherte Befehle, Verlauf als Datei sichern
- Tools hat ein eigenes Symbol, Updates stehen nur noch in den Einstellungen

## 0.3.0-beta.1

- Touch trifft genauer: Versatz ausgeglichen, größere Flächen, kein verlorener Tipp mehr beim Seitenwechsel
- Touch kalibrieren und auf tote Stellen prüfen, unter Einstellungen > Bedienung
- Zugriff vom PC oder Handy im Browser: Dateien, Notizen, Bildschirm ansehen und bedienen
- Tools als Übersicht, neu dabei: Gerätetest, Protokoll mit Absturzbericht, Pins schalten und messen
- Einstellungen neu sortiert, große Zeilen, die ganze Zeile reagiert
- Abends von selbst dunkler, Wecker mit eigener Lautstärke, langsam lauter, Schlummern 5 bis 30 Minuten
- Gespeicherte und verborgene WLAN-Netze, Tastatur QWERTZ oder QWERTY, PIN erst nach einigen Minuten Ruhe
- Wegziehen vom Knopf bricht ab, beim Scrollen verstellt sich nichts mehr

## 0.2.0-beta.1

- Zehn Apps: Uhr, Kalender, Aufgaben, Notizen, Rechner, Musik, Rekorder, Dateien, Tools, Mitteilungen
- Zehn Einstellungsbereiche, darunter Ton, Design, Nachtruhe, PIN, Zeitzone und Sicherung
- Neuer Startbildschirm mit Terminen, Aufgaben, Wecker und Musik, dazu der Schnellzugriff
- Fünf Hintergründe, sieben Akzentfarben und ein neues Symbol für die Einstellungen
- Wecker, Timer, Stoppuhr und Weltuhr, mit drei Wecktönen und Schlummern
- Musik (MP3, WAV) und Sprachaufnahmen mit SD-Karte, interner Speicher für alles andere
- Tools ohne PC: Auslastung, WLAN-Kanäle, Ping, Geräte im Netz mit offenen Diensten, PC aufwecken, I2C-Suche
- Ruhemodus zeigt den nächsten Termin und Wecker, seine Helligkeit ist einstellbar, auf Wunsch geht das Display ganz aus
- Nach einem Absturz oder Spannungseinbruch erscheint eine Mitteilung

## 0.1.0-beta.2

- Ruhemodus mit großer Uhr und Datum, ein Tipp führt zurück zum Startbildschirm
- Unter Anzeige einstellbar: nach 1 Minute, nach 5 Minuten oder nie

## 0.1.0-beta.1

- Startbildschirm mit Uhr
- WLAN einrichten, mit Bildschirmtastatur
- Updates direkt von GitHub
- Helligkeit einstellen
