#ifndef FIRMWAREPLAN_HH
#define FIRMWAREPLAN_HH

#include <QString>
#include <QStringList>

class TyTFirmware;

/** Decisions of the firmware update assistant, kept free of GUI and USB so they can be tested:
 * which firmware runs on the radio, and what writing a new OpenRTX firmware means for the data
 * on the radio. */
class FirmwarePlan
{
public:
  /** What runs on the radio, as far as it can be told from USB. */
  enum class Running {
    Nothing,            ///< No radio found.
    OpenRTX,            ///< OpenRTX on the MD-UV3x0 family or DM-1701 (identified, "ORTX?").
    OpenRTXOtherRadio,  ///< OpenRTX for another radio, or one that qRTX cannot use.
    OpenGD77,           ///< OpenGD77 (own USB IDs).
    VendorOrBootloader, ///< STM32 DFU 0483:df11: TYT/Retevis firmware, md380tools or the bootloader.
    UnknownSerial       ///< Serial port 0483:5740 that does not answer "ORTX?" (old OpenRTX, other).
  };

  /** Classifies the radio from what was found on USB.
   * @param ortxIdent reply to "ORTX?" on the OpenRTX serial port, empty if none or no answer.
   * @param ortxPort a serial port 0483:5740 was found.
   * @param openGD77 an OpenGD77 radio was found.
   * @param dfu a DFU device 0483:df11 was found. */
  static Running classify(const QString &ortxIdent, bool ortxPort, bool openGD77, bool dfu);
  /** Short name for @c r, for dialogs. */
  static QString runningName(Running r);
  /** @c true if the firmware on the radio cannot be read and saved by qRTX. */
  static bool cannotBackUp(Running r);

  /** The identification string built into an OpenRTX firmware ("OpenRTX MD-UV3x0 <version>
   * ORTXSEG1 <capabilities>"), as the radio would answer "ORTX?". Empty if there is none (older
   * OpenRTX or other firmware). */
  static QString firmwareIdent(const TyTFirmware &fw);
  /** Same, from raw (decrypted) firmware bytes. */
  static QString firmwareIdent(const QByteArray &data);
  /** Version (git revision) in an identification string. */
  static QString version(const QString &ident);
  /** Platform name ("MD-UV3x0") in an identification string. */
  static QString platform(const QString &ident);
  /** Capabilities after "ORTXSEG1". */
  static QStringList capabilities(const QString &ident);

  /** What writing an OpenRTX firmware over OpenRTX means. */
  enum class Update {
    Reinstall,       ///< Same version.
    Update,          ///< Keeps every data format and function the radio has.
    LosesFunctions,  ///< Lacks functions qRTX uses (e.g. settings, firmware backup), data stays.
    LosesData,       ///< Cannot read data the radio holds (e.g. the OpenRTX codeplug): set up again.
    OtherRadio,      ///< Made for another radio.
    Unknown          ///< The new firmware has no identification (older OpenRTX).
  };
  /** Result of compare(). */
  struct Check {
    Update kind;
    QStringList missing;   ///< Capabilities of the radio the new firmware lacks.
  };
  /** Compares the identification of the radio with the one of the new firmware. */
  static Check compare(const QString &radioIdent, const QString &firmwareIdent);
  /** A text for the user about @c check. */
  static QString describe(const Check &check, const QString &radioIdent, const QString &firmwareIdent);

  /** Capabilities that stand for data on the radio, not only for a function. */
  static QStringList dataCapabilities();
};

#endif // FIRMWAREPLAN_HH
