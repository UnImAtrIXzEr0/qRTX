# qRTX

**qRTX** is a programming tool for the **TYT MD-UV380 / MD-UV390** and the **Retevis RT3S**
(MD-UV3x0 family) running the **OpenRTX firmware, DB2OE edition**: codeplug, M17 reflectors and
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
| TYT MD-380 / MD-390, Retevis RT3 (MD-3x0) | OpenRTX, DB2OE edition | **experimental**: qRTX has no recorded test with these radios. Writing a codeplug needs a firmware newer than v1.0.0-beta.3 |
| Baofeng DM-1701 / Retevis RT84 | OpenRTX, DB2OE edition | **experimental**: qRTX has no recorded test with this radio; the firmware had a first test by one tester |

qRTX and the firmware changes are developed mainly on the MD-UV3x0. The firmware is also built for
other radios, see the
[firmware test status](https://github.com/UnImAtrIXzEr0/openrtx-releases#supported-radios);
qRTX does not support those.

On the experimental radios qRTX saves the memory and the calibration before every codeplug write.

qRTX checks the radio before every transfer. Other radios, the vendor firmware and other OpenRTX
builds are detected and **never written**. The DMR radios of qdmr are not offered in qRTX; use
qdmr for them.

## Features

As of 1.0.0-beta.3. Entries marked 🔧 are checked with a local build, automatic tests or a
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
- M17 Last Heard log of the radio: read, save as CSV, clear. 🔧
- Live values of the radio (level, battery, bit errors and more), optionally logged as CSV. 🔧

**Firmware and backup**

- Firmware update through the TYT bootloader, without a key combination when the radio already runs
  this firmware. The running firmware is saved first.
- Firmware library with download from the releases repository, checked against `SHA256SUMS`, no
  GitHub login.
- Full device backup (complete SPI flash with calibration data), with a configurable folder.
- Clean-up of codeplug leftovers of the vendor firmware.
- Battery check before flashing, full backup and clean-up. 🔧

**Program**

- Sets up USB access itself (udev rules on Linux, WinUSB driver for the bootloader on Windows). 🔧
- Finds the radio by asking it, also when other devices use the same USB ID. 🔧
- User interface in English or German (*Preferences > Language*). 🔧
- Tells you at the start when a newer qRTX or firmware is available. 🔧
- Creates shortcuts at the first start, updates itself, shows a live log and writes a test report
  for bug reports. 🔧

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
[1.0.0-beta.3](https://github.com/UnImAtrIXzEr0/openrtx-releases/releases/tag/v1.0.0-beta.3), with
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
   [beta release](https://github.com/UnImAtrIXzEr0/openrtx-releases/releases/tag/v1.0.0-beta.3).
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
   URL=https://github.com/UnImAtrIXzEr0/openrtx-releases/releases/download/v1.0.0-beta.3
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
