#include "batterycheck.hh"
#include <QCoreApplication>
#include <QList>

static QString tr(const char *text) {
  return QCoreApplication::translate("BatteryCheck", text);
}

bool
BatteryCheck::parse(const QByteArray &line, Reading &reading) {
  reading = Reading();
  QList<QByteArray> t = line.trimmed().split(' ');
  if (t.isEmpty() || ("BATT" != t.first()))
    return false;
  bool haveMv = false, havePct = false;
  int mv = 0, pct = 0;
  for (int i=1; i<t.size(); i++) {
    int eq = t.at(i).indexOf('=');
    if (eq <= 0)
      continue;
    QByteArray key = t.at(i).left(eq);
    bool ok = false;
    int value = t.at(i).mid(eq+1).toInt(&ok);
    if (! ok)
      return false;
    if ("mv" == key) {
      mv = value; haveMv = true;
    } else if ("pct" == key) {
      pct = value; havePct = true;
    }
  }
  if ((! haveMv) || (! havePct) || (mv < 0) || (pct < 0) || (pct > 100))
    return false;
  reading.known = true;
  reading.millivolt = mv;
  reading.percent = pct;
  return true;
}

BatteryCheck::Verdict
BatteryCheck::judge(const Reading &reading) {
  if (! reading.known)
    return Verdict::Unknown;
  return (reading.percent >= MinPercent) ? Verdict::Ok : Verdict::Low;
}

QString
BatteryCheck::describe(const Reading &reading) {
  if (! reading.known)
    return tr("unknown");
  return tr("%1 % (%2 V)").arg(reading.percent)
      .arg(QString::number(reading.millivolt/1000.0, 'f', 2));
}
