#ifndef RADIOSTATUS_HH
#define RADIOSTATUS_HH

#include <QString>
#include <QStringList>
#include <QByteArray>
#include <QList>
#include <QPair>

/** Live values of a radio running OpenRTX, as reported by "ORTX-STAT" (capability "STAT"): one
 * line "STAT key=value ...", the values of the test page of the radio. Kept free of GUI and USB so
 * it can be tested.
 *
 * Keys a radio cannot measure are left out and newer firmware may add keys: unknown keys are kept
 * (shown raw), missing keys are simply not shown. */
class RadioStatus
{
public:
  /** Key/value pairs in the order the radio sent them. */
  typedef QList<QPair<QString, QString>> Values;

  /** Parses a reply line "STAT up=12 mode=fm ...". Returns @c false for anything else. Tokens
   * without '=' are ignored. */
  static bool parse(const QByteArray &line, Values &values);
  /** The value of @c key, or an empty string. */
  static QString value(const Values &values, const QString &key);

  /** Name of a key for the user, e.g. "RSSI" for "rssi". Unknown keys are returned as they are. */
  static QString label(const QString &key);
  /** A value with its unit for the user, e.g. "-87 dBm", "435.194947 MHz", "1.2 %". */
  static QString format(const QString &key, const QString &value);
  /** label() and format() in English in every language of the program, for reports. */
  static QString englishLabel(const QString &key);
  static QString englishFormat(const QString &key, const QString &value);

  /** Fixed column order of the CSV log: a timestamp column and these keys. Keys the radio sends
   * that are not listed are not logged. */
  static QStringList logKeys();
  /** CSV header line (without line end): "time,up,mode,...". */
  static QString csvHeader();
  /** CSV line (without line end) of one reading, @c time as ISO 8601. Missing keys stay empty. */
  static QString csvLine(const QString &time, const Values &values);
};

#endif // RADIOSTATUS_HH
