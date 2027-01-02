# Simulator

Übersetzt die echte Oberfläche aus `components/ui` für Linux, bedient sie mit einem gedachten Finger und prüft, was danach
auf dem Bild steht. Dazu kommen Tests für MP3, WAV, ID3-Titel und Aufnahme aus `sys_ton.c`.

```
make LVGL=bau/lvgl bau/lvgl   # einmal: LVGL laden
make -j8 pruefen              # alles prüfen
make -j8 bilder               # dazu jede Seite als PNG nach aus/
python3 png.py bogen.png start uhr musik tools
```

`make bilddatei` liest 99 erzeugte Bilder mit dem Dekoder aus `sys_bild.c`, vergleicht sie mit Pillow, füttert ihn mit
beschädigten Dateien und prüft Kopieren, Verschieben und Löschen aus `sys_datei.c`. Die Ordner dafür liegen in `bau/datei.*` und
`/dev/shm/satinos.*` und bleiben liegen.

`make web && bau/web` startet den Browserzugriff aus `sys_web.c` auf http://127.0.0.1:8088 (Code 123456, Dateien in `fs/`).
Nach einer Änderung der LVGL-Schalter im Makefile einmal `rm -rf bau`.

`make bau/ssh && ssh/test.sh bau/ssh` verbindet den echten SSH-Teil aus `sys_terminal.c` mit einem sshd und einem dropbear auf
diesem Rechner. Das Skript braucht root, legt dafür den Benutzer `satintest` an und löscht ihn danach. mbedTLS 3.6 kommt
über `MBEDTLS=` (Quellen) und `MBEDTLS_LIB=` (gebaute Bibliothek).

`make pc EXE=../../windows/bau/SatinOS.exe` lässt das echte Windows-Programm unter Wine gegen `sys_pc.c` und `sys_pc_netz.c` laufen:
koppeln, Bild in vier Lagen vergleichen, Finger treffen den richtigen Punkt, Messwerte, trennen, neu verbinden. Vorher bekommt das Protokoll 3000 Runden Datenmüll.
Braucht wine64, Xvfb, xdotool, ImageMagick und mbedTLS wie oben. USB, DXGI, Touch-Eingabe, Ton und der Hardware-Decoder kommen darin nicht vor.

Gebraucht werden gcc, make, python3 mit numpy, pillow und lameenc (erzeugt die Test-MP3s).

Ersetzt sind durch Attrappen (`attrappen.c`): WLAN, Netzwerk, Ton, Updates, Zeitzonen, PIN-Speicher, Einstellungen im
Flash. Was sie anzeigen, ist erfunden. Ein grüner Lauf sagt nichts über Tempo, Speicherbedarf und Hardware am Gerät.
