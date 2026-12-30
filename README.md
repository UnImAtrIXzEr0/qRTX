# qRTX

**qRTX** is a programming tool for the **TYT MD-UV380 / MD-UV390** and **Retevis RT3S**
(MD-UV3x0 family) and the **TYT MD-380 / MD-390** and **Retevis RT3** (MD-3x0 family) running the **OpenRTX firmware, DB2OE edition**: codeplug, M17 reflectors and
stations, device settings, backups and firmware updates over USB, on Linux and Windows.

qRTX is a fork of [**qdmr**](https://github.com/hmatuschek/qdmr), the codeplug programming
software by **Hannes Matuschek, DM3MAT**. Almost all of the code base is his work and the work of
the qdmr contributors; the full history of qdmr is kept in this repository. qRTX is not an
official qdmr or OpenRTX release and is not endorsed by their authors: please report problems
with qRTX [here](https://github.com/UnImAtrIXzEr0/qRTX/issues), not to the qdmr project.

| | |
| --- | --- |
| Firmware for the radio | [UnImAtrIXzEr0/OpenRTX](https://github.com/UnImAtrIXzEr0/OpenRTX) (fork of [OpenRTX](https://github.com/OpenRTX/OpenRTX)) |
| Downloads and user guides | [UnImAtrIXzEr0/openrtx-releases](https://github.com/UnImAtrIXzEr0/openrtx-releases) |
| Upstream of qRTX | [hmatuschek/qdmr](https://github.com/hmatuschek/qdmr), [qdmr manual](https://static.dm3mat.de/qdmr/manual/) |
| Original qdmr README | [README.qdmr.md](README.qdmr.md) |

## Supported radios

| Radio | Firmware | Status |
| --- | --- | --- |
| TYT MD-UV380 / MD-UV390, Retevis RT3S (MD-UV3x0) | OpenRTX, DB2OE edition | supported, tested on hardware |
| TYT MD-380 / MD-390, Retevis RT3 (MD-3x0) | OpenRTX, DB2OE edition | **new in 1.0.0-beta.4**: on one UHF MD-380, with qRTX on Linux, the settings were read and a channel was written. Everything else is untested on these radios. Writing a codeplug needs firmware 1.0.0-beta.4 or newer |
| Baofeng DM-1701 / Retevis RT84 | OpenRTX, DB2OE edition | **experimental**: qRTX has no recorded test with this radio; the firmware had a first test by one tester |

qRTX and the firmware changes are developed mainly on the MD-UV3x0. The firmware is also built for
other radios, see the
[firmware test status](https://github.com/UnImAtrIXzEr0/openrtx-releases#supported-radios);
qRTX does not support those.

On the MD-3x0 and the DM-1701 qRTX saves the memory and the calibration before every codeplug write.

qRTX checks the radio before every transfer. Other radios, the vendor firmware and other OpenRTX
builds are detected and **never written**. The DMR radios of qdmr are not offered in qRTX; use
qdmr for them.

## Features

As of 1.0.0-beta.6. Entries marked 🔧 are checked with a local build, automatic tests or a
simulated radio, but have no recorded test with a real radio yet. The others were used on one RT3S
with qRTX on Linux. On Windows, finding the radio and setting up the driver are not confirmed yet.

**Codeplug**

- Read and write the codeplug over USB in the native OpenRTX format (RTXC): FM and M17 channels,
  memory banks, message templates. The radio starts the transfer itself, no menu on the radio
  needed.
- M17 reflectors and stations as destinations, with a searchable directory of reflectors.
- *Device Memory*: the channels saved on the radio, to edit or to move into the codeplug.
- Checks the codeplug before writing. Transmit frequencies outside 136-174 and 400-480 MHz are
  refused. 🔧

**Settings of the radio**

- Device settings read and written directly: callsign, display, radio, M17, microphone and speaker.
- Frequency trim of the reference oscillator, also worked out from a measured frequency. 🔧
- Settings profiles: save to a file and load again. 🔧
- Rarely needed settings (M17 modem, transmit equalizer, receive trim) stay hidden until you press
  Ctrl+Shift+M on the *Device Settings* page. 🔧

**M17 messages and activity**

- M17 messages as a chat with one conversation per station, sending, and a history on the
  computer. 🔧
- M17 Last Heard log of the radio: read, save as CSV, clear.
- Live values of the radio (level, battery, bit errors and more), optionally logged as CSV. 🔧

**Firmware and backup**

- Firmware update through the TYT bootloader, without a key combination when the radio already runs
  this firmware. The running firmware is saved first.
- Firmware library with download from the releases repository, checked against `SHA256SUMS`, no
  GitHub login.
- Full device backup (complete SPI flash with calibration data), with a configurable folder. Writing
  it back is not possible with qRTX yet.
- Clean-up of codeplug leftovers of the vendor firmware, since 1.0.0-beta.4 also on the MD-3x0 and
  the DM-1701 (not tested there 🔧). It needs a valid OpenRTX codeplug on the radio and saves a full
  backup first. It erases the DMR user list, too.
- Battery check before flashing, full backup and clean-up. 🔧

**Program**

- Sets up USB access itself (udev rules on Linux, WinUSB driver for the bootloader on Windows). 🔧
- Finds the radio by asking it, also when other devices use the same USB ID. 🔧
- User interface in English or German (*Preferences > Language*). 🔧
- Tells you at the start when a newer qRTX or firmware is available. 🔧
- Creates shortcuts at the first start, updates itself, shows a live log and writes a test report
  for bug reports. 🔧

### New in 1.0.0-beta.6

- Delete messages: a single one, a conversation or all, also on the radio and while it is in FM.
- The four DTMF memories and the third battery display in the device settings. Settings profiles and
  test reports contain the DTMF memories: remove access codes before you share them. 🔧
- Fixed: the squelch of an FM channel went back to the default after OK, and the M17 destination of a
  channel saved on the radio was lost if it was not in the contacts. 🔧
- Fixed: *Mark as Working* could mark the wrong entry of the firmware library. 🔧

### New in 1.0.0-beta.5

- Microphone gains relative to the default, as on the radio, only values the radio can use, and a
  button to set the microphone to its defaults.
- On Wayland (for example GNOME) the windows of the AppImage have a title bar again.

### Fixed in 1.0.0-beta.4

- After a transfer another program, for example a second qRTX window, could take the port, and the
  check failed with "Permission error while locking the device". qRTX now stays on its connection
  and waits up to 3 s for a busy port. 🔧

### Fixed in 1.0.0-beta.2

- Closing the notice of the full device backup with X started the backup anyway. Closing a window
  now cancels, and long reads have a *Cancel* button. 🔧
- Warnings before writing were ignored by default. They are now always shown. 🔧

## Screenshots

<p align="center">
  <img src="doc/screenshots/channels.png" alt="qRTX main window with the channel list" width="820"><br>
  <sub>Channels: FM and M17 side by side, repeater offset instead of a TX frequency, power in watts.
  The sidebar follows the menu of the radio.</sub>
</p>

| Device settings | Destinations |
| :---: | :---: |
| <a href="doc/screenshots/device-settings.png"><img src="doc/screenshots/device-settings.png" alt="Device settings" width="400"></a> | <a href="doc/screenshots/destinations.png"><img src="doc/screenshots/destinations.png" alt="M17 destinations" width="400"></a> |
| Callsign, display, M17 and radio settings, read and written directly. | M17 reflectors and stations as the radio shows them (up to 64). |
| **Reflector directory** | **Message templates** |
| <a href="doc/screenshots/reflector-directory.png"><img src="doc/screenshots/reflector-directory.png" alt="M17 reflector directory" width="400"></a> | <a href="doc/screenshots/message-templates.png"><img src="doc/screenshots/message-templates.png" alt="Message templates" width="400"></a> |
| Pick reflectors from the official M17 host list, with search. | Ready-made texts for M17 messages on the radio. |
| **Memory banks** | **Activity** |
| <a href="doc/screenshots/memory-banks.png"><img src="doc/screenshots/memory-banks.png" alt="Memory banks" width="400"></a> | <a href="doc/screenshots/activity.png"><img src="doc/screenshots/activity.png" alt="Activity page" width="400"></a> |
| Groups of channels, as selected on the radio under *Memory Banks*. | M17 last heard list and live values of the connected radio. |
| **M17 messages** | **German interface** |
| <a href="doc/screenshots/messages.png"><img src="doc/screenshots/messages.png" alt="M17 messages as a chat" width="400"></a> | <a href="doc/screenshots/german.png"><img src="doc/screenshots/german.png" alt="Device settings in German" width="400"></a> |
| Text messages of the radio as a chat, received and sent, with a history on the computer. | English or German, set in the preferences; names of radio menus stay as on the radio. |
| **Maintenance** | **Firmware library** |
| <a href="doc/screenshots/maintenance.png"><img src="doc/screenshots/maintenance.png" alt="Maintenance page" width="400"></a> | <a href="doc/screenshots/firmware-library.png"><img src="doc/screenshots/firmware-library.png" alt="Firmware library" width="400"></a> |
| Firmware update, library, full backup, clean-up, test report, USB access. | Downloaded, imported and backed-up firmware; mark one as known good. |
| **Firmware download** | **Test report** |
| <a href="doc/screenshots/firmware-download.png"><img src="doc/screenshots/firmware-download.png" alt="Firmware download" width="400"></a> | <a href="doc/screenshots/test-report.png"><img src="doc/screenshots/test-report.png" alt="Test report" width="300"></a> |
| New firmware from the releases repository, checked against `SHA256SUMS`. | Model, firmware, hardware info and a short checklist, ready to paste. |
| **About** | |
| <a href="doc/screenshots/about.png"><img src="doc/screenshots/about.png" alt="About qRTX" width="340"></a> | |
| Origin, license and supported radios. | |

Captured from the published 1.0.0-beta.3 AppImage on Linux with a demo codeplug and no radio connected; callsigns other than DB2OE are made
up, except for repeaters and the public reflector list. Demo of the firmware itself: see
[openrtx-releases](https://github.com/UnImAtrIXzEr0/openrtx-releases#readme).

## Download and guides

qRTX and the firmware are separate projects that belong together. Their ready-to-run packages are
published in one shared releases repository,
[UnImAtrIXzEr0/openrtx-releases](https://github.com/UnImAtrIXzEr0/openrtx-releases/releases):
the current beta is
[1.0.0-beta.6](https://github.com/UnImAtrIXzEr0/openrtx-releases/releases/tag/v1.0.0-beta.6), with
qRTX and the firmware in one release. Automatic builds of `main` are published as pre-releases
named `qrtx-test-<date>-<commit>` and are not tested on a radio.

To update a qRTX you already have, see [Updating qRTX](#updating-qrtx).

qRTX guides (in this repository):

- [Installing qRTX](doc/guide/install.md): Linux and Windows, USB access.
- [Updating the firmware with qRTX](doc/guide/firmware-update.md): download, check and write firmware.
- [Backup and restore](doc/guide/backup-and-restore.md): codeplug, saved channels, full device backup, calibration.

Firmware guides (in the releases repository):

- [First installation of the firmware](https://github.com/UnImAtrIXzEr0/openrtx-releases/blob/main/docs/first-installation.md)
- [Bootloader mode](https://github.com/UnImAtrIXzEr0/openrtx-releases/blob/main/docs/bootloader-mode.md)
- [Troubleshooting](https://github.com/UnImAtrIXzEr0/openrtx-releases/blob/main/docs/troubleshooting.md)

**Before writing to a radio for the first time, create a full device backup**
(*Radio > Full Device Backup*). qRTX keeps its data under `~/.local/share/qRTX/qrtx/` (Linux) or
`%APPDATA%\qRTX\qrtx\` (Windows).

## Updating qRTX

Codeplugs, settings, backups and the firmware library are stored outside the program and stay when
you update. These steps update the program on the computer, not the
[firmware on the radio](doc/guide/firmware-update.md).

### From within qRTX (Windows and Linux)

1. Disconnect the radio, or make sure no transfer is running.
2. Open *Help > Check for Updates...*
3. Check the version in the window and click *Install*. qRTX downloads the package and checks it
   against `SHA256SUMS`.
4. Click *Restart*.
5. *Help > About* shows the new version.

From 1.0.0-beta.3 on, qRTX looks for a newer version at the start and shows a line above the tabs:
*Install...* takes you to step 3. It offers betas and stable versions; automatic, untested test
builds only if you turn on *Offer test builds, too* in the preferences.

In 1.0.0-beta.2 and older, a beta is only offered other betas and stable versions, but a test build
is offered the newest release of any kind, which is often another test build. To change from such a
test build to the beta, or if your qRTX does not have this menu entry, use the steps below.

### Windows, by hand

1. Close qRTX.
2. Download `qRTX-windows-x64.zip` from the
   [beta release](https://github.com/UnImAtrIXzEr0/openrtx-releases/releases/tag/v1.0.0-beta.6).
3. Right-click the file, choose *Extract All...* and extract it into a **new** folder. Do not start
   qRTX from inside the zip file.
4. Open the `qRTX` folder in it and start `qrtx.exe`.
5. If qRTX asks *Update the Installed qRTX?*, click *Replace* and then *Restart*. Your shortcuts now
   start the new version, and you can delete the zip file and the new folder.
6. *Help > About* shows the new version.

### Linux, by hand

1. Close qRTX.
2. Download the AppImage, check it and start it:

   ```sh
   cd "$(mktemp -d)"
   URL=https://github.com/UnImAtrIXzEr0/openrtx-releases/releases/download/v1.0.0-beta.6
   curl -fLO "$URL/qRTX-x86_64.AppImage" && curl -fLO "$URL/SHA256SUMS" &&
   sha256sum --ignore-missing -c SHA256SUMS &&
   chmod +x qRTX-x86_64.AppImage && ./qRTX-x86_64.AppImage
   ```

   The check must print `qRTX-x86_64.AppImage: OK`. If it fails, qRTX is not started.
3. If qRTX asks *Update the Installed qRTX?*, click *Replace* and then *Restart*. Your shortcuts now
   start the new version.
4. *Help > About* shows the new version.

### If qRTX does not ask

qRTX asks only when it knows the installed copy and that copy is older. Otherwise close qRTX and
replace the old program yourself: on Windows copy the content of the new `qRTX` folder over the
old one, on Linux copy the new AppImage over the old file. Keep the old file name, so that the
shortcuts still work.

## Building from source (Ubuntu 24.04)

```sh
sudo apt update
sudo apt install -y build-essential cmake git \
  qt6-base-dev qt6-base-dev-tools qt6-tools-dev qt6-tools-dev-tools qt6-l10n-tools \
  qt6-positioning-dev qt6-serialport-dev qt6-multimedia-dev \
  libyaml-cpp-dev librsvg2-bin libusb-1.0-0-dev

git clone https://github.com/UnImAtrIXzEr0/qRTX.git ~/src/qRTX
cmake -S ~/src/qRTX -B ~/src/qRTX/build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr/local -DINSTALL_UDEV_PATH=/etc/udev/rules.d
cmake --build ~/src/qRTX/build -j"$(nproc)"
sudo cmake --install ~/src/qRTX/build && sudo ldconfig
```

Start it with `qrtx` (not with `sudo`). qRTX uses its own name, so it can be installed next to a
packaged qdmr. More build details: [BUILD.md](BUILD.md). An earlier checkout of the old fork
(`~/src/qdmr` from `UnImAtrIXzEr0/qdmr`) can be switched over with
`git -C ~/src/qdmr remote set-url origin https://github.com/UnImAtrIXzEr0/qRTX.git` followed by
`git -C ~/src/qdmr fetch origin && git -C ~/src/qdmr checkout -B main origin/main`.

To follow upstream qdmr in a clone of this repository:

```sh
git remote add upstream https://github.com/hmatuschek/qdmr.git
git fetch upstream
```

## Credits

- **Hannes Matuschek, DM3MAT**, author of [qdmr](https://github.com/hmatuschek/qdmr), and all
  [qdmr contributors](https://github.com/hmatuschek/qdmr/graphs/contributors): qRTX is built on
  their work.
- **The OpenRTX team** and all [OpenRTX contributors](https://github.com/OpenRTX/OpenRTX/graphs/contributors)
  for the firmware.
- **Wojciech Kaczmarski, SP5WWP**, and the [M17 Project](https://m17project.org) for the open M17
  protocol.
- **[radio_tool](https://github.com/v0l/radio_tool)** (v0l and contributors) for the TYT firmware
  format and flash sequence that qRTX follows.
- **Pete Batard** for [libwdi](https://github.com/pbatard/libwdi), used to install the WinUSB
  driver on Windows.
- DB2OE edition (OpenRTX support, qRTX changes) maintained by Dennis, DB2OE.

## License

qRTX - programming tool for radios running OpenRTX, based on qdmr.
Copyright (C) 2019-2026 Hannes Matuschek, DM3MAT, and the qdmr contributors.
OpenRTX additions copyright (C) 2026 Dennis, DB2OE.

This program is free software: you can redistribute it and/or modify it under the terms of the
GNU General Public License as published by the Free Software Foundation, either version 3 of the
License, or (at your option) any later version. See [LICENSE](LICENSE) for the full text.

This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without
even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
General Public License for more details.

The packages bundle Qt 6 (LGPL-3.0), libusb (LGPL-2.1), yaml-cpp (MIT) and their dependencies
under their own licenses; the Windows package also contains `qrtx-usb-driver.exe` (wdi-simple
from libwdi, LGPL-3.0). The firmware format handling follows radio_tool (GPL-3.0).

"OpenRTX", "M17", "TYT", "Retevis" and other names are used only to describe compatibility; this
project is not affiliated with or endorsed by their owners.

---

<!-- German version of the text above. Change both together. -->

# Deutsch: qRTX

**qRTX** ist ein Programmierwerkzeug für **TYT MD-UV380 / MD-UV390** und **Retevis RT3S**
(MD-UV3x0-Familie) sowie **TYT MD-380 / MD-390** und **Retevis RT3** (MD-3x0-Familie) mit der **OpenRTX-Firmware, DB2OE Edition**: Codeplug, M17-Reflektoren und
Stationen, Geräteeinstellungen, Sicherungen und Firmware-Updates über USB, unter Linux und Windows.

qRTX ist ein Fork von [**qdmr**](https://github.com/hmatuschek/qdmr), der Codeplug-Software von
**Hannes Matuschek, DM3MAT**. Fast der gesamte Code ist seine Arbeit und die der Mitwirkenden an
qdmr, die vollständige Geschichte von qdmr ist in diesem Repository erhalten. qRTX ist keine
offizielle Version von qdmr oder OpenRTX und wird von deren Autoren nicht unterstützt: Bitte melde
Probleme mit qRTX [hier](https://github.com/UnImAtrIXzEr0/qRTX/issues), nicht beim qdmr-Projekt.

| | |
| --- | --- |
| Firmware für das Funkgerät | [UnImAtrIXzEr0/OpenRTX](https://github.com/UnImAtrIXzEr0/OpenRTX) (Fork von [OpenRTX](https://github.com/OpenRTX/OpenRTX)) |
| Downloads und Anleitungen | [UnImAtrIXzEr0/openrtx-releases](https://github.com/UnImAtrIXzEr0/openrtx-releases) |
| Ursprung von qRTX | [hmatuschek/qdmr](https://github.com/hmatuschek/qdmr), [qdmr-Handbuch](https://static.dm3mat.de/qdmr/manual/) |
| Ursprüngliche README von qdmr | [README.qdmr.md](README.qdmr.md) |

Die Menünamen stehen hier wie in der englischen Oberfläche. In der deutschen Oberfläche heißen zum
Beispiel *Radio* „Funkgerät“, *Help* „Hilfe“ und *Preferences* „Einstellungen“.

## Unterstützte Funkgeräte

| Funkgerät | Firmware | Stand |
| --- | --- | --- |
| TYT MD-UV380 / MD-UV390, Retevis RT3S (MD-UV3x0) | OpenRTX, DB2OE Edition | unterstützt, am Gerät getestet |
| TYT MD-380 / MD-390, Retevis RT3 (MD-3x0) | OpenRTX, DB2OE Edition | **neu in 1.0.0-beta.4**: An einem UHF-MD-380 wurden mit qRTX unter Linux die Einstellungen gelesen und ein Kanal geschrieben. Alles andere ist auf diesen Geräten ungetestet. Zum Schreiben eines Codeplugs ist die Firmware 1.0.0-beta.4 oder neuer nötig |
| Baofeng DM-1701 / Retevis RT84 | OpenRTX, DB2OE Edition | **experimentell**: kein dokumentierter Test von qRTX mit diesem Gerät; die Firmware hatte einen ersten Test durch einen Tester |

qRTX und die Änderungen an der Firmware werden hauptsächlich am MD-UV3x0 entwickelt. Die Firmware wird
auch für andere Funkgeräte gebaut, siehe den
[Teststand der Firmware](https://github.com/UnImAtrIXzEr0/openrtx-releases#unterstützte-funkgeräte).
qRTX unterstützt diese Geräte nicht.

Bei MD-3x0 und DM-1701 sichert qRTX vor jedem Schreiben eines Codeplugs den Speicher und die
Kalibrierung.

qRTX prüft das Funkgerät vor jeder Übertragung. Andere Funkgeräte, die Hersteller-Firmware und andere
OpenRTX-Builds werden erkannt und **nie beschrieben**. Die DMR-Geräte von qdmr bietet qRTX nicht an,
nimm dafür qdmr.

## Funktionen

Stand 1.0.0-beta.6. Einträge mit 🔧 sind mit einem lokalen Build, automatischen Tests oder einem
simulierten Funkgerät geprüft, haben aber noch keinen dokumentierten Test mit einem echten Gerät. Die
übrigen wurden an einem RT3S mit qRTX unter Linux benutzt. Unter Windows sind das Finden des
Funkgeräts und die Einrichtung des Treibers noch nicht bestätigt.

**Codeplug**

- Codeplug über USB im eigenen OpenRTX-Format (RTXC) lesen und schreiben: FM- und M17-Kanäle,
  Speicherbänke, Nachrichtenvorlagen. Das Funkgerät startet die Übertragung selbst, ein Menü am Gerät
  ist nicht nötig.
- M17-Reflektoren und Stationen als Ziele, mit durchsuchbarem Reflektorverzeichnis.
- *Device Memory*: die am Funkgerät gespeicherten Kanäle, zum Bearbeiten oder Übernehmen in den
  Codeplug.
- Prüft den Codeplug vor dem Schreiben. Sendefrequenzen außerhalb von 136-174 und 400-480 MHz werden
  abgelehnt. 🔧

**Einstellungen des Funkgeräts**

- Geräteeinstellungen direkt lesen und schreiben: Rufzeichen, Anzeige, Funk, M17, Mikrofon und
  Lautsprecher.
- Frequenzabgleich des Referenzoszillators, auf Wunsch aus einer gemessenen Frequenz berechnet. 🔧
- Einstellungsprofile: in eine Datei speichern und wieder laden. 🔧
- Selten gebrauchte Einstellungen (M17-Modem, Sende-Equalizer, Empfangsabgleich) bleiben verborgen,
  bis du auf der Seite *Device Settings* Strg+Umschalt+M drückst. 🔧

**M17-Nachrichten und Aktivität**

- M17-Nachrichten als Chat mit einem Gespräch je Station, mit Senden und einem Verlauf auf dem
  Computer. 🔧
- Last-Heard-Liste des Funkgeräts: lesen, als CSV speichern, löschen.
- Aktuelle Messwerte des Funkgeräts (Pegel, Batterie, Bitfehler und mehr), auf Wunsch als CSV
  mitgeschrieben. 🔧

**Firmware und Sicherung**

- Firmware-Update über den TYT-Bootloader, ohne Tastenkombination, wenn diese Firmware schon läuft.
  Die laufende Firmware wird vorher gesichert.
- Firmware-Bibliothek mit Download aus dem Release-Repository, geprüft gegen `SHA256SUMS`, ohne
  GitHub-Anmeldung.
- Vollsicherung des Geräts (kompletter SPI-Flash mit Kalibrierdaten), Ordner einstellbar.
  Zurückspielen kann qRTX sie noch nicht.
- Entfernen von Codeplug-Resten der Hersteller-Firmware, seit 1.0.0-beta.4 auch bei MD-3x0 und DM-1701
  (dort ungetestet 🔧). Dafür muss ein gültiger OpenRTX-Codeplug im Gerät sein, und qRTX macht vorher
  eine Vollsicherung. Auch die DMR-Benutzerliste wird gelöscht.
- Batterieprüfung vor Flashen, Vollsicherung und Aufräumen. 🔧

**Programm**

- Richtet den USB-Zugriff selbst ein (udev-Regeln unter Linux, WinUSB-Treiber für den Bootloader unter
  Windows). 🔧
- Findet das Funkgerät durch Nachfragen, auch wenn andere Geräte dieselbe USB-Kennung haben. 🔧
- Oberfläche auf Englisch oder Deutsch (*Preferences > Language*). 🔧
- Meldet beim Start, wenn es ein neueres qRTX oder eine neuere Firmware gibt. 🔧
- Legt beim ersten Start Verknüpfungen an, aktualisiert sich selbst, zeigt ein mitlaufendes Protokoll
  und schreibt einen Testbericht für Fehlermeldungen. 🔧

### Neu in 1.0.0-beta.6

- Nachrichten löschen: eine einzelne, ein Gespräch oder alle, auch im Funkgerät und während es auf FM
  steht.
- Die vier DTMF-Speicher und die dritte Batterieanzeige in den Geräteeinstellungen. Profile und
  Testberichte enthalten die DTMF-Speicher: Entferne Zugangscodes, bevor du sie weitergibst. 🔧
- Behoben: Die Rauschsperre eines FM-Kanals sprang nach OK auf den Standardwert, und das M17-Ziel eines
  am Funkgerät gespeicherten Kanals ging verloren, wenn es nicht in den Kontakten stand. 🔧
- Behoben: *Mark as Working* konnte den falschen Eintrag der Firmware-Bibliothek markieren. 🔧

### Neu in 1.0.0-beta.5

- Mikrofonverstärkungen relativ zum Standardwert wie am Funkgerät, nur Werte, die das Funkgerät
  nutzen kann, und ein Knopf, der das Mikrofon auf die Standardwerte setzt.
- Unter Wayland (zum Beispiel GNOME) haben die Fenster des AppImage wieder eine Titelleiste.

### Behoben in 1.0.0-beta.4

- Nach einer Übertragung konnte ein anderes Programm, zum Beispiel ein zweites qRTX-Fenster, den Port
  belegen, und die Prüfung brach mit „Permission error while locking the device“ ab. Jetzt behält qRTX
  seine Verbindung und wartet bis zu 3 s auf einen belegten Port. 🔧

### Behoben in 1.0.0-beta.2

- Wer den Hinweis zur Vollsicherung mit X schloss, startete die Sicherung trotzdem. Jetzt bricht das
  Schließen eines Fensters ab, und lange Lesevorgänge haben einen Knopf *Cancel*. 🔧
- Warnungen vor dem Schreiben wurden ab Werk übergangen. Jetzt werden sie immer angezeigt. 🔧

## Bilder

Die Bilder stehen oben unter [Screenshots](#screenshots), eines davon zeigt die deutsche Oberfläche.
Sie stammen aus dem veröffentlichten AppImage von 1.0.0-beta.3 unter Linux, mit einem Demo-Codeplug und
ohne angeschlossenes Funkgerät. Rufzeichen außer DB2OE sind erfunden, ausgenommen Relais und das
öffentliche Reflektorverzeichnis.

## Download und Anleitungen

qRTX und die Firmware sind getrennte Projekte, die zusammengehören. Die fertigen Pakete von beiden
stehen in einem gemeinsamen Release-Repository,
[UnImAtrIXzEr0/openrtx-releases](https://github.com/UnImAtrIXzEr0/openrtx-releases/releases): Die
aktuelle Beta ist
[1.0.0-beta.6](https://github.com/UnImAtrIXzEr0/openrtx-releases/releases/tag/v1.0.0-beta.6), mit qRTX
und Firmware in einem Release. Automatische Builds von `main` erscheinen als Vorabversionen mit dem
Namen `qrtx-test-<Datum>-<Commit>` und sind nicht am Funkgerät getestet.

Wenn du qRTX schon hast, siehe [qRTX aktualisieren](#qrtx-aktualisieren).

Anleitungen zu qRTX (in diesem Repository, auf Englisch):

- [qRTX installieren](doc/guide/install.md): Linux und Windows, USB-Zugriff.
- [Firmware mit qRTX aktualisieren](doc/guide/firmware-update.md): herunterladen, prüfen und schreiben.
- [Sichern und Wiederherstellen](doc/guide/backup-and-restore.md): Codeplug, gespeicherte Kanäle,
  Vollsicherung, Kalibrierung.

Anleitungen zur Firmware (im Release-Repository, auf Englisch):

- [Erstinstallation der Firmware](https://github.com/UnImAtrIXzEr0/openrtx-releases/blob/main/docs/first-installation.md)
- [Bootloader-Modus](https://github.com/UnImAtrIXzEr0/openrtx-releases/blob/main/docs/bootloader-mode.md)
- [Fehlersuche](https://github.com/UnImAtrIXzEr0/openrtx-releases/blob/main/docs/troubleshooting.md)

**Mach eine Vollsicherung, bevor du ein Funkgerät zum ersten Mal beschreibst**
(*Radio > Full Device Backup*). qRTX legt seine Daten unter `~/.local/share/qRTX/qrtx/` (Linux) oder
`%APPDATA%\qRTX\qrtx\` (Windows) ab.

## qRTX aktualisieren

Codeplugs, Einstellungen, Sicherungen und die Firmware-Bibliothek liegen außerhalb des Programms und
bleiben beim Update erhalten. Diese Schritte aktualisieren das Programm auf dem Computer, nicht die
[Firmware auf dem Funkgerät](doc/guide/firmware-update.md).

### Aus qRTX heraus (Windows und Linux)

1. Trenne das Funkgerät oder achte darauf, dass keine Übertragung läuft.
2. Öffne *Help > Check for Updates...* (deutsch: *Hilfe > Nach Updates suchen...*).
3. Prüfe die Version im Fenster und klicke auf *Install* (*Installieren*). qRTX lädt das Paket
   herunter und prüft es gegen `SHA256SUMS`.
4. Klicke auf *Restart* (*Neu starten*).
5. *Help > About* (*Hilfe > Über qRTX*) zeigt die neue Version.

Ab 1.0.0-beta.3 sucht qRTX beim Start nach einer neueren Version und zeigt eine Zeile über den Tabs:
*Install...* bringt dich zu Schritt 3. Angeboten werden Betas und stabile Versionen, automatische,
ungetestete Test-Builds nur, wenn du in den Einstellungen *Offer test builds, too* (*Auch Test-Builds
anbieten*) einschaltest.

In 1.0.0-beta.2 und älter bekommt eine Beta nur andere Betas und stabile Versionen angeboten, ein
Test-Build dagegen das neueste Release jeder Art, oft also einen weiteren Test-Build. Für den Wechsel
von einem solchen Test-Build zur Beta, oder wenn dein qRTX diesen Menüpunkt nicht hat, nimm die
folgenden Schritte.

### Windows, von Hand

1. Schließe qRTX.
2. Lade `qRTX-windows-x64.zip` aus dem
   [Beta-Release](https://github.com/UnImAtrIXzEr0/openrtx-releases/releases/tag/v1.0.0-beta.6)
   herunter.
3. Klicke mit der rechten Maustaste auf die Datei, wähle *Alle extrahieren...* und entpacke sie in
   einen **neuen** Ordner. Starte qRTX nicht direkt aus der ZIP-Datei.
4. Öffne darin den Ordner `qRTX` und starte `qrtx.exe`.
5. Fragt qRTX *Update the Installed qRTX?* (*Installiertes qRTX aktualisieren?*), klicke auf *Replace*
   (*Ersetzen*) und danach auf *Restart* (*Neu starten*). Deine Verknüpfungen starten jetzt die neue
   Version, die ZIP-Datei und den neuen Ordner kannst du löschen.
6. *Help > About* zeigt die neue Version.

### Linux, von Hand

1. Schließe qRTX.
2. Lade das AppImage herunter, prüfe es und starte es:

   ```sh
   cd "$(mktemp -d)"
   URL=https://github.com/UnImAtrIXzEr0/openrtx-releases/releases/download/v1.0.0-beta.6
   curl -fLO "$URL/qRTX-x86_64.AppImage" && curl -fLO "$URL/SHA256SUMS" &&
   sha256sum --ignore-missing -c SHA256SUMS &&
   chmod +x qRTX-x86_64.AppImage && ./qRTX-x86_64.AppImage
   ```

   Die Prüfung muss `qRTX-x86_64.AppImage: OK` ausgeben. Schlägt sie fehl, startet qRTX nicht.
3. Fragt qRTX *Update the Installed qRTX?* (*Installiertes qRTX aktualisieren?*), klicke auf *Replace*
   (*Ersetzen*) und danach auf *Restart* (*Neu starten*). Deine Verknüpfungen starten jetzt die neue
   Version.
4. *Help > About* zeigt die neue Version.

### Wenn qRTX nicht fragt

qRTX fragt nur, wenn es die installierte Kopie kennt und diese älter ist. Sonst schließe qRTX und
ersetze das alte Programm selbst: Kopiere unter Windows den Inhalt des neuen Ordners `qRTX` über den
alten, unter Linux das neue AppImage über die alte Datei. Behalte den alten Dateinamen, damit die
Verknüpfungen weiter funktionieren.

## Aus dem Quellcode bauen (Ubuntu 24.04)

Die Befehle stehen oben unter [Building from source](#building-from-source-ubuntu-2404), weitere
Einzelheiten in [BUILD.md](BUILD.md) (Englisch). Starte das Programm danach mit `qrtx`, nicht mit
`sudo`. qRTX hat einen eigenen Namen und lässt sich deshalb neben einem qdmr aus der Paketverwaltung
installieren.

## Danksagung

- **Hannes Matuschek, DM3MAT**, Autor von [qdmr](https://github.com/hmatuschek/qdmr), und alle
  [Mitwirkenden an qdmr](https://github.com/hmatuschek/qdmr/graphs/contributors): qRTX baut auf ihrer
  Arbeit auf.
- **Das OpenRTX-Team** und alle
  [Mitwirkenden an OpenRTX](https://github.com/OpenRTX/OpenRTX/graphs/contributors) für die Firmware.
- **Wojciech Kaczmarski, SP5WWP**, und das [M17 Project](https://m17project.org) für das offene
  M17-Protokoll.
- **[radio_tool](https://github.com/v0l/radio_tool)** (v0l und Mitwirkende) für das Firmware-Format
  von TYT und den Ablauf beim Flashen, dem qRTX folgt.
- **Pete Batard** für [libwdi](https://github.com/pbatard/libwdi), das unter Windows den
  WinUSB-Treiber installiert.
- Die DB2OE Edition (OpenRTX-Unterstützung, Änderungen in qRTX) pflegt Dennis, DB2OE.

## Lizenz

qRTX ist freie Software unter der **GNU General Public License, Version 3 oder später**, und kommt
**ohne jede Gewährleistung**. Copyright (C) 2019-2026 Hannes Matuschek, DM3MAT, und die Mitwirkenden an
qdmr; OpenRTX-Ergänzungen Copyright (C) 2026 Dennis, DB2OE. Maßgeblich sind der englische Text oben
unter [License](#license) und die Datei [LICENSE](LICENSE).

Die Pakete enthalten Qt 6 (LGPL-3.0), libusb (LGPL-2.1), yaml-cpp (MIT) und deren Abhängigkeiten unter
ihren eigenen Lizenzen, das Windows-Paket außerdem `qrtx-usb-driver.exe` (wdi-simple aus libwdi,
LGPL-3.0). Der Umgang mit dem Firmware-Format folgt radio_tool (GPL-3.0).

„OpenRTX“, „M17“, „TYT“, „Retevis“ und andere Namen dienen nur dazu, die Kompatibilität zu
beschreiben. Dieses Projekt ist nicht mit den Inhabern verbunden und wird nicht von ihnen unterstützt.
