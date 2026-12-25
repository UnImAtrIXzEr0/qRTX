#include "openrtx_uv390_codeplug.hh"
#include "md390_codeplug.hh"
#include "openrtx_rtxc.hh"
#include "openrtx_devmem.hh"
#include "openrtx_msgtemplates.hh"
#include "config.hh"
#include "channel.hh"
#include "contact.hh"
#include "scanlist.hh"
#include "logger.hh"
#include "utils.hh"
#include "intermediaterepresentation.hh"
#include <QtEndian>

#define NUM_CONTACTS               10000
#define ADDR_CONTACTS           0x140000
#define CONTACT_SIZE            0x000024


OpenRTXUV390Codeplug::OpenRTXUV390Codeplug(QObject *parent)
  : UV390Codeplug(parent), _rtxc(false), _md3x0(false)
{
  // pass...
}

bool
OpenRTXUV390Codeplug::hasRTXC() const {
  const uint8_t *ptr = const_cast<OpenRTXUV390Codeplug *>(this)->data(OpenRTXRTXC::FlashAddress);
  return OpenRTXRTXC::isContainer(ptr, OpenRTXRTXC::FlashSize);
}

void
OpenRTXUV390Codeplug::setRTXC(bool enable) {
  _rtxc = enable;
}

bool
OpenRTXUV390Codeplug::rtxcEnabled() const {
  return _rtxc;
}

void
OpenRTXUV390Codeplug::setMD3x0(bool enable) {
  _md3x0 = enable;
}

bool
OpenRTXUV390Codeplug::decode(Config *config, const ErrorStack &err) {
  if (hasRTXC()) {
    logInfo() << "Found native OpenRTX codeplug at "
              << Qt::hex << OpenRTXRTXC::FlashAddress << "h.";
    if (! OpenRTXRTXC::decode(data(OpenRTXRTXC::FlashAddress), OpenRTXRTXC::FlashSize, config, err))
      return false;
  } else if (_md3x0) {
    // The channels set with the TyT software, which the firmware uses until it gets its own
    // codeplug. The first area is the same as on the MD-UV390, its content is not.
    MD390Codeplug tyt;
    DFUFile::Element &area = tyt.image(0).element(0);
    memcpy(area.data().data(), data(area.address()), area.data().size());
    if (! tyt.decode(config, err))
      return false;
  } else if (! UV390Codeplug::decode(config, err)) {
    return false;
  }

  // Channels saved on the radio: an extra memory bank, as on the radio
  if (! _deviceMemory.isEmpty()) {
    if (0 > OpenRTXDeviceMemory::decode(_deviceMemory, config, err))
      return false;
  }

  // Message templates, if the radio has its own
  if (! _messageTemplates.isEmpty())
    OpenRTXMessageTemplates::decode(_messageTemplates, config, err);
  return true;
}

void
OpenRTXUV390Codeplug::setMessageTemplates(const QByteArray &area) {
  _messageTemplates = area;
}

bool
OpenRTXUV390Codeplug::writesMessageTemplates() const {
  if (_encodedMessageTemplates.isEmpty())
    return false;
  // Not read: write only if there are templates
  if (_messageTemplates.isEmpty())
    return OpenRTXMessageTemplates::isValid(_encodedMessageTemplates);
  // Unchanged, or no templates on either side (any content without a valid record)
  if (_messageTemplates == _encodedMessageTemplates)
    return false;
  return OpenRTXMessageTemplates::isValid(_messageTemplates)
      || OpenRTXMessageTemplates::isValid(_encodedMessageTemplates);
}

const QByteArray &
OpenRTXUV390Codeplug::encodedMessageTemplates() const {
  return _encodedMessageTemplates;
}

void
OpenRTXUV390Codeplug::setDeviceMemory(const QByteArray &area) {
  _deviceMemory = area;
}

const QByteArray &
OpenRTXUV390Codeplug::deviceMemory() const {
  return _deviceMemory;
}

bool
OpenRTXUV390Codeplug::writesDeviceMemory() const {
  return ! _encodedDeviceMemory.isEmpty();
}

const QByteArray &
OpenRTXUV390Codeplug::encodedDeviceMemory() const {
  return _encodedDeviceMemory;
}

bool
OpenRTXUV390Codeplug::encode(Config *config, const Flags &flags, const ErrorStack &err) {
  if ((! _rtxc) && _md3x0) {
    errMsg(err) << "The firmware on the radio cannot read a codeplug written by qRTX.";
    return false;
  }
  if (! _rtxc) {
    // The TyT codeplug format stores a DMR ID. The RTXC format does not need one.
    if (config->settings()->defaultIdRef()->isNull()) {
      errMsg(err) << "The firmware on the radio uses the TyT codeplug format, which needs a "
                     "radio ID. Add one under 'Radio IDs' or update the firmware.";
      return false;
    }
    return UV390Codeplug::encode(config, flags, err);
  }

  QByteArray container;
  if (! OpenRTXRTXC::encode(config, container, OpenRTXRTXC::FlashSize, err))
    return false;
  memcpy(data(OpenRTXRTXC::FlashAddress), container.constData(), container.size());

  // The device memory is only written if the configuration has its bank.
  _encodedDeviceMemory.clear();
  if (OpenRTXDeviceMemory::bank(config)
      && (! OpenRTXDeviceMemory::encode(config, _encodedDeviceMemory, err))) {
    _encodedDeviceMemory.clear();
    return false;
  }

  _encodedMessageTemplates.clear();
  if (! OpenRTXMessageTemplates::encode(config, _encodedMessageTemplates, err)) {
    _encodedMessageTemplates.clear();
    return false;
  }
  return true;
}

Config *
OpenRTXUV390Codeplug::preprocess(Config *config, const ErrorStack &err) const {
  // Skip the TyT pre-processing, that removes M17 channels.
  Config *intermediate = Codeplug::preprocess(config, err);
  if (nullptr == intermediate) {
    errMsg(err) << "Cannot pre-process codeplug for OpenRTX device.";
    return nullptr;
  }

  // Remove all AM channels
  ObjectFilterVisitor amFilter{AMChannel::staticMetaObject};
  if (! amFilter.process(intermediate, err)) {
    errMsg(err) << "Cannot remove AM channels.";
    delete intermediate;
    return nullptr;
  }

  return intermediate;
}

bool
OpenRTXUV390Codeplug::index(Config *config, Context &ctx, const ErrorStack &err) const {
  if (! UV390Codeplug::index(config, ctx, err))
    return false;

  // M17 contacts follow the DMR contacts. Broadcast contacts are not stored, a channel
  // without a contact transmits to everyone.
  unsigned int numDMR = 0;
  for (int i=0; i<config->contacts()->count(); i++)
    if (config->contacts()->contact(i)->is<DMRContact>())
      numDMR++;
  for (int i=0, m=0; i<config->contacts()->count(); i++) {
    Contact *contact = config->contacts()->contact(i);
    if (! contact->is<M17Contact>())
      continue;
    if (contact->as<M17Contact>()->isBroadcast())
      continue;
    ctx.add(contact->as<M17Contact>(), numDMR+m+1); m++;
  }

  // Re-index channels, M17 channels are kept at their position.
  ctx.remTable(&Channel::staticMetaObject);
  ctx.addTable(&Channel::staticMetaObject);
  for (int i=0, c=0; i<config->channelList()->count(); i++) {
    Channel *channel = config->channelList()->channel(i);
    if (channel->is<FMChannel>() || channel->is<DMRChannel>() || channel->is<M17Channel>()) {
      ctx.add(channel, c+1); c++;
    }
  }

  return true;
}


bool
OpenRTXUV390Codeplug::isM17Contact(unsigned int idx) const {
  const uint8_t *ptr = const_cast<OpenRTXUV390Codeplug *>(this)->data(ADDR_CONTACTS + idx*CONTACT_SIZE);
  // Byte 3, bits 0-4: call type; name must not be empty.
  uint16_t name0 = qFromLittleEndian<uint16_t>(ptr + 4);
  return (M17ContactType == (ptr[3] & 0x1f)) && (0x0000 != name0) && (0xffff != name0);
}

bool
OpenRTXUV390Codeplug::encodeContacts(const Flags &flags, Context &ctx, const ErrorStack &err) {
  Q_UNUSED(flags); Q_UNUSED(err)

  for (unsigned int i=0; i<NUM_CONTACTS; i++) {
    uint8_t *ptr = data(ADDR_CONTACTS + i*CONTACT_SIZE);
    ContactElement cont(ptr);
    cont.clear();
    if (! ctx.has<DigitalContact>(i+1))
      continue;

    DigitalContact *contact = ctx.get<DigitalContact>(i+1);
    if (contact->is<DMRContact>()) {
      cont.fromContactObj(contact->as<DMRContact>());
    } else if (contact->is<M17Contact>()) {
      // The name holds the M17 address, the call type marks an M17 contact.
      cont.setName(contact->as<M17Contact>()->call());
      cont.setDMRId(0);
      ptr[3] = (ptr[3] & 0xe0) | M17ContactType;
    }
  }

  return true;
}

bool
OpenRTXUV390Codeplug::createContacts(Context &ctx, const ErrorStack &err) {
  for (unsigned int i=0; i<NUM_CONTACTS; i++) {
    ContactElement cont(data(ADDR_CONTACTS + i*CONTACT_SIZE));
    if (isM17Contact(i)) {
      QString call = cont.name().trimmed();
      M17Contact *obj = new M17Contact(call, false, call);
      ctx.config()->contacts()->add(obj); ctx.add(obj, i+1);
      continue;
    }
    if (! cont.isValid())
      continue;
    if (DMRContact *obj = cont.toContactObj()) {
      ctx.config()->contacts()->add(obj); ctx.add(obj, i+1);
    } else {
      errMsg(err) << "Invalid contact at index " << i << ".";
      return false;
    }
  }
  return true;
}


bool
OpenRTXUV390Codeplug::isM17Channel(unsigned int idx) const {
  ChannelElement chan(const_cast<OpenRTXUV390Codeplug *>(this)->data(
                        Offset::channels()+idx*Offset::betweenChannels()));
  return chan.isValid() && (M17ChannelMode == chan.mode());
}

void
OpenRTXUV390Codeplug::encodeM17Channel(ChannelElement &el, const M17Channel *chan, Context &ctx) const {
  // Common settings: name, frequencies, TOT, scan list, power
  el.fromChannelObj(chan, ctx);

  el.setMode(ChannelElement::Mode(M17ChannelMode));
  el.setBandwidth(FMChannel::Bandwidth::Narrow);
  el.setColorCode(chan->accessNumber() & 0x0f);
  el.setGroupListIndex(0);
  el.setRXSignaling(SelectiveCall());
  el.setTXSignaling(SelectiveCall());
  if (chan->contact() && (! chan->contact()->isBroadcast()) && (0 < ctx.index(chan->contact())))
    el.setContactIndex(ctx.index(chan->contact()));
  else
    el.setContactIndex(0);
}

M17Channel *
OpenRTXUV390Codeplug::decodeM17Channel(const ChannelElement &el) const {
  M17Channel *ch = new M17Channel();
  ch->setName(el.name());
  ch->setRXFrequency(el.rxFrequency());
  ch->setTXFrequency(el.txFrequency());
  ch->setTimeout(el.txTimeOut());
  ch->setRXOnly(el.rxOnly());
  ch->setPower(el.power());
  ch->disableVOX();
  ch->setAccessNumber(el.colorCode());
  ch->setMode(M17Channel::Mode::Voice);
  ch->setEncryptionMode(M17Channel::EncryptionMode::None);
  return ch;
}

bool
OpenRTXUV390Codeplug::encodeChannels(const Flags &flags, Context &ctx, const ErrorStack &err) {
  Q_UNUSED(flags); Q_UNUSED(err)
  for (unsigned int i=0; i<Limit::channels(); i++) {
    ChannelElement chan(data(Offset::channels()+i*Offset::betweenChannels()));
    chan.clear();
    if (! ctx.has<Channel>(i+1))
      continue;
    Channel *obj = ctx.get<Channel>(i+1);
    if (obj->is<M17Channel>())
      encodeM17Channel(chan, obj->as<M17Channel>(), ctx);
    else
      chan.fromChannelObj(obj, ctx);
  }
  return true;
}

/** Returns true if the channel mode is one OpenRTX can use (FM, DMR, M17). Other modes, e.g. 0
 * (OPMODE_NONE in OpenRTX), are skipped with a warning instead of failing the whole read. */
static bool
isSupportedChannelMode(const TyTCodeplug::ChannelElement &chan) {
  unsigned int mode = chan.mode();
  return (TyTCodeplug::ChannelElement::MODE_ANALOG == mode)
      || (TyTCodeplug::ChannelElement::MODE_DIGITAL == mode)
      || (OpenRTXUV390Codeplug::M17ChannelMode == mode);
}

bool
OpenRTXUV390Codeplug::createChannels(Context &ctx, const ErrorStack &err) {
  for (unsigned int i=0; i<Limit::channels(); i++) {
    ChannelElement chan(data(Offset::channels()+i*Offset::betweenChannels()));
    if (! chan.isValid())
      continue;
    if (! isSupportedChannelMode(chan)) {
      logWarn() << "Skip channel '" << chan.name() << "' at index " << i
                << ": unsupported channel mode " << (unsigned int)chan.mode() << ".";
      continue;
    }
    Channel *obj = nullptr;
    if (M17ChannelMode == chan.mode())
      obj = decodeM17Channel(chan);
    else
      obj = chan.toChannelObj(err);
    if (nullptr == obj) {
      errMsg(err) << "Invalid channel at index  " << i << ".";
      return false;
    }
    ctx.config()->channelList()->add(obj); ctx.add(obj, i+1);
  }
  return true;
}

bool
OpenRTXUV390Codeplug::linkChannels(Context &ctx, const ErrorStack &err) {
  for (unsigned int i=0; i<Limit::channels(); i++) {
    ChannelElement chan(data(Offset::channels()+i*Offset::betweenChannels()));
    if ((! chan.isValid()) || (! isSupportedChannelMode(chan)))
      continue;

    if (M17ChannelMode != chan.mode()) {
      // Old TyT codeplugs left in flash often carry stale references (e.g. encryption keys,
      // which OpenRTX does not use at all). The element links scan list, contact, group list and
      // GPS system before it checks the key, so a failure here only drops the broken reference.
      ErrorStack linkErr;
      if (! chan.linkChannelObj(ctx.get<Channel>(i+1), ctx, linkErr)) {
        logWarn() << "Channel '" << chan.name() << "' at index " << i
                  << ": ignored invalid reference: " << linkErr.format(" ");
      }
      continue;
    }

    M17Channel *m17 = ctx.get<Channel>(i+1)->as<M17Channel>();
    if (nullptr == m17) {
      errMsg(err) << "Cannot link M17 channel at index " << i << ": Not an M17 channel.";
      return false;
    }
    if (chan.scanListIndex() && ctx.has<ScanList>(chan.scanListIndex()))
      m17->setScanList(ctx.get<ScanList>(chan.scanListIndex()));
    if (chan.contactIndex() && ctx.has<M17Contact>(chan.contactIndex()))
      m17->setContact(ctx.get<M17Contact>(chan.contactIndex()));
  }
  return true;
}


/* Scan list layout of the MD-UV3x0 codeplug (see uv390_codeplug.cc). */
#define OPENRTX_UV390_NUM_SCANLISTS   250
#define OPENRTX_UV390_ADDR_SCANLISTS  0x018860
#define OPENRTX_UV390_SCANLIST_SIZE   0x000068

static Channel *
scanListChannelRef(unsigned int idx, Codeplug::Context &ctx, const QString &listName, const char *what) {
  if (0 == idx)
    return SelectedChannel::get();
  if (0xffff == idx)
    return nullptr;
  if (ctx.has<Channel>(idx))
    return ctx.get<Channel>(idx);
  logWarn() << "Scan list '" << listName << "': ignored invalid " << what
            << " channel index " << idx << ".";
  return nullptr;
}

bool
OpenRTXUV390Codeplug::linkScanLists(Context &ctx, const ErrorStack &err) {
  Q_UNUSED(err)
  // Same as UV390Codeplug::linkScanLists, but references to unknown channels (e.g. channels
  // skipped because of an unsupported mode) are dropped with a warning instead of failing.
  for (int i=0; i<OPENRTX_UV390_NUM_SCANLISTS; i++) {
    ScanListElement scan(data(OPENRTX_UV390_ADDR_SCANLISTS + i*OPENRTX_UV390_SCANLIST_SIZE));
    if ((! scan.isValid()) || (! ctx.has<ScanList>(i+1)))
      continue;
    ScanList *lst = ctx.get<ScanList>(i+1);
    lst->setPrimaryChannel(scanListChannelRef(scan.priorityChannel1Index(), ctx, scan.name(), "priority"));
    lst->setSecondaryChannel(scanListChannelRef(scan.priorityChannel2Index(), ctx, scan.name(), "secondary priority"));
    lst->setRevertChannel(scanListChannelRef(scan.txChannelIndex(), ctx, scan.name(), "transmit"));
    for (int j=0; ((j<31) && scan.memberIndex(j)); j++) {
      if (! ctx.has<Channel>(scan.memberIndex(j))) {
        logWarn() << "Scan list '" << scan.name() << "': ignored invalid member channel index "
                  << scan.memberIndex(j) << ".";
        continue;
      }
      lst->addChannel(ctx.get<Channel>(scan.memberIndex(j)));
    }
  }
  return true;
}
