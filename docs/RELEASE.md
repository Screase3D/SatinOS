# Versionen veröffentlichen

GitHub Actions baut jeden Push. Zum Entwickeln braucht es deshalb keinen eigenen Rechner mit ESP-IDF: Zweig pushen, unter
**Actions** steht, ob er baut.

## Einmal einrichten: Signaturschlüssel

Das Display nimmt nur Updates an, die mit demselben Schlüssel signiert sind wie die laufende Version. Geht er verloren,
hilft nur noch USB. Gerät er in fremde Hände, kann jemand anderes gültige Updates bauen. Er gehört nie ins Repo.

1. Schlüssel außerhalb des Repos erzeugen:

   ```powershell
   C:\Espressif\tools\python\v5.5.4\venv\Scripts\espsecure.exe generate_signing_key --version 2 --scheme rsa3072 "$HOME\satinos-signatur.pem"
   ```

2. Inhalt in die Zwischenablage legen:

   ```powershell
   Get-Content -Raw "$HOME\satinos-signatur.pem" | Set-Clipboard
   ```

3. Auf GitHub unter **Settings > Secrets and variables > Actions** als Secret `SATINOS_SIGNATUR` einfügen.
4. Die Datei offline sichern, zum Beispiel auf einem USB-Stick, und danach vom Rechner löschen.

## Eine Version herausgeben

1. In `AENDERUNGEN.md` einen Abschnitt `## 0.1.0` mit Aufzählung anlegen und pushen.
2. Entweder einen Tag `v0.1.0` pushen oder auf GitHub **Actions > Firmware > Run workflow** öffnen und `0.1.0` eintragen.
   Der zweite Weg geht auch vom Handy. Der Knopf erscheint erst, wenn der Ablauf auf `main` liegt.

Aus einer Cloud-Sitzung lassen sich keine Tags pushen (403). Dort `main` pushen und den Ablauf starten:

```bash
gh api -X POST repos/Screase3D/SatinOS/actions/workflows/firmware.yml/dispatches -f ref=main -f 'inputs[version]=0.2.0-beta.1'
```

| Version | Wirkung |
|---|---|
| `0.1.0` | Kanal Stabil und Beta |
| `0.1.0-beta.1` | nur Kanal Beta |
| `0.1.1-absturz.1` | nur Kanal Beta, stürzt beim Start absichtlich ab. Prüft die Rückkehr zur alten Version |

## Was das Display nach einem Update prüft

Anzeige und Touch müssen starten, und das WLAN muss innerhalb von drei Minuten wieder verbunden sein. Sonst startet die
vorherige Version. Dasselbe passiert, wenn die neue Version abstürzt, hängen bleibt oder in dieser Zeit der Strom weg ist.

Am Gerät geprüft, mit per USB eingespielten und als neu markierten Versionen: Eine signierte Version besteht den Selbsttest
nach 6 s (ohne eingerichtetes WLAN). Eine abstürzende startet einmal, 4 s nach dem Neustart läuft wieder die vorherige.

## Testbauten

Ein normaler Build (`idf.py build`) prüft keine Signatur und hat die Entwicklungshilfen an. ESP-IDF startet keine
unsignierten Programme, wenn die Signaturprüfung eingebaut ist. Deshalb steht sie in `sdkconfig.release`. Von einem
Testbau aus nimmt das Display das nächste Release normal per Update an.
