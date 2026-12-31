#ifndef SETTINGSPROFILE_HH
#define SETTINGSPROFILE_HH

#include <QMap>
#include <QString>
#include <QStringList>
#include <QByteArray>

/** A file with the settings of a radio running OpenRTX ("Device Settings" page), to keep them or
 * to take them to another radio. Plain text, one "key=value" per line as the radio sends them for
 * "ORTX-GET", lines starting with '#' are comments. Kept free of GUI so it can be tested.
 *
 * Callsign, locator and M17 text identify the owner. They are only saved if asked for, so a
 * profile can be shared; a profile without them leaves them as they are when it is loaded. */
class SettingsProfile
{
public:
  /** First line of every profile. */
  static const char *Magic;

  /** True for callsign, locator and M17 text. The DTMF memories are always saved. */
  static bool isPersonal(const QString &key);

  /** The file content for @c values. Personal keys only with @c personal. Keys are written in
   * alphabetical order. */
  static QByteArray serialize(const QMap<QString, QString> &values, bool personal);

  /** Reads a profile. Only keys in @c allowed are taken; @c ignored receives the others. Returns
   * false (and an error text) if the data is not a profile. */
  static bool parse(const QByteArray &data, const QStringList &allowed,
                    QMap<QString, QString> &values, QStringList &ignored, QString &error);
};

#endif // SETTINGSPROFILE_HH
