# Backup and restore

All backups are made with qRTX over the normal USB connection, with the radio switched on and
running the OpenRTX firmware, DB2OE edition. qRTX starts each transfer itself, no radio menu is needed.

| What | In qRTX | Contains | Restore |
| --- | --- | --- | --- |
| Codeplug | *Radio > Read from Radio* | Channels, banks, contacts, M17 reflectors and stations. Shows the device settings too, they are written on their own page | *Radio > Write to Radio* |
| Saved channels | Memory bank *Device Memory* in the codeplug | Channels saved on the radio with *Save Channel* | Written with the codeplug, only when they changed |
| Full device backup | *Radio > Full Device Backup...* | Complete 16 MB external flash and calibration | Not possible with qRTX yet, keep it for a repair |
| Firmware | *Firmware Library > Back Up from Radio* | Firmware currently on the radio | *Write to Radio...* |

Where qRTX stores them:

* Backups of the radio (flash and calibration of each read, full device backups, saved channels
  before they were replaced): `Documents/qRTX/Backups` in your home folder. Change it under
  *File > Preferences > Backups*; *Open* there and *Open Folder* after a full device backup show
  the folder.
* Firmware library: Linux `~/.local/share/qRTX/qrtx/firmware/`, Windows
  `%APPDATA%\qRTX\qrtx\firmware\`.

qRTX versions before December 17, 2026 saved the backups in `openrtx-uv390-backups/` inside the
application data folder (Linux `~/.local/share/qRTX/qrtx/`, Windows `%APPDATA%\qRTX\qrtx\`).
They stay there, qRTX neither moves nor deletes them; the preferences show that folder while it
holds backups. qRTX still keeps its working copies there (`latest.bin`, `devmem-latest.bin`),
they are compared with before the next write.

Older qRTX versions used a `DM3MAT` folder instead of `qRTX`. The current version copies
that data over on its first start and leaves the old folder in place.

The first calibration backup in a backup folder is also kept as `calibration-first.bin` and never
overwritten.
Before saved channels are replaced, the old ones are kept as `devmem-before-write-<date>.bin`.
Copy this folder somewhere safe after the first installation.
