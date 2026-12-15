#include "openrtx_devmem.hh"
#include "openrtx_rtxc.hh"
#include "config.hh"
#include "channel.hh"
#include "zone.hh"
#include "logger.hh"
#include <QtEndian>
#include <cstring>


QString
OpenRTXDeviceMemory::bankName() {
  return QStringLiteral("Device Memory");
}

bool
OpenRTXDeviceMemory::isDeviceMemory(const Zone *zone) {
  return zone && (bankName() == zone->name());
}

Zone *
OpenRTXDeviceMemory::bank(const Config *config) {
  for (int i=0; i<config->zones()->count(); i++) {
    Zone *zone = config->zones()->zone(i);
    if (isDeviceMemory(zone))
      return zone;
  }
  return nullptr;
}

bool
OpenRTXDeviceMemory::onlyInDeviceMemory(const Channel *channel, const Config *config) {
  bool inDevmem = false;
  Channel *c = const_cast<Channel *>(channel);
  for (int i=0; i<config->zones()->count(); i++) {
    Zone *zone = config->zones()->zone(i);
    if (! zone->contains(c))
      continue;
    if (! isDeviceMemory(zone))
      return false;
    inDevmem = true;
  }
  return inDevmem;
}

unsigned int
OpenRTXDeviceMemory::slotAddress(unsigned int slot) {
  return Address + (slot / SlotsPerSector)*SectorSize + (slot % SlotsPerSector)*RecordSize;
}

uint16_t
OpenRTXDeviceMemory::crc(const uint8_t *data, size_t size) {
  uint16_t crc = 0;
  for (size_t i=0; i<size; i++) {
    uint16_t x = (crc >> 8) ^ data[i];
    x ^= x >> 4;
    crc = (crc << 8) ^ (x << 12) ^ (x << 5) ^ x;
  }
  return crc;
}

static bool
slotUsed(const uint8_t *rec) {
  if (OpenRTXDeviceMemory::Magic != qFromLittleEndian<quint16>(rec))
    return false;
  return qFromLittleEndian<quint16>(rec+2)
      == OpenRTXDeviceMemory::crc(rec+4, OpenRTXRTXC::ChannelSize);
}

unsigned int
OpenRTXDeviceMemory::usedSlots(const QByteArray &area) {
  if (area.size() < int(AreaSize))
    return 0;
  const uint8_t *ptr = (const uint8_t *)area.constData();
  unsigned int n = 0;
  for (unsigned int slot=0; slot<Slots; slot++)
    if (slotUsed(ptr + slotAddress(slot) - Address))
      n++;
  return n;
}

bool
OpenRTXDeviceMemory::isEmpty(const QByteArray &area) {
  if (area.size() < int(AreaSize))
    return true;
  const uint8_t *ptr = (const uint8_t *)area.constData();
  for (unsigned int slot=0; slot<Slots; slot++)
    if (slotUsed(ptr + slotAddress(slot) - Address))
      return false;
  return true;
}

int
OpenRTXDeviceMemory::decode(const QByteArray &area, Config *config, const ErrorStack &err) {
  if (area.size() < int(AreaSize)) {
    errMsg(err) << "Device memory area too small: " << area.size() << " bytes.";
    return -1;
  }

  const uint8_t *ptr = (const uint8_t *)area.constData();
  Zone *zone = new Zone(bankName());
  int count = 0;
  for (unsigned int slot=0; slot<Slots; slot++) {
    const uint8_t *rec = ptr + slotAddress(slot) - Address;
    if (! slotUsed(rec))
      continue;
    Channel *ch = OpenRTXRTXC::decodeChannel(rec+4, config, nullptr, slot);
    if (nullptr == ch)
      continue;
    config->channelList()->add(ch);
    zone->A()->add(ch);
    count++;
  }
  config->zones()->add(zone);
  logInfo() << "Decoded device memory: " << count << " saved channels.";
  return count;
}

bool
OpenRTXDeviceMemory::encode(const Config *config, QByteArray &area, const ErrorStack &err) {
  const Zone *zone = bank(config);
  if (nullptr == zone) {
    errMsg(err) << "No memory bank '" << bankName() << "'.";
    return false;
  }

  // List A, then the channels of list B not in A (as the codeplug banks)
  QList<const Channel *> channels;
  for (const ChannelRefList *list : {zone->A(), zone->B()}) {
    for (int j=0; j<list->count(); j++) {
      const Channel *c = list->get(j)->as<Channel>();
      if (c && (! channels.contains(c)))
        channels.append(c);
    }
  }
  if (channels.size() > int(Slots)) {
    errMsg(err) << "The device memory holds at most " << Slots << " channels, the bank '"
                << bankName() << "' has " << channels.size() << ".";
    return false;
  }

  area = QByteArray(AreaSize, '\xff');
  uint8_t *ptr = (uint8_t *)area.data();
  for (int slot=0; slot<channels.size(); slot++) {
    const Channel *c = channels.at(slot);
    if (! (c->is<FMChannel>() || c->is<M17Channel>())) {
      errMsg(err) << "Channel '" << c->name() << "' in '" << bankName()
                  << "': only FM and M17 channels can be saved on the radio.";
      return false;
    }
    uint8_t *rec = ptr + slotAddress(slot) - Address;
    OpenRTXRTXC::encodeChannel(c, config, rec+4);
    qToLittleEndian<quint16>(Magic, rec);
    qToLittleEndian<quint16>(crc(rec+4, OpenRTXRTXC::ChannelSize), rec+2);
  }
  logInfo() << "Encoded device memory: " << channels.size() << " channels.";
  return true;
}
