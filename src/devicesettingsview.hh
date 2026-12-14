#ifndef DEVICESETTINGSVIEW_HH
#define DEVICESETTINGSVIEW_HH

#include <QWidget>
#include <QMap>
#include <QHash>

class QLineEdit;
class QComboBox;
class QSlider;
class QCheckBox;
class QLabel;

/** Settings of the radio itself (callsign, display, radio, M17, voice, GPS). They are not part
 * of the codeplug: the radio reads and changes them over USB ("ORTX-GET", "ORTX-SET", firmware
 * capability "SET"), the values take effect immediately. The last values are kept between
 * sessions, so the page can be prepared without a radio. */
class DeviceSettingsView: public QWidget
{
  Q_OBJECT

public:
  explicit DeviceSettingsView(QWidget *parent=nullptr);

  /** Current values of the page, keyed as the firmware names them. */
  QMap<QString, QString> values() const;
  void setValues(const QMap<QString, QString> &values);

public slots:
  void readFromRadio();
  void writeToRadio();

signals:
  /** A status message for the status bar. */
  void message(const QString &msg);

protected:
  void store() const;
  /** Finds the radio, checks for the SET capability. Returns false with a message box if not. */
  bool findRadio(class USBDeviceDescriptor &port);

protected:
  QLineEdit *_callsign, *_locator;
  QComboBox *_timeZoneBox, *_timer, *_battery, *_step, *_autoShift, *_txTimeout, *_micGain, *_voice;
  QSlider *_brightness, *_standby;
  QLabel *_brightnessValue, *_standbyValue;
  QCheckBox *_micFilter, *_sendLocator, *_canRx, *_phonetic, *_macroLatch, *_gps, *_gpsTime;
  /** Settings the page does not show (e.g. contrast), kept as read. */
  QMap<QString, QString> _other;
};

#endif // DEVICESETTINGSVIEW_HH
