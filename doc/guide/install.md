# Installing qRTX

qRTX is the programming software for the MD-UV380 / MD-UV390 / RT3S and the MD-380 / MD-390 / RT3 running the
[OpenRTX firmware, DB2OE edition](https://github.com/UnImAtrIXzEr0/openrtx-releases): codeplug,
M17 reflectors and stations, device settings, backups and firmware updates. It is a fork of
[qdmr](https://github.com/hmatuschek/qdmr) (GPL-3.0); the source is this repository. It only
works with radios running OpenRTX, not with the vendor firmware.

<p align="center">
  <img src="../screenshots/channels.png" alt="qRTX main window with the channel list" width="720">
</p>

## Download

The qRTX packages are published together with the firmware in the shared releases repository
[UnImAtrIXzEr0/openrtx-releases](https://github.com/UnImAtrIXzEr0/openrtx-releases).
The current beta is
[1.0.0-beta.4](https://github.com/UnImAtrIXzEr0/openrtx-releases/releases/tag/v1.0.0-beta.4), with the
firmware and qRTX in one release. To update an existing installation, see
[Updating qRTX](../../README.md#updating-qrtx). The files for qRTX are:

| File | Use |
| --- | --- |
| `qRTX-x86_64.AppImage` | Linux (64-bit), one file, start directly. |
| `qRTX-linux-x86_64.tar.gz` | The same AppImage plus udev rules and install guide. |
| `qRTX-windows-x64.zip` | Windows 10/11 (64-bit). |
| `SHA256SUMS`, `qrtx-build-info.json` | Checksums and source commit. |

`qrtx-test-...` releases are built automatically from the qRTX integration branch and are not
tested on a radio. Only the newest 10 are kept.

## Linux

```
chmod +x qRTX-x86_64.AppImage
./qRTX-x86_64.AppImage
```

The AppImage brings everything it needs (Qt, libusb). On the first start qRTX offers to set up
USB access (udev rules, asks for your password); later use *Radio > Set Up USB Access...*.
Unplug and replug the radio afterwards. Without a password dialog (e.g. over SSH) use the rules
file from the tar.gz:

```
sudo cp 70-qrtx.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules && sudo udevadm trigger
```

## Windows

Unpack the whole zip into a folder and start `qrtx.exe`. Nothing else needs to be installed:
the radio running OpenRTX is a USB serial port with the Windows driver. For firmware updates
qRTX installs the WinUSB driver for the bootloader itself when needed (asks for administrator
rights). Keep `qrtx-usb-driver.exe` next to `qrtx.exe`.

Note: after the WinUSB installation the vendor update tool no longer finds the radio in
bootloader mode. To go back: Device Manager > the device > Update driver > choose its driver.

## Next steps

* Update the firmware: [Updating with qRTX](firmware-update.md)
* Backups: [Backup and restore](backup-and-restore.md)
