# Updating with qRTX

qRTX keeps a firmware library: downloaded releases, imported files and firmware read from the
radio. It is under *Radio > Firmware Library...* (or *Radio > Update Firmware...*).

<p align="center">
  <img src="../screenshots/maintenance.png" alt="qRTX maintenance page" width="720"><br>
  <sub>The same functions are on the <i>Maintenance</i> page of the sidebar.</sub>
</p>

## Download

1. *Radio > Firmware Library... > Download...*
2. qRTX lists the releases of the releases repository (`UnImAtrIXzEr0/openrtx-releases`), newest first.
   No GitHub account is needed. Untick *Show test builds* to see only tested releases.
3. Choose a release and click *Download*. qRTX downloads `openrtx_mduv3x0.bin`, checks it
   against `SHA256SUMS` and adds it to the library. A file with a wrong checksum is not stored.
   Nothing is written to the radio yet.

<p align="center">
  <img src="../screenshots/firmware-download.png" alt="qRTX: download firmware from the releases repository" width="560">
</p>

## Write

1. Leave the radio switched on normally and connected over USB.
2. Select the firmware in the library and click *Write to Radio...*.
3. qRTX first saves the firmware that is on the radio into the library
   ("OpenRTX ... (saved before update)").
4. qRTX offers to start bootloader mode: click *Switch Automatically*. The radio shows
   *Start update mode?*; press **ENT** on the radio (ESC cancels). If you prefer, click
   *Use the Buttons* and start [bootloader mode](https://github.com/UnImAtrIXzEr0/openrtx-releases/blob/main/docs/bootloader-mode.md) by hand.
5. qRTX reads the bootloader identification, checks that the radio is an MD-UV380/390 or RT3S,
   shows what will be written and asks once more.
6. Writing takes about a minute. Do not disconnect or switch off the radio meanwhile.
7. When qRTX reports *Firmware Written*, switch the radio off and on again.

Codeplug, settings, saved channels (Device Memory) and calibration are not touched. The
bootloader is never written.

If qRTX cannot open the radio in bootloader mode, it offers to set up USB access (udev rules on
Linux, WinUSB driver on Windows) and tries again.

## Going back

Every firmware in the library can be written again. Use *Mark as Working* on a firmware that
runs well, so you find it quickly later ("Known good"). *Back Up from Radio* saves the firmware
of a radio running OpenRTX at any time.

<p align="center">
  <img src="../screenshots/firmware-library.png" alt="qRTX firmware library with a firmware marked as known good" width="720">
</p>
