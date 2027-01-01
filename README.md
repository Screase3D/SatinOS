# SatinOS

An operating system of its own for the **Elecrow CrowPanel Advanced 9" (ESP32-P4)**: standalone with its own
apps and settings, and a companion for the PC over USB and Wi-Fi (second screen, gaming panel, cyberdeck tools).

*Deutsche Kurzfassung weiter unten.*

> [!NOTE]
> **Status: design phase.** There is no firmware yet. This repository holds the interface design, the hardware
> facts and the plan. All values, names and version numbers in the pictures are examples.

![Home screen](design/screens/Main.jpg)

| Settings | Look |
|---|---|
| ![Settings](design/screens/Einstellungen.jpg) | ![Look](design/screens/Design.jpg) |
| **Gaming panel** | **Screen sharing** |
| ![Gaming](design/screens/Gaming.jpg) | ![Screen sharing](design/screens/Bildschirme.jpg) |
| **Tools** | **Updates from GitHub** |
| ![Tools](design/screens/Tools.jpg) | ![Updates](design/screens/Updates.jpg) |

## What is here

| Path | Content |
|---|---|
| [`CLAUDE.md`](CLAUDE.md) | Handover for coding sessions: decisions, rules, open points (German) |
| [`docs/HARDWARE.md`](docs/HARDWARE.md) | Board V1.2: pins, display timing, ports, pitfalls (German) |
| [`docs/ARCHITEKTUR.md`](docs/ARCHITEKTUR.md) | Flash layout, updates, graphics, PC link (German) |
| [`docs/ETAPPEN.md`](docs/ETAPPEN.md) | Milestones with acceptance tests (German) |
| [`design/`](design/README.md) | 23 screens as pictures and as a clickable prototype, colours, icons, settings |
| [`partitions.csv`](partitions.csv) | Layout of the 16 MB flash |

## Try the design

Clone the repository and open `design/prototype/Main.html` in a browser. No build step, no server.

## Deutsch

SatinOS ist ein eigenes Betriebssystem für das **Elecrow CrowPanel Advanced 9" (ESP32-P4)**: allein nutzbar mit
eigenen Apps und vielen Einstellungen, dazu Zusatzmonitor, Gaming-Pult und Cyberdeck-Werkzeug am PC.
Im Moment gibt es den Entwurf, die Hardware-Fakten und den Plan, aber noch keine Firmware.
Zum Ausprobieren das Repo klonen und `design/prototype/Main.html` im Browser öffnen.
