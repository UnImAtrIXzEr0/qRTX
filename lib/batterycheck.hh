#ifndef BATTERYCHECK_HH
#define BATTERYCHECK_HH

#include <QString>
#include <QByteArray>

/** Battery check before long operations that must not be cut off by an empty battery (writing
 * firmware, full device backup, clean-up). Kept free of GUI and USB so it can be tested.
 *
 * OpenRTX with the capability "BATT" answers "ORTX-BATT" with "BATT mv=<millivolt> pct=<percent>",
 * the filtered battery voltage and the charge the radio shows in its battery icon. Older firmware,
 * the vendor firmware and the bootloader cannot report it: the reading is then unknown. */
class BatteryCheck
{
public:
  /** Charge needed to start, in percent. */
  static constexpr int MinPercent = 60;

  /** What the radio reported. */
  struct Reading {
    bool known = false;  ///< The radio reported its battery.
    int millivolt = 0;   ///< Battery voltage in mV.
    int percent = 0;     ///< Charge in percent, as shown on the radio.
  };

  /** Result of the check. */
  enum class Verdict {
    Ok,      ///< At least MinPercent.
    Low,     ///< Below MinPercent: do not start unless the user overrides it.
    Unknown  ///< The radio cannot report: ask the user to make sure the battery is charged.
  };

  /** Parses a reply line "BATT mv=7820 pct=78". Unknown keys are ignored, both mv and pct must be
   * there. Returns @c false (and an unknown reading) for anything else. */
  static bool parse(const QByteArray &line, Reading &reading);
  /** Judges a reading. */
  static Verdict judge(const Reading &reading);
  /** Short text for dialogs, e.g. "78 % (7.82 V)" or "unknown". */
  static QString describe(const Reading &reading);
};

#endif // BATTERYCHECK_HH
