# DSPI-Display

6-Kanal-USB-Soundkarte mit DSP auf Basis der [DSPi-Firmware von WeebLabs](https://github.com/WeebLabs/DSPi), dazu ein Bedienteil mit Display, Webradio, Weboberfläche und ioBroker-Anbindung.

Angefangen als „mal sehen was draus wird“-Projekt mit einem PCM5102A-Board.

![Weboberfläche](docs/weboberflaeche.png)

![Homescreen-Designer](docs/homescreen-designer.png)

## Hardware

| Teil | Aufgabe |
|---|---|
| Waveshare **RP2350-Zero** | DSPi-Firmware: USB-Soundkarte, Mixer, PEQ, Frequenzweichen, Delay |
| 3× **PCM5102A**-Modul (GY-PCM5102) | DACs, zusammen 6 Kanäle (Line-Pegel) |
| LilyGO **T-Display S3** | Bedienteil: Display, Encoder, Weboberfläche, Webradio (S/PDIF), MQTT |
| Drehencoder mit Taster | Lautstärke / Mute / Menü |

### Verdrahtung

**RP2350-Zero (DSPi) → PCM5102A**

| RP2350-Zero | PCM5102 #1 | #2 | #3 |
|---|---|---|---|
| GP14 | BCK | BCK | BCK |
| GP15 | LCK | LCK | LCK |
| GP6 | DIN | – | – |
| GP7 | – | DIN | – |
| GP8 | – | – | DIN |
| 5V / GND | VIN / GND | VIN / GND | VIN / GND |

An jedem PCM5102-Modul: **SCK auf GND** (Lötbrücke vorne), Rückseite **FLT=L, DEMP=L, XSMT=H, FMT=L**.

**T-Display S3 ↔ RP2350-Zero**

| T-Display S3 | | RP2350-Zero | Zweck |
|---|---|---|---|
| GPIO17 (TX) | → | GP5 (RX) | UART-Steuerung |
| GPIO18 (RX) | ← | GP4 (TX) | UART-Steuerung |
| GPIO21 | → | GP13 | S/PDIF (Webradio) |
| GND | — | GND | |

Encoder am T-Display: A = GPIO1, B = GPIO2, Taster = GPIO3 (jeweils gegen GND).

### DSPi-Firmware-Version

Das Bedienteil spricht das neue Steuerprotokoll mit Befehlsseiten und braucht **DSPi-Firmware 1.1.7 oder neuer** (getestet gegen 1.1.7-beta2). Beim Verbinden fragt es zuerst `SYS.PROTOCOL_INFO` ab; meldet sich eine ältere Firmware (1.1.6), sendet es keine weiteren Befehle und zeigt „DSPi-Firmware zu alt“ an. Nach dem Update der DSPi bleiben die Einstellungen (inkl. UART) erhalten.

### Einstellungen in der DSPi Console

- Ausgänge 1–3 als **I2S**, PDM-Sub aus
- **UART-Steuerung** an (TX = GP4, RX = GP5, 115200 Baud)
- **S/PDIF-Eingang** auf **GP13** legen (GP5 ist vom UART belegt), MCK aus
- Danach **speichern**, sonst gilt die Pin-Änderung nur bis zum Neustart
- Optional bei der UART-Steuerung **Benachrichtigungen** einschalten: Dann meldet die DSPi Änderungen (Lautstärke am PC, Preset, Eingang) sofort, und das Bedienteil muss weniger abfragen. Ob sie an sind, steht im Webinterface unter Status.

## Firmware Bedienteil (`firmware/DSPi_Bedienteil`)

### Bauen (Arduino IDE)

- Board: **ESP32S3 Dev Module**, Flash 16 MB, PSRAM **OPI PSRAM**, USB CDC On Boot **Enabled**
- Partitionsschema: **„16M Flash (3MB APP/9.9MB FATFS)“** – der Sketch ist zu groß für das Standardschema, und im FAT-Bereich liegen Homescreen-Layouts und Bilder
- Entwickelt und kompiliert mit ESP32-Arduino-Core **4.0.0-alpha1** (mit diesem Core stürzt TFT_eSPI ab, deshalb LovyanGFX)
- Bibliotheken:
  - [LovyanGFX](https://github.com/lovyan03/LovyanGFX), [PubSubClient](https://github.com/knolleary/pubsubclient) (Bibliotheksverwalter)
  - [arduino-audio-tools](https://github.com/pschatzmann/arduino-audio-tools) und [arduino-libhelix](https://github.com/pschatzmann/arduino-libhelix) (als ZIP von GitHub)
- Startwerte in `config.h` (WLAN, MQTT, OTA-Passwort). WLAN und MQTT lassen sich auch später in der Weboberfläche einstellen; ohne bekanntes WLAN öffnet das Bedienteil den Hotspot **DSPi-Setup**.

Nach dem Umstellen des Partitionsschemas einmal per USB flashen, danach geht OTA wieder. Beim ersten Start wird der FAT-Bereich eingerichtet („Speicher wird eingerichtet …“).

### Erstes Flashen ohne Arduino IDE

Unter [Releases](https://github.com/Lowtec192/DSPI-Display/releases) liegt zu jeder Version `dspi-bedienteil-<version>-tdisplay-s3-full.bin`. Die per USB an Adresse `0x0` flashen (z. B. `esptool.py --chip esp32s3 write_flash 0x0 …-full.bin`); Einstellungen, Layouts und Bilder bleiben dabei erhalten.

### Online-Update

Unter **Einstellungen → Firmware** zeigt die Weboberfläche die installierte und die neueste Version auf GitHub. **„Auf x.y.z aktualisieren“** lädt die Datei aus dem Release, prüft sie (HTTPS mit Zertifikatsprüfung, Größe und SHA-256 aus `release.json`) und aktiviert sie erst dann; der Fortschritt steht am Display. Optional schaut das Bedienteil einmal am Tag nach. Abschalten (z. B. für einen eigenen Fork ohne Releases): `FW_REPO ""` in `config.h`.

Für Entwickler: Der Workflow `.github/workflows/firmware.yml` baut bei jedem Push. Gibt es zur `FW_VERSION` aus `config.h` noch kein Release, legt er eines an (`.bin`, `-full.bin`, `SHA256SUMS.txt`, `release.json`). Ein neues Release gibt es also durch Hochzählen von `FW_VERSION`.

### Funktionen

- Lautstärke, Mute, Presets, Menü (Klang, Ausgänge, Testton, Equalizer, Einstellungen, Status), Standby mit Uhr, Sleep-Timer, Nachtmodus
- **Webradio**: MP3/AAC, http/https, .m3u/.pls, bis 16 Sender, eigene Task mit PSRAM-Puffer, Ausgabe per S/PDIF an die DSPi. Der DSPi-Eingang wird beim Start automatisch auf S/PDIF und beim Stopp zurück gestellt. Eigener Radio-Pegel (Standard −2 dB).
- **Weboberfläche** (`http://dspi-bedienteil.local`) im Stil des [Statusdisplays](https://github.com/Lowtec192/Statusdisplay): Bedienung, Equalizer, Homescreen-Designer, Einstellungen; passt sich an Handy und PC an, optional mit Hintergrundbild (picsum.photos, lädt nur der Browser)
- **Homescreen-Designer** in der Weboberfläche: Elemente verschieben, Schriften/Farben, eigene Texte mit Platzhaltern, Rechtecke, Linien, PNG-Bilder; 4 Layouts plus Standard; Live-Vorschau am Gerät
  - Kontrast-Effekt je Element: Schatten, Schein oder Hinterlegung (Farbe, Stärke 1–3) – für Texte und Grafiken vor Hintergrundbildern
  - Pegelanzeige mit Kanalauswahl und eigener Beschriftung (z. B. `i1:L i2:R o1:HT o2:TT o3:SW`), mehrere Pegelanzeigen pro Layout möglich
  - feste Elemente am Anfang des Layouts (Bilder, Rechtecke, Linien, feste Texte) liegen in einer eigenen Hintergrundebene, dadurch bleiben die Pegel auch mit Vollbild-Hintergrund flüssig
- **Layouts exportieren/importieren** (Homescreen-Designer): ein Layout oder alle Speicherplätze als `.dspi-layout`-Datei samt aller benutzten Bilder; beim Import werden Bilder hochgeladen, Namenskonflikte wahlweise überschrieben oder umbenannt (Verweise werden angepasst), alte `.txt`-Exporte werden weiter gelesen
- **Live-Abbild des Displays** auf der Bedienungsseite: Mausrad oder waagerecht wischen = Lautstärke, Klick = Mute
- **Effekte** der DSPi (Webinterface, Schalter auch im Display-Menü): Psycho-Bass, Subharmonic-Synth, Röhren-Vorstufe, Stereo-Breite/Übersprechkompensation, Upmixer (RP2350), Crossfeed-Voreinstellung, LG Sound Sync
- **Limiter** je Ausgang (Schwelle, Release) mit Anzeige der Absenkung im Webinterface und als oranger Balken in der Pegelanzeige
- **Spektrumanalyse**: neues Designer-Element „Spektrum“ (Terzbänder eines Eingangs oder Ausgangs) und Spektrum hinter der EQ-Kurve
- **Clip-Anzeige je Kanal** (roter Rahmen am Pegelbalken, im Verlauf mit Kanalnamen), **Preamp je Eingang**, **Namen** von Gerät, Eingängen und Kanälen aus der DSPi
- **Routing-Matrix** im Webinterface (Reiter Equalizer): Eingangskanäle × Ausgänge mit Namen, Anzeige und Umschalter der aktiven Quelle (USB/S/PDIF/I2S speisen dieselben Eingangskanäle), Klick = an/aus, Rechtsklick/lange drücken = Pegel und Phase, Pegel über 0 dB rot; „Gespeichertes Preset laden“ macht alles rückgängig
- Designer-Elemente **WLAN-Symbol** (Fächer oder Balken, weich animiert, Lauflicht beim Verbinden, „AP“ im Hotspot, rotes ✕ ohne Verbindung, optional dBm und Farbe nach Stärke) und **Zustandsbild**: eigene PNGs je Zustand (WLAN, Radio, Mute, Eingang, Preset, Clip) oder per Schwellwerttabelle für Zahlenwerte (WLAN-Signal, Lautstärke, Pegel, CPU, Temperatur, Puffer, Limiter) mit Hysterese; Bildstreifen werden als Animation abgespielt
- **Matrix-Regen** („digitaler Regen“ wie im Film): als Vollbild per Webinterface oder MQTT, als Bildschirmschoner (nur hier oder für alle Geräte) und als Designer-Element; Farbe, Tempo, Dichte, optional ein Text, der im Regen erscheint, und musikgesteuerte Helligkeit. Läuft synchron mit den anderen Geräten im Netz (Wandpanel, Statusdisplays) über das gemeinsame UDP-Protokoll [docs/matrix-sync.md](docs/matrix-sync.md); zum Testen am PC gibt es `tools/matrix_sync.py` (`listen`, `start`, `stop`, `check`)
- **IR-Fernbedienung** über die DSPi: Empfänger (TSOP4838/VS1838B) an einem freien GPIO des RP2350-Zero, Tasten im Webinterface anlernen (Einstellungen → Fernbedienung); funktioniert auch ohne Bedienteil
- **Verlauf** (Einstellungen): Speicher, WLAN, Radio-Puffer, DSPi-CPU/Temperatur/USB-Puffer und Clips über 24 h bzw. 7 Tage, dazu der Grund des letzten Neustarts
- **MQTT** (z. B. ioBroker), Startanimation
- **Firmware-Update** direkt aus den GitHub-Releases (Einstellungen → Firmware) oder per OTA aus der Arduino IDE

Tasten: GPIO14 / BOOT kurz = Preset vor / zurück, GPIO14 lang = nächster Sender, BOOT lang = Radio an/aus.

### MQTT

Status unter `dspi/<name>`, Befehle an `dspi/set/<befehl>`:

| Befehl | Wert |
|---|---|
| `volume` | dB, z. B. `-25` |
| `mute`, `night`, `loudness`, `leveller`, `crossfeed`, `bypass`, `radio` | `true` / `false` / `toggle` |
| `matrix` | `true` = Matrix-Regen auf allen Geräten starten, `false` = stoppen |
| `preset` | 1–10 |
| `input` | 0 USB, 1 S/PDIF, 2 I2S |
| `station` | Sendernummer ab 1 |
| `radiostep` | `1` / `-1` |
| `radiogain` | −12 … 0 |
| `layout` | 0 = Standard, 1–4 |

Beim Verbinden meldet das Bedienteil alle `set/`-Topics einmal leer, damit ioBroker die Objekte anlegt (abschaltbar unter Netzwerk → MQTT). Ungültige Werte (z. B. `NaN`) werden verworfen.

### Platzhalter im Homescreen-Designer

`{time}` `{timesec}` `{date}` `{weekday}` `{clock}` `{vol}` `{pnum}` `{pname}` `{source}` `{input}` `{station}` `{title}` `{rstate}` `{badges}` `{cpu}` `{mode}` `{temp}` `{ip}` `{rssi}` `{fw}` `{buf}`

## Test-Sketch Webradio (`firmware/webradio_spdif`)

Minimaler Sketch, der einen Stream per S/PDIF ausgibt – zum Prüfen der S/PDIF-Strecke ohne das ganze Bedienteil.

## Gehäuse

Ein 3D-gedrucktes Gehäuse ist in Arbeit und kommt ins Repo, sobald es fertig ist.

## Hinweise

- Der ESP32-S3 hat keinen APLL; der S/PDIF-Takt entsteht über einen gebrochenen Teiler. Bei mir läuft es sauber, bei Knacksern hier zuerst nachsehen.
- Die Weboberfläche zeigt den Homescreen nur angenähert; maßgeblich ist die Live-Vorschau am Gerät.

## Lizenz

Die Firmware steht unter der **GNU General Public License v3.0** (siehe [LICENSE](LICENSE)) – passend zu den verwendeten Bibliotheken (u. a. arduino-audio-tools, GPLv3).

Du möchtest das Projekt kommerziell einsetzen oder brauchst eine andere Lizenz? Dann melde dich gern über ein [Issue](../../issues) – ich freue mich zu hören, wo es zum Einsatz kommt.
