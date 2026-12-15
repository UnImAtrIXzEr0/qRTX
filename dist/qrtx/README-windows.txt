qRTX for Windows
================

1. Unpack the whole zip file into a folder and start qrtx.exe. All libraries
   come with it; nothing else needs to be installed.

2. Radio running OpenRTX (read, write, settings, backups): it is a USB serial
   port. Windows 10 and 11 bring the driver, no installation needed.

3. Firmware update (radio in bootloader mode, USB 0483:df11): qRTX needs the
   WinUSB driver of Windows for it. qRTX offers to install it when the radio
   in bootloader mode cannot be opened, or use Radio > Set Up USB Access.
   Windows asks for administrator rights; the installation runs
   qrtx-usb-driver.exe (wdi-simple from libwdi, the library behind Zadig).
   No Zadig needed.

   Note: the TyT firmware updater uses another driver. After the WinUSB
   installation it no longer finds the radio in bootloader mode. To go back:
   Device Manager > the device > Update driver > choose its driver.

Keep qrtx-usb-driver.exe next to qrtx.exe.
