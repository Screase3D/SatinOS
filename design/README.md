# Entwurf

> [!NOTE]
> Der Entwurf war der Anfang und ist Anregung, nicht Vorschrift. Wo die Firmware abweicht, gilt die Firmware.

| Pfad | Inhalt |
|---|---|
| `screens/` | Alle Bildschirme in Originalgröße (1024 × 600), dazu vier weitere Zustände |
| `prototype/` | Dieselben Bildschirme zum Durchtippen. Start: `Main.html` im Browser öffnen |
| `wallpapers/` | Die vier Hintergründe |
| `tokens.json` | Farben, Glas, Schriften, Größen, Radien, Raster |
| `icons.json` | Linien-Icons als SVG-Pfade |
| `settings.json` | Alle zehn Bereiche der Einstellungen mit Typ, Auswahl und Standardwert |

Maßgeblich für Abstände und Größen ist der Quelltext in `prototype/`. Dort stehen alle Maße in Pixeln, 1:1 wie auf
dem Display. Das Verhalten (Zustände, Umschalten) steht im Skript am Ende jeder Datei.

## Bildschirme

| Gruppe | Dateien |
|---|---|
| Das System | Main, Ruhemodus, Dashboard, Apps (+ Apps_Profi), Schnellzugriff, Assistent, Mitteilungen, Appwechsler |
| Bildschirm teilen | Bildschirme, Zusatzmonitor |
| Gaming | Gaming, Pult |
| Cyberdeck-Tools | Tools, Terminal, Funkanalyse |
| Einstellungen und Updates | Einstellungen, Design, Updates (+ Updates_laedt), Einrichtung |
| Apps ohne PC | Uhr (+ Uhr_Wecker, Uhr_Stoppuhr), Notizen, Dateien, Musik |

## Regeln

- Jeder Bereich hat eine Akzentfarbe und einen Hintergrund: System orange, Bildschirm blau, Gaming rot, Tools grün.
- Die Leiste links bleibt immer an derselben Stelle. Ausnahmen: Ruhemodus, Assistent, Einrichtung, Zusatzmonitor.
- Schrift nie unter 16 px, Tippflächen nie unter 44 px.
- Große Ziffern in Sora mit Schnitt 200, Text in Figtree, Terminal in JetBrains Mono. Alle drei Schriften stehen
  unter der SIL Open Font License.
- Text auf Akzentfarben ist dunkel (`#0A1118`), nicht weiß.
