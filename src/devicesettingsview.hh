#ifndef DEVICESETTINGSVIEW_HH
#define DEVICESETTINGSVIEW_HH

#include <QWidget>
#include <QMap>
#include <QHash>
#include <QStringList>

class QLineEdit;
class QComboBox;
class QSlider;
class QCheckBox;
class QFormLayout;
class QLabel;

/** Settings of the radio itself (callsign, display, radio, M17, voice, GPS). They are not part
 * of the codeplug: the radio reads and changes them over USB ("ORTX-GET", "ORTX-SET", firmware
 * capability "SET"), the values take effect immediately. The last values are kept between
 * sessions, so the page can be prepared without a radio. Writing reads the radio first and
 * changes only the settings that differ, after the user confirmed the list. */
class DeviceSettingsView: public QWidget
{
  Q_OBJECT

public:
  explicit DeviceSettingsView(QWidget *parent=nullptr);

  /** Current values of the page, keyed as the firmware names them. */
  QMap<QString, QString> values() const;
  void setValues(const QMap<QString, QString> &values);
  /** Defaults of the settings in the firmware of the radio, see
   * OpenRTXXModemInterface::readDefaults(). Marks them in the Microphone card. Empty if the
   * firmware does not report them. "fm_mic_att_nfm_min" and "fm_mic_att_fm_min" are the lowest
   * attenuations the radio can use, if not 0. Negative for a gain above 0 dB. */
  void setDefaults(const QMap<QString, QString> &defaults);

  /** What the firmware says about its settings, see OpenRTXXModemInterface::readDescriptions(). Those
   * without a row on this page get one in the More Settings card. Call setValues() afterwards. */
  void setDescriptions(const QMap<QString, QString> &descriptions);

  /** The settings to send: those the page shows whose value differs from what the radio holds
   * now. Settings the page does not show, settings this firmware does not know and an empty
   * callsign are never sent. @c moreKeys are the keys of the More Settings card. */
  static QMap<QString, QString> changedValues(const QMap<QString, QString> &page,
                                              const QMap<QString, QString> &onRadio,
                                              const QStringList &moreKeys=QStringList());
  /** One line for a change, with the name and the values as the page shows them. */
  QString changeText(const QString &key, const QString &from, const QString &to) const;
  /** Keys of the settings the page shows. */
  static const QStringList &shownKeys();
  /** Keys of Settings > Audio (and Settings > FM), shown only if the firmware reports them. */
  static const QStringList &audioKeys();
  /** Keys of the expert rows (M17 Modem, M17 TX Equalizer, RX Trim): they appear only after
   * Ctrl+Shift+M on this page (again to hide them) and only if the firmware reports them.
   * While hidden they are neither shown nor written; settings profiles never contain them. */
  static const QStringList &hiddenKeys();

  /** The values as the radio uses them: an M17 gain equal to the default is the default, however it
   * was stored, and an FM attenuation below the lowest of the radio is the lowest. */
  QMap<QString, QString> normalized(const QMap<QString, QString> &values) const;

  /** Shows what was read from a radio and keeps it for the next start. */
  void showRadioSettings(const QMap<QString, QString> &values,
                         const QMap<QString, QString> &defaults,
                         const QMap<QString, QString> &descriptions);
  /** The page was changed since it was last read from or written to a radio (or since the start). */
  bool isEdited() const;

public slots:
  void readFromRadio();
  void writeToRadio();
  /** Saves the page to a profile file, callsign/locator/M17 text only if the user wants. */
  void exportProfile();
  /** Loads a profile file into the page. Nothing is written to the radio: the user checks the
   * page and writes it with "Write to Radio" (which shows every change first). */
  void importProfile();
  /** Sets the rows of the Microphone card to the defaults of the firmware, on the page only. */
  void resetMicrophone();
  /** Service: corrects the reference oscillator of the connected radio, see
   * @c FrequencyTrimDialog. */
  void correctFrequency();

signals:
  /** A status message for the status bar. */
  void message(const QString &msg);

protected:
  /** @c shownKeys and the keys of the More Settings card. */
  QStringList pageKeys() const;
  void store() const;
  /** Shows or hides the rows of @c hiddenKeys, kept between sessions. */
  void toggleHiddenRows();
  /** Finds the radio, checks for the SET capability. Returns false with a message box if not.
   * @c platform receives the platform name of the firmware. */
  bool findRadio(class USBDeviceDescriptor &port, QString *platform=nullptr);

protected:
  QLineEdit *_callsign, *_locator, *_metaText;
  QComboBox *_timeZoneBox, *_timer, *_battery, *_step, *_autoShift, *_txTimeout, *_micGain, *_voice;
  QSlider *_brightness, *_standby;
  QLabel *_brightnessValue, *_standbyValue;
  QCheckBox *_micFilter, *_sendLocator, *_canRx, *_phonetic, *_macroLatch, *_gps, *_gpsTime;
  /** Green LED flash while idle ("standby_led"), only shown if the firmware has the setting. */
  QCheckBox *_standbyLed;
  QFormLayout *_displayForm;
  bool _hasStandbyLed = false;
  /** The firmware can show the percentage inside the battery icon ("battery_num"). */
  bool _hasBatteryNum = false;
  /** The radio reported the GPS settings: firmware without a GPS receiver leaves them out. */
  bool _hasGps = false;
  /** Settings > Audio of newer firmware (Microphone, Speaker). Each row is shown only once the
   * radio reported its key, keyed as the firmware names them. */
  QMap<QString, QWidget *> _audio;
  QMap<QString, QFormLayout *> _audioForm;
  /** Keys of _audio the radio (or the last session) reported. */
  QStringList _audioPresent;
  /** Rows of the More Settings card, keyed as the firmware names them. */
  QMap<QString, QWidget *> _more;
  class Card *_micCard, *_spkCard, *_gpsCard, *_fmCard, *_moreCard;
  QFormLayout *_m17Form, *_radioForm;
  /** Filter M17 in the Microphone card; mirrors _micFilter, which newer firmware moved there. */
  QCheckBox *_micFilterAudio;
  /** The rows of @c hiddenKeys may be shown. */
  bool _showHidden = false;
  /** Defaults the radio (or the last session) reported, empty if unknown. */
  QMap<QString, QString> _defaults;
  /** Sets the Microphone card to the defaults, only shown if they are known. */
  class QPushButton *_micReset;
  /** The page as last read or written, see @c isEdited(). */
  QMap<QString, QString> _unedited;
  /** Settings the page does not show (e.g. contrast), kept as read. */
  QMap<QString, QString> _other;
};

#endif // DEVICESETTINGSVIEW_HH
