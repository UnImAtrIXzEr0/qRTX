#ifndef USBACCESS_HH
#define USBACCESS_HH

#include <QString>
#include <QStringList>

class QWidget;

/** Sets up the computer so that qRTX can access the radio over USB, without extra tools.
 *
 * Linux: installs the udev rules (70-qrtx.rules, built into qRTX) to /etc/udev/rules.d with
 * pkexec (the system asks for the password) and reloads udev.
 *
 * Windows: the radio running OpenRTX is a USB serial port and uses the driver that comes with
 * Windows. The bootloader (firmware update, STM32 DFU 0483:df11) needs the WinUSB driver: it is
 * installed with qrtx-usb-driver.exe (libwdi's wdi-simple, shipped next to qrtx.exe), started
 * with administrator rights (Windows asks).
 *
 * macOS needs nothing. */
class UsbAccess
{
public:
  /** State of the access set-up. */
  enum class State {
    Ready,          ///< Nothing to do.
    Missing,        ///< Not set up (Linux: no rules; Windows: other or no driver for the bootloader).
    Outdated,       ///< Linux: rules installed, but older than the ones built into qRTX.
    Unknown,        ///< Windows: the bootloader was never connected, the driver cannot be checked.
    NotNeeded       ///< macOS and other systems.
  };

  /** Returns the current state. */
  static State state();
  /** One line per device or file, for the dialog. */
  static QStringList details();

  /** Shows what is set up and offers to install (menu Radio > Set Up USB Access). */
  static void showDialog(QWidget *parent);
  /** Linux: asks once after the start if the rules are missing or outdated. */
  static void checkAtStart(QWidget *parent);
  /** Called when the radio in bootloader mode cannot be opened. Offers the set-up if it is
   * missing. Returns @c true if it was installed (open the radio again). */
  static bool offerAfterBootloaderOpenFailure(QWidget *parent);

  /** Installs the rules (Linux) or the driver (Windows). The system asks for the password or
   * for administrator rights. */
  static bool install(QWidget *parent, QString &error);

  /** The udev rules built into qRTX. */
  static QByteArray udevRules();
  /** Where the rules are installed. */
  static QString udevRulesPath();

protected:
  static bool installLinux(QWidget *parent, QString &error);
  static bool installWindows(QWidget *parent, QString &error);
};

#endif // USBACCESS_HH
