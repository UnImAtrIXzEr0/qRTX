#include "openrtx_restore.hh"
#include <QFile>
#include <QtEndian>
#include <cstring>

static const int HeaderSize = 64;

bool
OpenRTXRestore::readBackup(const QString &filename, QByteArray &secRegs, QByteArray &flash,
                           const ErrorStack &err) {
  QFile file(filename);
  if (! file.open(QIODevice::ReadOnly)) {
    errMsg(err) << "Cannot open '" << filename << "': " << file.errorString() << ".";
    return false;
  }
  const QByteArray header = file.read(HeaderSize);
  if ((HeaderSize != header.size()) || (! header.startsWith("ORTXDEV1"))
      || (1 != qFromLittleEndian<quint32>(header.constData()+8))) {
    errMsg(err) << "'" << filename << "' is not a full device backup of qRTX.";
    return false;
  }
  const quint32 regs = qFromLittleEndian<quint32>(header.constData()+12);
  const quint32 size = qFromLittleEndian<quint32>(header.constData()+16);
  if ((FlashSize != size) || (file.size() != qint64(HeaderSize) + regs + size)) {
    errMsg(err) << "The backup '" << filename << "' is incomplete.";
    return false;
  }
  secRegs = file.read(regs);
  flash = file.read(size);
  if ((regs != quint32(secRegs.size())) || (size != quint32(flash.size()))) {
    errMsg(err) << "Cannot read '" << filename << "': " << file.errorString() << ".";
    return false;
  }
  return true;
}

bool
OpenRTXRestore::plan(const QByteArray &backupRegs, const QByteArray &backup,
                     const QByteArray &radioRegs, const QByteArray &radio, const ErrorStack &err) {
  _areas.clear();
  if ((FlashSize != uint32_t(backup.size())) || (FlashSize != uint32_t(radio.size()))) {
    errMsg(err) << "Expected complete flash images of 16 MB.";
    return false;
  }
  if (backupRegs.isEmpty() || radioRegs.isEmpty()) {
    errMsg(err) << "The backup or the radio has no calibration data, so it is not known whether "
                   "the backup belongs to this radio.";
    return false;
  }
  if (backupRegs != radioRegs) {
    errMsg(err) << "The backup belongs to another radio: its calibration is not the one of the "
                   "connected radio.";
    return false;
  }
  _backup = backup;
  _radio = radio;

  // The areas of the firmware's whitelist, see OpenRTXXModemInterface::isWritableArea().
  static const struct { const char *name; uint32_t start, end; } areas[] = {
    { "TyT settings, contacts and zones (MD-380/390: also channels)", 0x002000, 0x040000 },
    { "OpenRTX codeplug or TyT channels", 0x110000, 0x1a0000 },
    { "TyT DMR user database", 0x200000, 0xfa0000 },
    { "Channels, messages and Last Heard saved on the radio", 0xfa0000, 0xfb0000 }
  };
  for (const auto &a: areas) {
    uint32_t different = 0;
    for (uint32_t s=a.start; s<a.end; s+=SectorSize)
      if (0 != memcmp(_backup.constData()+s, _radio.constData()+s, SectorSize))
        different += SectorSize;
    _areas.append(Area{ a.name, a.start, a.end, different });
  }
  return true;
}

const QList<OpenRTXRestore::Area> &
OpenRTXRestore::areas() const {
  return _areas;
}

QList<OpenRTXRestore::Range>
OpenRTXRestore::ranges(const QList<int> &selected) const {
  QList<Range> ranges;
  QList<int> area;    // the area of each range
  for (int i=0; i<_areas.size(); i++) {
    if (! selected.contains(i))
      continue;
    const Area &a = _areas.at(i);
    for (uint32_t s=a.start; s<a.end; s+=SectorSize) {
      if (0 == memcmp(_backup.constData()+s, _radio.constData()+s, SectorSize))
        continue;
      if ((! ranges.isEmpty()) && (i == area.last())
          && ((ranges.last().first + ranges.last().second) == s)) {
        ranges.last().second += SectorSize;
      } else {
        ranges.append(Range(s, SectorSize));
        area.append(i);
      }
    }
  }
  // Join ranges of one area over the smallest gaps: the backup equals the radio there.
  while (ranges.size() > MaxRanges) {
    int best = -1; uint32_t bestGap = 0xffffffff;
    for (int i=0; i<ranges.size()-1; i++) {
      if (area.at(i) != area.at(i+1))
        continue;
      const uint32_t gap = ranges[i+1].first - (ranges[i].first + ranges[i].second);
      if (gap < bestGap) { bestGap = gap; best = i; }
    }
    ranges[best].second = ranges[best+1].first + ranges[best+1].second - ranges[best].first;
    ranges.removeAt(best+1);
    area.removeAt(best+1);
  }
  return ranges;
}

bool
OpenRTXRestore::matchesAfter(const QList<Range> &ranges, const QByteArray &after,
                             QList<uint32_t> &unchanged) const {
  unchanged.clear();
  foreach (const Range &r, ranges) {
    for (uint32_t s=r.first; s<(r.first+r.second) && (s<ComparedEnd); s+=SectorSize) {
      if (uint32_t(after.size()) < (s + SectorSize))
        return false;
      if (0 == memcmp(after.constData()+s, _backup.constData()+s, SectorSize))
        continue;
      if (0 != memcmp(after.constData()+s, _radio.constData()+s, SectorSize))
        return false;
      unchanged.append(s);
    }
  }
  return true;
}
