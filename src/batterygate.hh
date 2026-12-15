#ifndef BATTERYGATE_HH
#define BATTERYGATE_HH

#include "batterycheck.hh"
#include "usbdevice.hh"

class QWidget;

/** Asks the radio for its battery before a long operation and stops it when the battery is too
 * low (see BatteryCheck). */
namespace BatteryGate
{
  /** Reads the battery of the OpenRTX radio on @c port. Unknown if it cannot report. */
  BatteryCheck::Reading read(const USBDeviceDescriptor &port);

  /** Decides with the user whether @c operation (e.g. "Writing the firmware") may start.
   * At least BatteryCheck::MinPercent: returns @c true without asking. Below: explains it and
   * returns @c true only if the user confirms that the radio is on external power. Unknown:
   * asks the user to make sure the battery is charged and to confirm it, never blocks. */
  bool confirm(QWidget *parent, const BatteryCheck::Reading &reading, const QString &operation);

  /** read() and confirm() for the first OpenRTX radio found. Returns @c true if none is found:
   * the caller reports a missing radio itself. */
  bool check(QWidget *parent, const QString &operation, BatteryCheck::Reading *reading=nullptr);

  /** Line for confirmation dialogs, e.g. "Battery: 78 % (7.82 V)". */
  QString confirmLine(const BatteryCheck::Reading &reading);
}

#endif // BATTERYGATE_HH
