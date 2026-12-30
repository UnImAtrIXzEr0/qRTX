#include "settingsprofile.hh"
#include <QCoreApplication>
#include <QDateTime>
#include <QList>

static QString tr(const char *text) {
  return QCoreApplication::translate("SettingsProfile", text);
}

const char *SettingsProfile::Magic = "# qRTX device settings profile";

bool
SettingsProfile::isPersonal(const QString &key) {
  return ("callsign" == key) || ("locator" == key) || ("meta_text" == key)
      || key.startsWith("dtmf");   // may hold access codes
}

QByteArray
SettingsProfile::serialize(const QMap<QString, QString> &values, bool personal) {
  QByteArray out;
  out += QByteArray(Magic) + "\n";
  out += "# Saved " + QDateTime::currentDateTime().toString(Qt::ISODate).toUtf8() + "\n";
  if (! personal)
    out += "# Without callsign, locator, M17 text and DTMF memories.\n";
  for (auto it=values.begin(); it!=values.end(); it++) {
    if (isPersonal(it.key()) && (! personal))
      continue;
    QString v = it.value();
    v.remove('\n').remove('\r');
    out += (it.key() + "=" + v).toUtf8() + "\n";
  }
  return out;
}

bool
SettingsProfile::parse(const QByteArray &data, const QStringList &allowed,
                       QMap<QString, QString> &values, QStringList &ignored, QString &error) {
  values.clear(); ignored.clear(); error.clear();
  QList<QByteArray> lines = data.split('\n');
  if (lines.isEmpty() || (! lines.first().trimmed().startsWith(Magic))) {
    error = tr("This is not a qRTX device settings profile.");
    return false;
  }
  for (int i=1; i<lines.size(); i++) {
    QByteArray line = lines.at(i);
    if (line.endsWith('\r'))
      line.chop(1);
    if (line.trimmed().isEmpty() || line.trimmed().startsWith('#'))
      continue;
    int eq = line.indexOf('=');
    if (eq <= 0) {
      error = tr("Line %1 is not a setting.").arg(i+1);
      return false;
    }
    QString key = QString::fromUtf8(line.left(eq)).trimmed();
    QString value = QString::fromUtf8(line.mid(eq+1));
    if (allowed.contains(key))
      values[key] = value;
    else
      ignored.append(key);
  }
  return true;
}
