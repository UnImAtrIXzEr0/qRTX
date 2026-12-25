#include "openrtx_cleanup.hh"
#include "openrtx_rtxc.hh"
#include <QtEndian>
#include <cstring>

/* Areas of the SPI flash the firmware accepts for writing (segment whitelist, OpenRTX
 * backup.c) and what the TyT firmware kept there. */
static const uint32_t TyTCodeplugStart = 0x002000, TyTCodeplugEnd = 0x040000;
static const uint32_t TyTChannelStart  = 0x110000, TyTChannelEnd  = 0x1a0000;
// The last 64 kB of the database area (0xFA0000-0xFAFFFF) hold the channels saved on the radio
// (device memory) of newer firmware: never part of the clean-up.
static const uint32_t TyTDatabaseStart = 0x200000, TyTDatabaseEnd = 0xfa0000;
static const uint32_t FlashSize = 0x1000000;

bool
OpenRTXCleanup::plan(const QByteArray &flash, const ErrorStack &err) {
  return plan(flash, QList<uint32_t>(), err);
}

bool
OpenRTXCleanup::plan(const QByteArray &flash, const QList<uint32_t> &keep, const ErrorStack &err) {
  _areas.clear();
  _ranges.clear();
  _codeplugEnd = 0;

  if (FlashSize != uint32_t(flash.size())) {
    errMsg(err) << "Expected a complete flash image of 16 MB, got " << flash.size() << " bytes.";
    return false;
  }

  // A smaller flash answers with its content repeated: the DMR database area would then be the
  // codeplug area.
  if (0 == memcmp(flash.constData(), flash.constData()+FlashSize/2, FlashSize/2)) {
    errMsg(err) << "The flash of this radio is smaller than 16 MB or empty, its areas are not "
                   "known.";
    return false;
  }

  // The RTXC codeplug must be there and valid, it is kept.
  const uint8_t *rtxc = reinterpret_cast<const uint8_t *>(flash.constData()) + TyTChannelStart;
  if (! OpenRTXRTXC::isContainer(rtxc, TyTChannelEnd-TyTChannelStart)) {
    errMsg(err) << "The radio holds no OpenRTX codeplug (RTXC) at "
                << Qt::hex << TyTChannelStart << "h. Write your codeplug with qRTX first, "
                   "otherwise the radio would have no channels after the clean-up.";
    return false;
  }
  uint32_t rtxcEnd = TyTChannelStart + OpenRTXRTXC::ContainerHeaderSize
      + qFromLittleEndian<quint32>(rtxc+8);
  rtxcEnd = ((rtxcEnd + SectorSize - 1) / SectorSize) * SectorSize;
  _codeplugEnd = rtxcEnd;

  struct { const char *name; uint32_t start, end; } areas[] = {
    { "TyT codeplug (settings, contacts, zones, scan lists)", TyTCodeplugStart, TyTCodeplugEnd },
    { "TyT channels behind the OpenRTX codeplug", rtxcEnd, TyTChannelEnd },
    { "TyT DMR user database", TyTDatabaseStart, TyTDatabaseEnd }
  };
  for (const auto &a: areas) {
    if (a.start >= a.end)
      continue;
    _areas.append(Area{ a.name, a.start, a.end, addUsed(flash, a.start, a.end, keep) });
  }

  // The firmware takes at most MaxRanges segments per write: join the ranges with the smallest
  // gaps (the gap is erased as well, which does no harm inside these areas).
  while (_ranges.size() > MaxRanges) {
    int best = 0; uint32_t bestGap = 0xffffffff;
    for (int i=0; i<_ranges.size()-1; i++) {
      uint32_t gap = _ranges[i+1].first - (_ranges[i].first + _ranges[i].second);
      if (gap < bestGap) { bestGap = gap; best = i; }
    }
    _ranges[best].second = _ranges[best+1].first + _ranges[best+1].second - _ranges[best].first;
    _ranges.removeAt(best+1);
  }
  return true;
}

uint32_t
OpenRTXCleanup::addUsed(const QByteArray &flash, uint32_t start, uint32_t end,
                        const QList<uint32_t> &keep) {
  uint32_t used = 0;
  for (uint32_t addr=start; addr<end; ) {
    uint32_t next = qMin(end, ((addr / ChunkSize) + 1) * ChunkSize);
    bool erased = true;
    for (uint32_t i=addr; erased && (i<next); i++) {
      if (keep.contains(i - (i % SectorSize))) {
        i = i - (i % SectorSize) + SectorSize - 1;   // sector known to resist the erase
        continue;
      }
      erased = (0xff == uint8_t(flash.at(i)));
    }
    if (! erased) {
      used += next-addr;
      // Join with the previous range if adjacent
      if ((! _ranges.isEmpty()) && ((_ranges.last().first + _ranges.last().second) == addr))
        _ranges.last().second += next-addr;
      else
        _ranges.append(Range(addr, next-addr));
    }
    addr = next;
  }
  return used;
}

const QList<OpenRTXCleanup::Area> &
OpenRTXCleanup::areas() const {
  return _areas;
}

const QList<OpenRTXCleanup::Range> &
OpenRTXCleanup::ranges() const {
  return _ranges;
}

uint32_t
OpenRTXCleanup::total() const {
  uint32_t sum = 0;
  foreach (const Range &r, _ranges)
    sum += r.second;
  return sum;
}

void
OpenRTXCleanup::apply(QByteArray &flash) const {
  foreach (const Range &r, _ranges)
    memset(flash.data()+r.first, 0xff, r.second);
}

uint32_t
OpenRTXCleanup::codeplugEnd() const {
  return _codeplugEnd;
}

bool
OpenRTXCleanup::matchesBefore(const QByteArray &before, const QByteArray &again) const {
  if ((0 == _codeplugEnd) || (uint32_t(before.size()) < _codeplugEnd)
      || (uint32_t(again.size()) < _codeplugEnd))
    return false;
  return 0 == memcmp(before.constData(), again.constData(), _codeplugEnd);
}

bool
OpenRTXCleanup::matchesAfter(const QByteArray &before, const QByteArray &after,
                             QList<uint32_t> *unerased) const {
  if ((0 == _codeplugEnd) || (uint32_t(before.size()) < _codeplugEnd)
      || (uint32_t(after.size()) < _codeplugEnd))
    return false;
  if (unerased)
    unerased->clear();

  QByteArray expected = before.left(_codeplugEnd);
  foreach (const Range &r, _ranges) {
    if (r.first >= _codeplugEnd)
      continue;
    memset(expected.data()+r.first, 0xff, qMin(r.second, _codeplugEnd - r.first));
  }

  for (uint32_t s=0; s<_codeplugEnd; s+=SectorSize) {
    uint32_t len = qMin(SectorSize, _codeplugEnd - s);
    if (0 == memcmp(expected.constData()+s, after.constData()+s, len))
      continue;
    // Only a planned sector may differ from what was expected, and only by keeping its content.
    bool planned = false;
    foreach (const Range &r, _ranges)
      planned |= (s >= r.first) && (s < (r.first + r.second));
    if ((! planned) || (! unerased) || (0 != memcmp(before.constData()+s, after.constData()+s, len)))
      return false;
    unerased->append(s);
  }
  return true;
}
