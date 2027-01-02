# Verbindung zwischen Display und PC

So reden `components/system/sys_pc*.c` und das Windows-Programm in `windows/` miteinander. Wer hier etwas ändert, ändert
beide Seiten und lässt `make pc` im Simulator laufen. Zahlen stehen im Speicher mit dem kleinsten Byte zuerst.

## Blöcke

Jeder Block hat einen Kopf von 8 Byte: `'S' 'P'`, Fassung `1`, Art, Länge des Inhalts (u32). Unbekannte Arten werden
übergangen, so kann eine Seite neuer sein als die andere. Textblöcke bestehen aus Zeilen `name=wert` in UTF-8, höchstens
1023 Byte. Unbekannte Namen werden übergangen.

| PC an Display | Inhalt |
|---|---|
| 1 HALLO | `name=` `programm=` `steuern=` (1: das Display darf den PC bedienen) und je Monitor eine Zeile `monitor=`. Kommt erneut, wenn sich davon etwas ändert |
| 2 BILD | Nummer (u32), dann ein JPEG mit genau 1024 × 600, höchstens 512 KB |
| 3 WERTE | Messwerte, einmal je Sekunde. Was der PC nicht messen kann, fehlt |
| 4 LEBT | leer, wenn sonst nichts zu senden ist |
| 5 TON | `laut=` (Prozent) `stumm=` `mikro_stumm=`, bei jeder Änderung und nur, wenn steuern erlaubt ist. Ohne Lautsprecher oder Mikrofon fehlt der Wert |

| Display an PC | Inhalt |
|---|---|
| 1 ICH | `name=SatinOS` `version=` `breit=1024` `hoch=600` |
| 2 GEZEIGT | Nummer des Bildes (u32), Dauer des Öffnens in ms (u16), davor gewartet auf einen freien Platz in ms (u16, ab 0.7) |
| 3 WUNSCH | `bild=` 0 oder 1, `monitor=`, `lage=` 0 einpassen, 1 füllen, 2 strecken, 3 Punkt für Punkt (folgt dem Mauszeiger), `bilder=` je Sekunde höchstens, `guete=` 0 heißt selbst regeln |
| 4 LEBE | leer, jede Sekunde |
| 5 FINGER | u8: unten 0 hoch, 1 runter, 2 bewegt, dazu 16 für Maus statt Touch. Dann x und y im Bild (je u16) |
| 6 BEFEHL | eine Zeile: `laut=` `stumm=` `mikro_stumm=` oder `taste=` |

Nach 5 s Stille gilt die andere Seite als weg. Bilder fließen nur, solange das Display sie wünscht. Der PC hat höchstens zwei
Bilder ohne GEZEIGT unterwegs, sonst lässt er aus. So staut sich nichts, auch wenn das WLAN langsam ist.

Tasten: `pause` `weiter` `zurueck` `stopp` `desktop` `fenster` `ausschnitt` `explorer` `suche` `taskmanager` `sperren`
`monitore_aus`. Mehr nimmt das Programm nicht an, freie Tastenfolgen gibt es mit Absicht nicht.

**Steuern** ist am PC ab Werk aus. Ohne Erlaubnis verwirft das Programm FINGER und BEFEHL, das Display fragt also nicht nur höflich
nach. Den Punkt im Bild rechnet der PC mit der Lage des letzten Bildes in den Punkt am Monitor um. Was im schwarzen Rand aufliegt,
zählt nicht. Reißt die Verbindung ab, lässt der PC den Finger los.

Messwerte: `cpu` `gpu` (Prozent), `cpu_mhz` `gpu_mhz`, `gpu_temp` (°C), `gpu_watt`, `gpu_luefter` (U/min), `ram` `ram_gesamt` `vram`
`vram_gesamt` (MB), `empfang` `senden` `lesen` `schreiben` (KB/s), `laufzeit` (Minuten, zählt wegen des Schnellstarts über das Herunterfahren hinweg, wird nicht angezeigt), `cpu_name` `gpu_name`.

### Farben im JPEG

Der Decoder des P4 rechnet mit eingeschränktem Umfang (Y 16 bis 235, Cb und Cr 16 bis 240). Das Programm schreibt die Bilder
gleich so. In einem normalen Betrachter wirken sie deshalb flau, am Display stimmen sie.

## USB

Buchse J16 („USB2.0“), High Speed. Eine Schnittstelle der Klasse `FF` mit Bulk-Endpunkten `0x01` (zum Display) und `0x81`,
VID `303A`, PID `4010`. Die MS-OS-2.0-Beschreibung nennt WinUSB, Windows braucht also keinen Treiber. Das Programm findet das
Gerät über die Schnittstelle `{56DF319C-8E43-4A7B-91D0-2B6C7E0A5F41}`.

Beim Verbinden schickt der PC einen LEBT-Block, der eine hängende Übertragung beendet, dann die Steueranfrage `0x21`. Das Display
verwirft darauf alles Alte. Danach folgt HALLO. Über USB gibt es keine Kopplung und keine Verschlüsselung, wer das Kabel in der
Hand hat, hat auch das Gerät.

## WLAN

Ab Werk aus. Port 5810, TCP für die Verbindung, UDP für die Suche: Der PC ruft `SatinOS?` in die Runde, das Display antwortet
`SatinOS!`.

1. Display: `SPG1` und 16 Zufallsbytes.
2. PC, 62 Byte: `SPC1`, Art (1 bekannt, 2 koppeln), Kennung der Kopplung (8), Zufall (16), Name (33).
3. Nur beim Koppeln: PC schickt eine Festlegung SHA-256(öffentlicher Schlüssel PC und Zufall PC), das Display seinen
   öffentlichen Schlüssel (P-256, 65 Byte), dann der PC seinen. Passt er nicht zur Festlegung, ist Schluss.
   *Spur* = SHA-256(Schlüssel PC, Schlüssel Display, beide Zufallswerte). Aus ihren ersten vier Byte entsteht die Zahl, die auf
   beiden Seiten steht. Weil sich der PC vorher festlegt, kann sich niemand dazwischen eine passende Zahl errechnen.
   Erst „Erlauben“ am Display und die Bestätigung am PC schließen ab.
4. Gemeinsamer Schlüssel = HMAC-SHA256(SHA-256(ECDH), „satinos koppeln“ und Spur). Kennung = Byte 8 bis 15 der Spur.
5. Je Verbindung und Richtung ein eigener Schlüssel: HMAC-SHA256(Schlüssel, „satinos display“ oder „satinos pc“ und beide
   Zufallswerte).

Danach läuft alles in Paketen: Länge (u16, höchstens 16384), AES-256-GCM, Prüfwert (16). Die Länge ist mit geschützt, der
Zähler der Pakete ist der Startwert. Das Display merkt sich vier PCs. Die Schlüssel liegen im NVS **unverschlüsselt** wie die
WLAN-Passwörter, am PC schützt sie DPAPI. Nach „Ablehnen“ nimmt das Display 15 s lang keine neue Kopplung an.
