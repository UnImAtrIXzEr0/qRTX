#include "radiostatus.hh"
#include <QCoreApplication>

/** Set while a text is made in English, whatever the language of the program is. */
static thread_local bool useEnglish = false;

static QString tr(const char *text) {
  if (useEnglish)
    return QString::fromUtf8(text);
  return QCoreApplication::translate("RadioStatus", text);
}

bool
RadioStatus::parse(const QByteArray &line, Values &values) {
  values.clear();
  QList<QByteArray> t = line.trimmed().split(' ');
  if (t.isEmpty() || ("STAT" != t.first()))
    return false;
  for (int i=1; i<t.size(); i++) {
    int eq = t.at(i).indexOf('=');
    if (eq <= 0)
      continue;
    values.append({QString::fromLatin1(t.at(i).left(eq)),
                   QString::fromLatin1(t.at(i).mid(eq+1))});
  }
  return true;
}

QString
RadioStatus::value(const Values &values, const QString &key) {
  for (const auto &kv: values)
    if (kv.first == key)
      return kv.second;
  return QString();
}

QString
RadioStatus::label(const QString &key) {
  if ("up" == key) return tr("Uptime");
  if ("mode" == key) return tr("Mode");
  if ("tx" == key) return tr("Transmitting");
  if ("ptt" == key) return tr("PTT pressed");
  if ("rx" == key) return tr("RX frequency");
  if ("txf" == key) return tr("TX frequency");
  if ("rssi" == key) return tr("RSSI");
  if ("sql" == key) return tr("Squelch");
  if ("ctcss" == key) return tr("CTCSS received");
  if ("mic" == key) return tr("Mic level");
  if ("m17sync" == key) return tr("M17 sync");
  if ("ber" == key) return tr("M17 BER");
  if ("frames" == key) return tr("M17 frames");
  if ("bad" == key) return tr("M17 bad frames");
  if ("bert_bits" == key) return tr("BERT bits");
  if ("bert_err" == key) return tr("BERT errors");
  if ("clip" == key) return tr("M17 mic clipped frames");
  if ("rssi_raw" == key) return tr("RSSI raw");
  if ("noise_raw" == key) return tr("Noise raw");
  if ("pll" == key) return tr("PLL");
  if ("mv" == key) return tr("Battery voltage");
  if ("pct" == key) return tr("Battery charge");
  if ("mv_raw" == key) return tr("Battery voltage (unfiltered)");
  if ("temp" == key) return tr("MCU temperature");
  if ("vol" == key) return tr("Volume knob");
  if ("at1c" == key) return tr("CTCSS tail flags (AT1846S 0x1C)");
  if ("sms" == key) return tr("Messages on the radio");
  if ("sms_new" == key) return tr("Unread messages");
  if ("sms_last" == key) return tr("Newest message (sequence)");
  if ("last_mic_pk" == key) return tr("Last TX: mic peak");
  if ("last_ms" == key) return tr("Last TX: duration");
  if ("last_frames" == key) return tr("Last TX: M17 frames");
  if ("last_clip" == key) return tr("Last TX: M17 mic clipped frames");
  if ("bert_bits_sum" == key) return tr("BERT bits (total)");
  if ("bert_err_sum" == key) return tr("BERT errors (total)");
  if ("bert_locks" == key) return tr("BERT pattern locks");
  if ("stop" == key) return tr("Test mode last stopped by");
  return key;
}

static QString yesNo(const QString &v, const QString &yes, const QString &no) {
  if ("1" == v) return yes;
  if ("0" == v) return no;
  return v;
}

QString
RadioStatus::format(const QString &key, const QString &value) {
  bool ok = false;
  if ("up" == key) {
    qlonglong s = value.toLongLong(&ok);
    if (! ok) return value;
    return QString("%1:%2:%3").arg(s/3600).arg((s/60)%60, 2, 10, QChar('0'))
        .arg(s%60, 2, 10, QChar('0'));
  }
  if ("mode" == key) {
    if ("fm" == value) return "FM";
    if ("nfm" == value) return "NFM";
    if ("m17" == value) return "M17";
    if ("dmr" == value) return "DMR";
    if ("none" == value) return tr("None");
    return value;
  }
  if (("tx" == key) || ("ptt" == key) || ("m17sync" == key))
    return yesNo(value, tr("Yes"), tr("No"));
  if ("sql" == key)
    return yesNo(value, tr("Open"), tr("Closed"));
  if ("pll" == key)
    return yesNo(value, tr("Locked"), tr("Unlocked"));
  if ("ctcss" == key) {
    if ("-1" == value) return "-";
    return yesNo(value, tr("Yes"), tr("No"));
  }
  if (("rx" == key) || ("txf" == key)) {
    qulonglong hz = value.toULongLong(&ok);
    if (! ok) return value;
    return QString("%1 MHz").arg(double(hz)/1e6, 0, 'f', 6);
  }
  if ("rssi" == key) return value + " dBm";
  if ("mic" == key) return value + " dBFS";
  if ("ber" == key) {
    int pm = value.toInt(&ok);
    if (! ok) return value;
    if (pm < 0) return "-";
    return QString("%1.%2 %").arg(pm/10).arg(pm%10);
  }
  if (("mv" == key) || ("mv_raw" == key)) {
    int mv = value.toInt(&ok);
    if (! ok) return value;
    return QString("%1 V").arg(double(mv)/1000.0, 0, 'f', 2);
  }
  if ("pct" == key) return value + " %";
  if ("temp" == key) return value + QString::fromUtf8(" °C");
  if ("last_mic_pk" == key) return value + " dBFS";
  if ("last_ms" == key) {
    qlonglong ms = value.toLongLong(&ok);
    if (! ok) return value;
    return QString("%1 s").arg(double(ms)/1000.0, 0, 'f', 1);
  }
  return value;
}

QString
RadioStatus::englishLabel(const QString &key) {
  useEnglish = true;
  QString text = label(key);
  useEnglish = false;
  return text;
}

QString
RadioStatus::englishFormat(const QString &key, const QString &value) {
  useEnglish = true;
  QString text = format(key, value);
  useEnglish = false;
  return text;
}

QStringList
RadioStatus::logKeys() {
  return {"up", "mode", "tx", "ptt", "rx", "txf", "rssi", "sql", "ctcss", "mic", "m17sync", "ber",
          "frames", "bad", "bert_bits", "bert_err", "clip", "rssi_raw", "noise_raw", "pll", "mv",
          "pct", "mv_raw", "temp", "vol",
          // Added later: new keys go at the end so the columns of older logs stay in place.
          "at1c", "sms", "sms_new", "sms_last", "last_mic_pk", "last_ms", "last_frames",
          "last_clip", "bert_bits_sum", "bert_err_sum", "bert_locks", "stop"};
}

QString
RadioStatus::csvHeader() {
  return "time," + logKeys().join(",");
}

QString
RadioStatus::csvLine(const QString &time, const Values &values) {
  QStringList cols = {time};
  for (const QString &key: logKeys()) {
    QString v = value(values, key);
    // Values are numbers or plain words from the radio; drop anything that could break the CSV.
    v.remove(',').remove('"').remove('\n').remove('\r');
    cols.append(v);
  }
  return cols.join(",");
}
