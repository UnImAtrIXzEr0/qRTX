#include "openrtx_rtxc.hh"
#include "openrtx_devmem.hh"
#include "config.hh"
#include "channel.hh"
#include "contact.hh"
#include "zone.hh"
#include "logger.hh"
#include <QtEndian>
#include <QDateTime>
#include <QHash>
#include <algorithm>
#include <QSet>
#include <cstring>

/* RTXC header */
#define RTXC_MAGIC          0x43585452ULL   // "RTXC"
#define RTXC_VERSION        ((0<<8)|2)      // v0.2
#define HDR_MAGIC           0x00
#define HDR_VERSION         0x08
#define HDR_AUTHOR          0x0a
#define HDR_DESCR           0x2a
#define HDR_TIMESTAMP       0x4a
#define HDR_CT_COUNT        0x52
#define HDR_CH_COUNT        0x54
#define HDR_B_COUNT         0x56

/* channel_t */
#define CH_MODE             0x00
#define CH_FLAGS            0x01    // bandwidth:2, rx_only:1, m17_can:4
#define CH_POWER            0x02
#define CH_RX_FREQ          0x06
#define CH_TX_FREQ          0x0a
#define CH_SCANLIST         0x0e
#define CH_GROUPLIST        0x0f
#define CH_NAME             0x10
#define CH_DESCR            0x30
#define CH_GEO              0x50
#define CH_INFO             0x59    // fm, dmr or m17 info block
#define CH_M17_DEST         0x5e
#define CH_M17_META         0x68
#define CH_SQL_LEVEL        0x9d

/* contact_t */
#define CT_NAME             0x00
#define CT_MODE             0x20
#define CT_INFO             0x21

/* OpenRTX operating modes */
#define OPMODE_FM           1
#define OPMODE_DMR          2
#define OPMODE_M17          3

#define M17_DEST_SIZE       10
#define M17_META_SIZE       53
#define SQL_LEVEL_DEFAULT   3
#define SQL_LEVEL_MAX       11
// Firmware squelch setting (channel byte CH_SQL_LEVEL): 0 = off, 1..15 =
// S-level (threshold -127 + 6 * level dBm), SQL_DBM_TOP..SQL_DBM_BOTTOM =
// threshold in dBm as positive value (109 = -109 dBm), set on the radio
// in 3 dB steps.
#define SQL_DBM_TOP         55
#define SQL_DBM_BOTTOM      124

static const uint16_t ctcssTones[] = {
  670, 693, 719, 744, 770, 797, 825, 854, 885, 915, 948, 974, 1000, 1035,
  1072, 1109, 1148, 1188, 1230, 1273, 1318, 1365, 1413, 1462, 1514, 1567,
  1598, 1622, 1655, 1679, 1713, 1738, 1773, 1799, 1835, 1862, 1899, 1928,
  1966, 1995, 2035, 2065, 2107, 2181, 2257, 2291, 2336, 2418, 2503, 2541
};
static const int numCtcssTones = sizeof(ctcssTones)/sizeof(ctcssTones[0]);


/** Level (1..10) of a firmware squelch setting. A threshold in dBm set on
 * the radio is mapped to the nearest S-level (6 dB steps), so it may move
 * by up to 3 dB when the codeplug is written back. */
static unsigned int
decodeSquelch(uint8_t sql) {
  int dbm;
  if ((sql >= SQL_DBM_TOP) && (sql <= SQL_DBM_BOTTOM))
    dbm = -int(sql);
  else
    dbm = -127 + 6*int(std::min<unsigned int>(sql, SQL_LEVEL_MAX));
  int level = (dbm + 127 + 3) / 6;
  return (unsigned int) std::max(1, std::min(10, level));
}

uint32_t
OpenRTXRTXC::crc32(const uint8_t *data, size_t size, uint32_t crc) {
  crc = ~crc;
  for (size_t i=0; i<size; i++) {
    crc ^= data[i];
    for (int b=0; b<8; b++)
      crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

bool
OpenRTXRTXC::encodeM17Address(const QString &call, uint8_t *addr) {
  QString c = call.trimmed().toUpper();
  if (c.isEmpty() || (c.size() > 9))
    return false;
  uint64_t value = 0;
  for (int i=c.size()-1; i>=0; i--) {
    char ch = c.at(i).toLatin1();
    unsigned int v;
    if (('A' <= ch) && ('Z' >= ch)) v = (ch-'A') + 1;
    else if (('0' <= ch) && ('9' >= ch)) v = (ch-'0') + 27;
    else if ('-' == ch) v = 37;
    else if ('/' == ch) v = 38;
    else if ('.' == ch) v = 39;
    else if (' ' == ch) v = 0;
    else return false;
    value = value*40 + v;
  }
  for (int i=5; i>=0; i--) {
    addr[i] = value & 0xff;
    value >>= 8;
  }
  return true;
}

QString
OpenRTXRTXC::decodeM17Address(const uint8_t *addr) {
  static const char charMap[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-/.";
  uint64_t value = 0;
  for (int i=0; i<6; i++)
    value = (value << 8) | addr[i];
  QString result;
  while (value) {
    result.append(QChar(charMap[value % 40]));
    value /= 40;
  }
  return result.trimmed();
}


static void
writeString(uint8_t *ptr, const QString &str, size_t size) {
  memset(ptr, 0, size);
  QByteArray latin = str.toLatin1().left(size-1);
  memcpy(ptr, latin.constData(), latin.size());
}

static QString
readString(const uint8_t *ptr, size_t size) {
  size_t len = 0;
  while ((len < size) && ptr[len] && (0xff != ptr[len]))
    len++;
  return QString::fromLatin1((const char *)ptr, len).trimmed();
}

static bool
encodeTone(const SelectiveCall &tone, uint8_t &enabled, uint8_t &index, const QString &channel) {
  enabled = 0; index = 0;
  if (tone.isInvalid())
    return true;
  if (! tone.isCTCSS()) {
    logWarn() << "Channel '" << channel << "': OpenRTX supports only CTCSS, tone ignored.";
    return true;
  }
  unsigned int dHz = (unsigned int)(tone.Hz()*10 + 0.5);
  for (int i=0; i<numCtcssTones; i++) {
    if (ctcssTones[i] == dHz) {
      enabled = 1; index = i;
      return true;
    }
  }
  logWarn() << "Channel '" << channel << "': CTCSS tone " << tone.Hz()
            << " Hz not supported by OpenRTX, ignored.";
  return true;
}


bool
OpenRTXRTXC::isContainer(const uint8_t *data, size_t size) {
  if (size < ContainerHeaderSize)
    return false;
  if (0 != memcmp(data, "ORTXCPS1", 8))
    return false;
  uint32_t len = qFromLittleEndian<quint32>(data+8);
  uint32_t crc = qFromLittleEndian<quint32>(data+12);
  if ((len < HeaderSize) || (len > (size-ContainerHeaderSize)))
    return false;
  return crc == crc32(data+ContainerHeaderSize, len);
}


void
OpenRTXRTXC::encodeChannel(const Channel *c, const Config *config, uint8_t *cptr,
                           const QHash<const Contact *, unsigned int> *contactIndex) {
  memset(cptr, 0, ChannelSize);
  unsigned int can = 0;
  uint8_t bandwidth = 0; // 12.5 kHz
  uint8_t sqlLevel = SQL_LEVEL_DEFAULT;
  writeString(cptr+CH_NAME, c->name(), StringSize);
  qToLittleEndian<quint32>(c->effectiveMilliwatts(config->settings()->power()), cptr+CH_POWER);
  qToLittleEndian<quint32>(c->rxFrequency().inHz(), cptr+CH_RX_FREQ);
  qToLittleEndian<quint32>(c->txFrequency().inHz(), cptr+CH_TX_FREQ);
  qToLittleEndian<quint16>(500, cptr+CH_GEO+7); // altitude 0 m, stored +500

  if (c->is<FMChannel>()) {
    const FMChannel *fm = c->as<FMChannel>();
    cptr[CH_MODE] = OPMODE_FM;
    bandwidth = (FMChannel::Bandwidth::Wide == fm->bandwidth()) ? 1 : 0;
    uint8_t en, idx;
    encodeTone(fm->rxTone(), en, idx, c->name());
    cptr[CH_INFO+0] = en | (idx << 1);
    encodeTone(fm->txTone(), en, idx, c->name());
    cptr[CH_INFO+1] = en | (idx << 1);
    if (fm->squelchDisabled())
      sqlLevel = 0;
    else if (! fm->defaultSquelch())
      sqlLevel = std::min<unsigned int>(fm->squelch().value(), SQL_LEVEL_MAX);
  } else if (c->is<DMRChannel>()) {
    const DMRChannel *dmr = c->as<DMRChannel>();
    cptr[CH_MODE] = OPMODE_DMR;
    cptr[CH_INFO+0] = (dmr->colorCode() & 0x0f) | ((dmr->colorCode() & 0x0f) << 4);
    cptr[CH_INFO+1] = (DMRChannel::TimeSlot::TS2 == dmr->timeSlot()) ? 2 : 1;
    unsigned int ct = (dmr->contact() && contactIndex && contactIndex->contains(dmr->contact()))
        ? (*contactIndex)[dmr->contact()] : 0;
    qToLittleEndian<quint16>(ct, cptr+CH_INFO+2);
  } else {
    const M17Channel *m17 = c->as<M17Channel>();
    cptr[CH_MODE] = OPMODE_M17;
    can = m17->accessNumber() & 0x0f;
    cptr[CH_INFO+1] = 1; // voice, no encryption
    cptr[CH_INFO+2] = m17->aprsEnabled() ? 1 : 0;
    const M17Contact *dest = m17->contact();
    if (dest && (! dest->isBroadcast())) {
      // Without a contact table (device memory) only the destination text is stored.
      if (contactIndex && contactIndex->contains(dest))
        qToLittleEndian<quint16>((*contactIndex)[dest], cptr+CH_INFO+3);
      writeString(cptr+CH_M17_DEST, dest->call().trimmed().toUpper(), M17_DEST_SIZE);
    }
    writeString(cptr+CH_M17_META, m17->metaText(), M17_META_SIZE);
  }

  cptr[CH_FLAGS] = (bandwidth & 0x03) | (c->rxOnly() ? 0x04 : 0x00) | ((can & 0x0f) << 3);
  cptr[CH_SCANLIST] = 0;
  cptr[CH_GROUPLIST] = 0;
  cptr[CH_SQL_LEVEL] = sqlLevel;
}


bool
OpenRTXRTXC::encode(const Config *config, QByteArray &container, size_t size, const ErrorStack &err) {
  // Contacts: DMR and M17 (broadcast contacts are not stored, an empty destination is broadcast)
  QList<const Contact *> contacts;
  QHash<const Contact *, unsigned int> contactIndex;
  for (int i=0; i<config->contacts()->count(); i++) {
    const Contact *c = config->contacts()->contact(i);
    if (c->is<DMRContact>() || (c->is<M17Contact>() && (! c->as<M17Contact>()->isBroadcast()))) {
      contacts.append(c);
      contactIndex[c] = contacts.size(); // 1-based
    }
  }

  // Channels: FM, DMR and M17
  QList<const Channel *> channels;
  QHash<const Channel *, unsigned int> channelIndex;
  for (int i=0; i<config->channelList()->count(); i++) {
    const Channel *c = config->channelList()->channel(i);
    // Channels only saved on the radio go to the device memory, not into the codeplug
    if (OpenRTXDeviceMemory::onlyInDeviceMemory(c, config))
      continue;
    if (c->is<FMChannel>() || c->is<DMRChannel>() || c->is<M17Channel>()) {
      channelIndex[c] = channels.size(); // 0-based, as used by banks
      channels.append(c);
    } else {
      logWarn() << "Channel '" << c->name() << "' skipped: mode not supported by OpenRTX.";
    }
  }

  // Banks from zones
  QList<QPair<QString, QList<uint32_t>>> banks;
  for (int i=0; i<config->zones()->count(); i++) {
    const Zone *zone = config->zones()->zone(i);
    if (OpenRTXDeviceMemory::isDeviceMemory(zone))
      continue;
    QList<uint32_t> members; QSet<uint32_t> seen;
    for (const ChannelRefList *list : {zone->A(), zone->B()}) {
      for (int j=0; j<list->count(); j++) {
        const Channel *c = list->get(j)->as<Channel>();
        if ((nullptr == c) || (! channelIndex.contains(c)))
          continue;
        uint32_t idx = channelIndex[c];
        if (seen.contains(idx))
          continue;
        seen.insert(idx); members.append(idx);
      }
    }
    banks.append({zone->name(), members});
  }

  if ((contacts.size() > 0xffff) || (channels.size() > 0xffff) || (banks.size() > 0xffff)) {
    errMsg(err) << "Too many contacts, channels or zones for an OpenRTX codeplug.";
    return false;
  }

  // Layout
  size_t banksSize = 0;
  for (const auto &bank : banks)
    banksSize += BankHeaderSize + 4*bank.second.size();
  size_t dataSize = HeaderSize + contacts.size()*ContactSize + channels.size()*ChannelSize
      + banks.size()*4 + banksSize;
  if ((ContainerHeaderSize + dataSize) > size) {
    errMsg(err) << "OpenRTX codeplug too large: " << dataSize << " bytes, "
                << (size-ContainerHeaderSize) << " bytes available.";
    return false;
  }

  QByteArray data(dataSize, 0);
  uint8_t *ptr = (uint8_t *)data.data();

  // Header
  qToLittleEndian<quint64>(RTXC_MAGIC, ptr+HDR_MAGIC);
  qToLittleEndian<quint16>(RTXC_VERSION, ptr+HDR_VERSION);
  writeString(ptr+HDR_AUTHOR, "qRTX", StringSize);
  writeString(ptr+HDR_DESCR, "", StringSize);
  qToLittleEndian<quint64>(QDateTime::currentSecsSinceEpoch(), ptr+HDR_TIMESTAMP);
  qToLittleEndian<quint16>(contacts.size(), ptr+HDR_CT_COUNT);
  qToLittleEndian<quint16>(channels.size(), ptr+HDR_CH_COUNT);
  qToLittleEndian<quint16>(banks.size(), ptr+HDR_B_COUNT);

  // Contacts
  uint8_t *cptr = ptr + HeaderSize;
  for (const Contact *c : contacts) {
    if (c->is<DMRContact>()) {
      const DMRContact *dmr = c->as<DMRContact>();
      writeString(cptr+CT_NAME, dmr->name(), StringSize);
      cptr[CT_MODE] = OPMODE_DMR;
      qToLittleEndian<quint32>(dmr->number(), cptr+CT_INFO);
      uint8_t type = 0;
      switch (dmr->type()) {
      case DMRContact::GroupCall: type = 0; break;
      case DMRContact::PrivateCall: type = 1; break;
      case DMRContact::AllCall: type = 2; break;
      }
      cptr[CT_INFO+4] = type | (dmr->ring() ? 0x04 : 0x00);
    } else {
      const M17Contact *m17 = c->as<M17Contact>();
      // The name holds the address, the firmware uses it as destination.
      writeString(cptr+CT_NAME, m17->call().trimmed().toUpper(), StringSize);
      cptr[CT_MODE] = OPMODE_M17;
      if (! encodeM17Address(m17->call(), cptr+CT_INFO)) {
        errMsg(err) << "Invalid M17 call '" << m17->call() << "' of contact '" << m17->name()
                    << "'.";
        return false;
      }
    }
    cptr += ContactSize;
  }

  // Channels
  for (const Channel *c : channels) {
    encodeChannel(c, config, cptr, &contactIndex);
    cptr += ChannelSize;
  }

  // Bank offset table, offsets relative to the end of the table
  uint8_t *table = cptr;
  uint8_t *bptr = table + 4*banks.size();
  for (int i=0; i<banks.size(); i++) {
    qToLittleEndian<quint32>(bptr - (table + 4*banks.size()), table + 4*i);
    writeString(bptr, banks[i].first, StringSize);
    qToLittleEndian<quint16>(banks[i].second.size(), bptr+StringSize);
    bptr += BankHeaderSize;
    for (uint32_t idx : banks[i].second) {
      qToLittleEndian<quint32>(idx, bptr);
      bptr += 4;
    }
  }

  container = QByteArray(size, '\xff');
  uint8_t *out = (uint8_t *)container.data();
  memcpy(out, "ORTXCPS1", 8);
  qToLittleEndian<quint32>(data.size(), out+8);
  qToLittleEndian<quint32>(crc32((const uint8_t *)data.constData(), data.size()), out+12);
  memcpy(out+ContainerHeaderSize, data.constData(), data.size());

  logInfo() << "Encoded OpenRTX codeplug: " << contacts.size() << " contacts, "
            << channels.size() << " channels, " << banks.size() << " banks, "
            << data.size() << " bytes.";
  return true;
}


Channel *
OpenRTXRTXC::decodeChannel(const uint8_t *cptr, Config *config,
                           QHash<unsigned int, Contact *> *contacts, unsigned int index) {
  QString name = readString(cptr+CH_NAME, StringSize);
  Channel *obj = nullptr;
  uint8_t mode = cptr[CH_MODE];
  if (OPMODE_FM == mode) {
    FMChannel *fm = new FMChannel();
    fm->setBandwidth((cptr[CH_FLAGS] & 0x03) ? FMChannel::Bandwidth::Wide
                                             : FMChannel::Bandwidth::Narrow);
    uint8_t rx = cptr[CH_INFO+0], tx = cptr[CH_INFO+1];
    if ((rx & 1) && ((rx>>1) < numCtcssTones))
      fm->setRXTone(SelectiveCall(ctcssTones[rx>>1]/10.0));
    if ((tx & 1) && ((tx>>1) < numCtcssTones))
      fm->setTXTone(SelectiveCall(ctcssTones[tx>>1]/10.0));
    uint8_t sql = cptr[CH_SQL_LEVEL];
    if (0 == sql)
      fm->setSquelch(Level::null());
    else if (SQL_LEVEL_DEFAULT == sql)
      fm->setSquelchDefault();
    else
      fm->setSquelch(Level::fromValue(decodeSquelch(sql)));
    obj = fm;
  } else if (OPMODE_DMR == mode) {
    DMRChannel *dmr = new DMRChannel();
    dmr->setColorCode(cptr[CH_INFO+0] & 0x0f);
    dmr->setTimeSlot((2 == cptr[CH_INFO+1]) ? DMRChannel::TimeSlot::TS2
                                            : DMRChannel::TimeSlot::TS1);
    unsigned int ct = qFromLittleEndian<quint16>(cptr+CH_INFO+2);
    if (contacts && contacts->contains(ct) && (*contacts)[ct]->is<DMRContact>())
      dmr->setContact((*contacts)[ct]->as<DMRContact>());
    obj = dmr;
  } else if (OPMODE_M17 == mode) {
    M17Channel *m17 = new M17Channel();
    m17->setAccessNumber((cptr[CH_FLAGS] >> 3) & 0x0f);
    m17->setMode(M17Channel::Mode::Voice);
    m17->setEncryptionMode(M17Channel::EncryptionMode::None);
    m17->enableAPRS(1 == cptr[CH_INFO+2]);
    m17->setMetaText(readString(cptr+CH_M17_META, M17_META_SIZE));
    unsigned int ct = qFromLittleEndian<quint16>(cptr+CH_INFO+3);
    QString dest = readString(cptr+CH_M17_DEST, M17_DEST_SIZE);
    if (contacts && contacts->contains(ct) && (*contacts)[ct]->is<M17Contact>()) {
      m17->setContact((*contacts)[ct]->as<M17Contact>());
    } else if ((! dest.isEmpty()) && (contacts || (0 != dest.compare("ALL", Qt::CaseInsensitive)))) {
      // Destination without contact: find or create one, a channel holds its destination only as
      // a contact. "ALL", the default of a channel saved on the radio, is no destination.
      M17Contact *found = nullptr;
      for (int j=0; j<config->contacts()->count(); j++) {
        Contact *c = config->contacts()->contact(j);
        if (c->is<M17Contact>() && (0 == c->as<M17Contact>()->call().compare(dest, Qt::CaseInsensitive)))
          found = c->as<M17Contact>();
      }
      uint8_t address[6];
      if ((nullptr == found) && (contacts || encodeM17Address(dest, address))) {
        found = new M17Contact(dest, false, dest);
        config->contacts()->add(found);
        if (contacts)
          contacts->insert(0x10000 + index, found);
      }
      if (found)
        m17->setContact(found);
    }
    obj = m17;
  } else {
    logWarn() << "Skip channel '" << name << "' at index " << index << ": unsupported mode "
              << mode << ".";
    return nullptr;
  }

  obj->setName(name);
  obj->setRXFrequency(Frequency::fromHz(qFromLittleEndian<quint32>(cptr+CH_RX_FREQ)));
  obj->setTXFrequency(Frequency::fromHz(qFromLittleEndian<quint32>(cptr+CH_TX_FREQ)));
  obj->setRXOnly(cptr[CH_FLAGS] & 0x04);
  obj->setPowerMilliwatts(qFromLittleEndian<quint32>(cptr+CH_POWER));
  return obj;
}


bool
OpenRTXRTXC::decode(const uint8_t *data, size_t size, Config *config, const ErrorStack &err) {
  if (! isContainer(data, size)) {
    errMsg(err) << "No valid OpenRTX codeplug found.";
    return false;
  }
  uint32_t len = qFromLittleEndian<quint32>(data+8);
  const uint8_t *ptr = data + ContainerHeaderSize;

  if (RTXC_MAGIC != qFromLittleEndian<quint64>(ptr+HDR_MAGIC)) {
    errMsg(err) << "Invalid OpenRTX codeplug magic.";
    return false;
  }
  uint16_t version = qFromLittleEndian<quint16>(ptr+HDR_VERSION);
  if (0 != (version >> 8)) {
    errMsg(err) << "Unsupported OpenRTX codeplug version " << (version>>8) << "."
                << (version & 0xff) << ".";
    return false;
  }
  unsigned int numContacts = qFromLittleEndian<quint16>(ptr+HDR_CT_COUNT);
  unsigned int numChannels = qFromLittleEndian<quint16>(ptr+HDR_CH_COUNT);
  unsigned int numBanks = qFromLittleEndian<quint16>(ptr+HDR_B_COUNT);
  size_t tableOffset = HeaderSize + numContacts*ContactSize + numChannels*ChannelSize;
  size_t banksOffset = tableOffset + 4*numBanks;
  if (banksOffset > len) {
    errMsg(err) << "OpenRTX codeplug truncated.";
    return false;
  }

  config->clear();

  // Contacts
  QHash<unsigned int, Contact *> contacts; // 1-based
  const uint8_t *cptr = ptr + HeaderSize;
  for (unsigned int i=0; i<numContacts; i++, cptr += ContactSize) {
    QString name = readString(cptr+CT_NAME, StringSize);
    Contact *obj = nullptr;
    if (OPMODE_DMR == cptr[CT_MODE]) {
      DMRContact::Type type = DMRContact::GroupCall;
      switch (cptr[CT_INFO+4] & 0x03) {
      case 1: type = DMRContact::PrivateCall; break;
      case 2: type = DMRContact::AllCall; break;
      default: break;
      }
      obj = new DMRContact(type, name, qFromLittleEndian<quint32>(cptr+CT_INFO),
                           cptr[CT_INFO+4] & 0x04);
    } else if (OPMODE_M17 == cptr[CT_MODE]) {
      QString call = decodeM17Address(cptr+CT_INFO);
      obj = new M17Contact(name.isEmpty() ? call : name, false, call);
    } else {
      logWarn() << "Skip contact '" << name << "' at index " << i << ": unsupported mode "
                << cptr[CT_MODE] << ".";
      continue;
    }
    config->contacts()->add(obj);
    contacts[i+1] = obj;
  }

  // Channels
  QHash<unsigned int, Channel *> channels; // 0-based
  for (unsigned int i=0; i<numChannels; i++, cptr += ChannelSize) {
    Channel *obj = decodeChannel(cptr, config, &contacts, i);
    if (nullptr == obj)
      continue;
    config->channelList()->add(obj);
    channels[i] = obj;
  }

  // Banks -> zones
  for (unsigned int i=0; i<numBanks; i++) {
    uint32_t rel = qFromLittleEndian<quint32>(ptr + tableOffset + 4*i);
    size_t off = banksOffset + rel;
    if ((rel > len) || ((off + BankHeaderSize) > len)) {
      logWarn() << "Skip bank " << i << ": invalid offset.";
      continue;
    }
    unsigned int count = qFromLittleEndian<quint16>(ptr+off+StringSize);
    if ((off + BankHeaderSize + 4*count) > len) {
      logWarn() << "Skip bank " << i << ": truncated.";
      continue;
    }
    Zone *zone = new Zone(readString(ptr+off, StringSize));
    for (unsigned int j=0; j<count; j++) {
      uint32_t idx = qFromLittleEndian<quint32>(ptr+off+BankHeaderSize+4*j);
      if (channels.contains(idx))
        zone->A()->add(channels[idx]);
      else
        logWarn() << "Bank '" << zone->name() << "': ignored invalid channel index " << idx << ".";
    }
    config->zones()->add(zone);
  }

  logInfo() << "Decoded OpenRTX codeplug: " << config->contacts()->count() << " contacts, "
            << config->channelList()->count() << " channels, " << config->zones()->count()
            << " zones.";
  return true;
}
