# QDMR, a GUI application and command line tool to program DMR radios
<a href="https://translate.codeberg.org/projects/qdmr/">
 <img src="https://translate.codeberg.org/widgets/qdmr/-/graphical-user-interface/svg-badge.svg"
      alt="Translation status">
</a>

![qdmr channel editor](https://raw.githubusercontent.com/hmatuschek/qdmr/master/doc/fig/qdmr-channels.png "The qdmr CPS software.")

*qdmr* is a graphical user interface (GUI) application that allows to program several types of DMR radios.
To this end, it aims at being a more universal codeplug programming software (CPS) compared to the
device and even revision specific CPSs provided by the manufacturers. The goal of this project is to
provide a **single**, **comfortable**, [**well-documented**](https://static.dm3mat.de/qdmr/manual/) 
and **platform-independent** CPS for several types of (mainly Chinese) DMR radios.

## Supported Radios 
Currently, there are only few radios that are supported

  * OpenGD77, OpenRD5R, etc. firmware (since version 0.4.0)
  * OpenUV390, OpenDM1701, etc. firmware (since version 0.13.0)
  * Radioddity GD77 (since version 0.8.1)
  * Radioddity GD73 (since version 0.12.0)
  * Baofeng/Radioddity RD-5R & RD-5R+ (since version 0.2.0)
  * TYT MD-390 / Retevis RT8 (since version 0.9.0)
  * TYT MD-UV380 (since version 0.9.0)
  * TYT MD-UV390 / Retevis RT3S (since version 0.3.0)
  * TYT MD-2017 / Retevis RT82 (since version 0.9.0)
  * Anytone AT-D878UV (since version 0.5.0)
  * Anytone AT-D868UVE (since version 0.7.0)
  * Anytone AT-D878UVII (since version 0.8.0)
  * Anytone AT-D578UV (since version 0.8.0)
  * Anytone AT-D578UV II (since version 0.13.0)
  * Anytone AT-D168UV (since version 0.15.0)
  * BTECH DM-1701 / Retevis RT84 (since version 0.10.0)
  * BTECH BF-1801A6 (since version 0.12.0)
  * BTECH DMR-6x2 (since version 0.11.0)
  * BTECH DMR-6x2 PRO (since version 0.13.0)
  * Baofeng DM-32UV (since version 0.14.0)

A more [detailed list](https://dm3mat.de/software/qdmr) is also available. 


## Questions?

  * Have a look at the [discussions](https://github.com/hmatuschek/qdmr/discussions), maybe your questions has already been answered.
  * There is a *Matrix* chat at [#qdmr:darc.de](https://matrix.to/#/#qdmr:darc.de).
  * You can also follow me at [mastodon](https://mastodon.radio/@dm3mat), where I usually announce new releases.


## Want to help?

  * If you find any bugs or have suggestions to improve qdmr, consider [opening an issue](https://github.com/hmatuschek/qdmr/issues/new) or participate in one of the [discussions](https://github.com/hmatuschek/qdmr/discussions). 
  * If you want to help translating qdmr in your language, checkout [qdmr's weblate project](https://translate.codeberg.org/projects/qdmr/graphical-user-interface/).


## Ecosystem
As *qdmr* gets more and more popular with Linux HAMs, the ecosystem around it grows too. These are 
tools, that make your day-to-day usage of *qdmr* easier, by providing features, not covered in 
qdmr or dmrconf.

  * **[dmrfill](https://github.com/jancona/dmrfill)** -- Automatically extemds a qdmr YAML file with repeaters from a selected region. Get them all with one single command.
  * **[anytone-emu](https://github.com/dmr-tools/anytone-emu)** -- A tool for emulating radios, reverse engineering and documenting codeplugs. Also generates some [codeplug documentation](https://dmr-tools.github.io/codeplugs/).
  

## Releases
<a href="https://repology.org/project/qdmr/versions">
 <img src="https://repology.org/badge/vertical-allrepos/qdmr.svg" alt="Packaging status" align="right">
</a>

 * **[Version 0.15.1](https://github.com/hmatuschek/qdmr/releases/tag/v0.15.1)** -- Bugfix release.
 * **[Version 0.15.0](https://github.com/hmatuschek/qdmr/releases/tag/v0.15.0)** -- Added support for AnyTone AT-D168UV, added common settings.
 * **[Version 0.14.1](https://github.com/hmatuschek/qdmr/releases/tag/v0.14.1)** -- Added support for Baofeng DM-32UV, added AM channels.
 * **[Version 0.13.3](https://github.com/hmatuschek/qdmr/releases/tag/v0.13.3)** -- Added support BTech DMR6X2PRO and OpenUV390.
 * **[Version 0.12.3](https://github.com/hmatuschek/qdmr/releases/tag/v0.12.3)** -- Added support BTech DR-1801UV (A6, still unstable) and Radioddity GD-73.
 * **[Version 0.11.3](https://github.com/hmatuschek/qdmr/releases/tag/v0.11.3)** -- Added proper support for BTech DMR-6X2UV, device specific settings for AnyTone devices, some bugfixes.
 * **[Version 0.10.4](https://github.com/hmatuschek/qdmr/releases/tag/v0.10.4)** -- Added support for BTech DM1701, some bugfixes.
 * **[Version 0.9.3](https://github.com/hmatuschek/qdmr/releases/tag/v0.9.3)** -- Reworked core library, added support for TyT MD-2017/Retevis RT82, TyT MD-390/Retevis RT8 & TyT MD-UV380.
 * **[Version 0.8.1](https://github.com/hmatuschek/qdmr/releases/tag/v0.8.1)** -- Fixed Radioddity GD-77 support (callsign db still buggy).
 * **[Version 0.7.0](https://github.com/hmatuschek/qdmr/releases/tag/v0.7.0)** -- Added AT-D868UVE support and many bugfixes.
 * **[Version 0.6.0](https://github.com/hmatuschek/qdmr/releases/tag/v0.6.4)** -- Added APRS & roaming for AT-D878UV.
 * **[Version 0.5.0](https://github.com/hmatuschek/qdmr/releases/tag/v0.5.0)** -- Added support for Anytone AT-D878UV.
 * **[Version 0.4.0](https://github.com/hmatuschek/qdmr/releases/tag/v0.4.0)** -- Added Open GD77 support.
 * **[Version 0.2.1](https://github.com/hmatuschek/qdmr/releases/tag/v0.2.1)** -- First public release.


## Install
There are several ways to install qdmr on your system ranging from simple app-package downloads to building qdmr from its sources. For a detailed list of instructions for your system, read the [install instructions](https://dm3mat.de/software/qdmr/install). Some distributions (see badge above) already added qdmr, thus easing the install using the system package manager.

### Install qRTX (this fork) on Ubuntu 24.04

This fork is installed as **qRTX** (`qrtx`, "qdmr for OpenRTX"). It adds the TYT MD-UV380/390 and
Retevis RT3S running OpenRTX (M17 contacts and channels, automatic detection, codeplug transfer
without using the radio menu) and fixes reading OpenGD77 radios on Linux. Because of its own name it
can be installed next to a packaged qdmr. The following block installs the build dependencies, builds
qRTX and dmrconf, installs them to `/usr/local` together with the udev rules, and gives your user
access to serial ports. Paste it into a terminal as a whole:

```sh
# Build dependencies
sudo apt update
sudo apt install -y build-essential cmake git \
  qt6-base-dev qt6-base-dev-tools qt6-tools-dev qt6-tools-dev-tools qt6-l10n-tools \
  qt6-positioning-dev qt6-serialport-dev qt6-multimedia-dev \
  libyaml-cpp-dev librsvg2-bin libusb-1.0-0-dev

# Get or update the sources
if [ -d ~/src/qdmr/.git ]; then
  git -C ~/src/qdmr pull --ff-only
else
  git clone https://github.com/UnImAtrIXzEr0/qdmr.git ~/src/qdmr
fi

# Build and install to /usr/local (includes /etc/udev/rules.d/99-qdmr.rules)
cmake -S ~/src/qdmr -B ~/src/qdmr/build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr/local -DINSTALL_UDEV_PATH=/etc/udev/rules.d
cmake --build ~/src/qdmr/build -j"$(nproc)"
sudo cmake --install ~/src/qdmr/build && sudo ldconfig

# Remove an earlier install of this fork under the old name
sudo rm -f /usr/local/bin/qdmr /usr/local/share/applications/qdmr.desktop

# Activate the udev rules and allow your user to open serial ports
sudo udevadm control --reload-rules && sudo udevadm trigger
sudo usermod -aG dialout "$USER"
hash -r
which -a qrtx dmrconf
```

Log out and in again (or reboot) once, so the `dialout` group membership takes effect. Start it with
`qrtx` or from the application menu (qRTX); do not run it with `sudo`. On the first start, qRTX takes
over the settings and OpenRTX flash backups of an earlier install as qdmr.

To update later, run the same block again; it pulls the latest sources and reinstalls.

### MD-UV380/390 and RT3S running OpenRTX

qRTX transfers the codeplug through the radio's flash backup and restore (XMODEM over the USB serial
port). It needs the OpenRTX fork UnImAtrIXzEr0/OpenRTX; stock OpenRTX and upstream qdmr cannot do this.

 * **Read:** connect the radio and click *Read codeplug*. qRTX detects the radio and starts the
   backup itself; the radio restarts afterwards. With older firmware of the fork, qRTX asks you to
   select *Menu > Backup & Restore > Backup* on the radio and press PTT instead.
 * **Write:** read the codeplug once first; qRTX keeps the flash image under
   `~/.local/share/DM3MAT/qrtx/openrtx-uv390-backups/` and only changes the codeplug areas of it.
   Click *Write codeplug*; qRTX starts the restore itself (older firmware: *Restore* in the menu).
 * The radio refuses to start a transfer while it is transmitting.
 * M17 contacts are named like the destination, for example `M17-DEU B`, `UNLINK`, `INFO` or `ECHO`.
   On the radio, in M17 mode, hold the function key and turn the channel knob (or use Moni+1 and
   Moni+3) to step through them.

### Firmware update and firmware backup (MD-UV3x0 / RT3S)

*Radio > Update Firmware...* writes a firmware file (OpenRTX `openrtx_mduv3x0_wrap`, a raw
OpenRTX `.bin`, or vendor firmware in the TYT container) through the radio's TYT bootloader.
*Radio > Firmware Library...* lists everything qRTX has stored under
`~/.local/share/DM3MAT/qrtx/firmware/` (Windows: `%APPDATA%\DM3MAT\qrtx\firmware`).

 * Before writing, qRTX saves the firmware that is on the radio, if the radio runs this OpenRTX
   fork with firmware backup support (`ORTX-READ-FW`). The original TYT/Retevis firmware cannot be
   read out in full, so keep the vendor firmware file if you want to go back to it.
 * Bootloader mode: switch the radio off, hold PTT and the button above it, switch it on (LED
   blinks red/green). The radio is then USB device `0483:df11`. On Linux the udev rules of this
   package allow access; on Windows install the WinUSB driver for it once (e.g. with Zadig).
 * qRTX only writes the firmware area (from `0x0800C000`). The bootloader is never written, so
   a failed update can always be repeated in bootloader mode. Codeplug and calibration live in
   the SPI flash and are not touched.
 * The bootloader itself is read and stored (read only) for a repair with a debug adapter.
 * *Download...* in the firmware library lists the releases and test builds of the public
   releases repository (default `UnImAtrIXzEr0/openrtx-releases`, changeable in the dialog) and
   stores the chosen `openrtx_mduv3x0.bin` after checking it against the release's `SHA256SUMS`.
   No GitHub login is needed.
 * File format and flash sequence follow [radio_tool](https://github.com/v0l/radio_tool) (GPL-3.0).

## License
qdmr - A GUI application and command-line-tool to program DMR radios.
Copyright (C) 2019-2026 Hannes Matuschek, DM3MAT

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program; if not, write to the Free Software Foundation, Inc.,
51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
