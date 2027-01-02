# SatinOS

An operating system of its own for the **Elecrow CrowPanel Advanced 9" (ESP32-P4)**: standalone with its own
apps and settings, and a companion for the PC over USB and Wi-Fi (second screen, gaming panel, cyberdeck tools).

*Deutsche Kurzfassung weiter unten.*

> [!NOTE]
> **Status: early development, beta releases only.** The standalone part is taking shape: clock, calendar, tasks, notes,
> music, photos, recorder, a file manager, an SSH and serial terminal, search, network and hardware tools, settings and access from a browser. The first part of the PC companion is
> there too: `SatinOS.exe` for Windows sends the PC screen and its load figures over USB or encrypted Wi-Fi. Controlling the PC
> from the display and an extra virtual monitor are built but not yet tested on the device. The pictures are rendered from the
> real interface code on a PC, with example values.

![Home screen](docs/bilder/start.jpg)

| Apps | Look |
|---|---|
| ![Apps](docs/bilder/apps.jpg) | ![Look](docs/bilder/design.jpg) |
| **PC load figures** | **Photos** |
| ![PC](docs/bilder/pc.jpg) | ![Photos](docs/bilder/fotos.jpg) |
| **Files** | **Music** |
| ![Files](docs/bilder/dateien.jpg) | ![Music](docs/bilder/musik.jpg) |
| **Calendar** | **Network tools** |
| ![Calendar](docs/bilder/kalender.jpg) | ![Network tools](docs/bilder/netz.jpg) |
| **Quick settings** | **Tools** |
| ![Quick settings](docs/bilder/schnell.jpg) | ![Tools](docs/bilder/tools.jpg) |
| **Access from a browser** | **Terminal** |
| ![Browser access](docs/bilder/browser.jpg) | ![Terminal](docs/bilder/terminal.jpg) |
| **Search** | **Controlling the PC** |
| ![Search](docs/bilder/suche.jpg) | ![Controlling the PC](docs/bilder/pc_steuern.jpg) |

## What is here

| Path | Content |
|---|---|
| [`CLAUDE.md`](CLAUDE.md) | Handover for coding sessions: decisions, rules, open points (German) |
| [`docs/HARDWARE.md`](docs/HARDWARE.md) | Board V1.2: pins, display timing, ports, pitfalls (German) |
| [`docs/ARCHITEKTUR.md`](docs/ARCHITEKTUR.md) | Flash layout, updates, graphics, PC link (German) |
| [`docs/ETAPPEN.md`](docs/ETAPPEN.md) | Milestones with acceptance tests (German) |
| [`docs/PC-PROTOKOLL.md`](docs/PC-PROTOKOLL.md) | Protocol between display and PC (German) |
| [`windows/`](windows) | The Windows program (C++, a single .exe) |
| [`design/`](design/README.md) | 23 screens as pictures and as a clickable prototype, colours, icons, settings |
| [`tools/simulator/`](tools/simulator/README.md) | Runs the interface on a PC and tests it (German) |
| [`partitions.csv`](partitions.csv) | Layout of the 16 MB flash |

## Try the design

Clone the repository and open `design/prototype/Main.html` in a browser. No build step, no server.

## Deutsch

SatinOS ist ein eigenes Betriebssystem für das **Elecrow CrowPanel Advanced 9" (ESP32-P4)**: allein nutzbar mit
eigenen Apps und vielen Einstellungen, dazu Zusatzmonitor, Gaming-Pult und Cyberdeck-Werkzeug am PC.
Bisher gibt es nur Beta-Versionen. Das Programm für Windows (`SatinOS.exe`) liegt bei jedem Release und überträgt
den Bildschirm und die Messwerte des PCs. Neu und am Gerät noch nicht geprüft: den PC vom Display aus bedienen und ein Zusatzmonitor.
Zum Ausprobieren das Repo klonen und `design/prototype/Main.html` im Browser öffnen.
