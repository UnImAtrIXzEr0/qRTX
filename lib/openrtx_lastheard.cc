#include "openrtx_lastheard.hh"
#include "openrtx_devmem.hh"
#include <QtEndian>
#include <QTimeZone>
#include <algorithm>

static const char Alphabet[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-/.";
static const uint64_t CallMax = 262144000000000ULL; // 40^9, larger values: broadcast

QString
OpenRTXLastHeard::decodeCallsign(const uint8_t *data) {
  uint64_t value = 0;
  for (int i=0; i<6; i++)
    value = (value << 8) | data[i];
  if (value >= CallMax)
    return "ALL";
  QString call;
  while (value && (call.size() < 9)) {
    call.append(QChar(Alphabet[value % 40]));
    value /= 40;
  }
  return call;
}

void
OpenRTXLastHeard::encodeCallsign(const QString &call, uint8_t *data) {
  uint64_t value = 0;
  QString c = call.left(9).toUpper();
  for (int i=c.size()-1; i>=0; i--) {
    const char *pos = strchr(Alphabet, c.at(i).toLatin1());
    uint64_t idx = ((nullptr != pos) && ('\0' != *pos)) ? (pos - Alphabet) : 0;
    value = value*40 + idx;
  }
  for (int i=5; i>=0; i--) {
    data[i] = value & 0xff;
    value >>= 8;
  }
}

QList<OpenRTXLastHeard::Entry>
OpenRTXLastHeard::decode(const QByteArray &area) {
  QList<Entry> entries;
  const QDateTime epoch(QDate(2000, 1, 1), QTime(0, 0), QTimeZone::utc());

  for (unsigned int s=0; s<Sectors; s++) {
    if (area.size() < int((s+1)*SectorSize))
      break;
    const uint8_t *sector = reinterpret_cast<const uint8_t *>(area.constData()) + s*SectorSize;
    if (Magic != qFromLittleEndian<quint32>(sector))
      continue;
    for (unsigned int r=0; r<PerSector; r++) {
      const uint8_t *rec = sector + (r+1)*RecordSize;
      uint32_t seq = qFromLittleEndian<quint32>(rec);
      if (0xffffffff == seq)
        continue;
      if (qFromLittleEndian<quint16>(rec+46) != OpenRTXDeviceMemory::crc(rec, RecordSize-2))
        continue;
      Entry e;
      e.sequence = seq;
      e.source = decodeCallsign(rec+4);
      e.destination = decodeCallsign(rec+10);
      e.reflector = decodeCallsign(rec+16);
      uint32_t time = qFromLittleEndian<quint32>(rec+22);
      e.powerCycle = qFromLittleEndian<quint16>(rec+26);
      e.duration = qFromLittleEndian<quint16>(rec+28)/10.0;
      e.rssi = int8_t(rec[30]);
      e.timeValid = rec[31] & 0x01;
      e.positionValid = rec[31] & 0x02;
      if (e.timeValid)
        e.time = epoch.addSecs(time);
      else
        e.uptime = time;
      if (e.positionValid) {
        e.latitude = qFromLittleEndian<qint32>(rec+32)/1e6;
        e.longitude = qFromLittleEndian<qint32>(rec+36)/1e6;
      }
      e.relay = decodeCallsign(rec+40);
      entries.append(e);
    }
  }

  std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
    return a.sequence < b.sequence;
  });
  return entries;
}

static QString
csvField(const QString &text) {
  if (text.contains(',') || text.contains('"'))
    return "\"" + QString(text).replace("\"", "\"\"") + "\"";
  return text;
}

QString
OpenRTXLastHeard::toCsv(const QList<Entry> &entries) {
  QStringList lines;
  lines.append("number,time_utc,time_local,power_cycle,uptime_s,duration_s,source,destination,"
               "reflector,relay,rssi_dbm,latitude,longitude");
  foreach (const Entry &e, entries) {
    QStringList f;
    f << QString::number(e.sequence);
    f << (e.timeValid ? e.time.toUTC().toString("yyyy-MM-dd'T'HH:mm:ss'Z'") : QString());
    f << (e.timeValid ? e.time.toLocalTime().toString("yyyy-MM-dd HH:mm:ss") : QString());
    f << QString::number(e.powerCycle);
    f << (e.timeValid ? QString() : QString::number(e.uptime));
    f << QString::number(e.duration, 'f', 1);
    f << csvField(e.source) << csvField(e.destination) << csvField(e.reflector)
      << csvField(e.relay);
    f << QString::number(e.rssi);
    f << (e.positionValid ? QString::number(e.latitude, 'f', 6) : QString());
    f << (e.positionValid ? QString::number(e.longitude, 'f', 6) : QString());
    lines.append(f.join(','));
  }
  return lines.join("\r\n") + "\r\n";
}

QByteArray
OpenRTXLastHeard::erased() {
  return QByteArray(AreaSize, char(0xff));
}
