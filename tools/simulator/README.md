# Simulator

Übersetzt die echte Oberfläche aus `components/ui` für Linux, bedient sie mit einem gedachten Finger und prüft, was danach
auf dem Bild steht. Dazu kommen Tests für MP3, WAV, ID3-Titel und Aufnahme aus `sys_ton.c`.

```
make LVGL=bau/lvgl bau/lvgl   # einmal: LVGL laden
make -j8 pruefen              # alles prüfen
make -j8 bilder               # dazu jede Seite als PNG nach aus/
python3 png.py bogen.png start uhr musik tools
```

`make web && bau/web` startet den Browserzugriff aus `sys_web.c` auf http://127.0.0.1:8088 (Code 123456, Dateien in `fs/`).
Nach einer Änderung der LVGL-Schalter im Makefile einmal `rm -rf bau`.

Gebraucht werden gcc, make, python3 mit numpy, pillow und lameenc (erzeugt die Test-MP3s).

Ersetzt sind durch Attrappen (`attrappen.c`): WLAN, Netzwerk, Ton, Updates, Zeitzonen, PIN-Speicher, Einstellungen im
Flash. Was sie anzeigen, ist erfunden. Ein grüner Lauf sagt nichts über Tempo, Speicherbedarf und Hardware am Gerät.
