#include "openrtx_uv390_test.hh"
#include "config.hh"
#include "contact.hh"
#include "channel.hh"
#include "openrtx_uv390_codeplug.hh"
#include "md390_codeplug.hh"
#include "errorstack.hh"
#include "openrtx_rtxc.hh"
#include "openrtx_devmem.hh"
#include "openrtx_lastheard.hh"
#include "openrtx_cleanup.hh"
#include "openrtx_restore.hh"
#include "openrtx_uv390.hh"
#include <QSettings>
#include <QTemporaryDir>
#include "openrtx_xmodem.hh"
#include "tyt_firmware_flasher.hh"
#include <QtEndian>
#include <QTimeZone>
#include "zone.hh"
#include "uv390_limits.hh"
#include <QFile>
#include <QTest>

OpenRTXUV390Test::OpenRTXUV390Test(QObject *parent)
  : UnitTestBase(parent)
{
  // pass...
}

void
OpenRTXUV390Test::testBasicConfigEncoding() {
  ErrorStack err;
  OpenRTXUV390Codeplug codeplug;
  codeplug.clear();
  if (! codeplug.encode(&_basicConfig, Codeplug::Flags(), err)) {
    QFAIL(QString("Cannot encode codeplug for OpenRTX MD-UV390: %1")
          .arg(err.format()).toStdString().c_str());
  }

  Config config;
  if (! codeplug.decode(&config, err)) {
    QFAIL(QString("Cannot decode codeplug for OpenRTX MD-UV390: %1")
          .arg(err.format()).toStdString().c_str());
  }
}

void
OpenRTXUV390Test::testM17RoundTrip() {
  ErrorStack err;
  Config original;
  if (! original.readYAML(":/data/openrtx_uv390_m17.yaml", err)) {
    QFAIL(QString("Cannot read config: %1").arg(err.format()).toStdString().c_str());
  }

  OpenRTXUV390Codeplug codeplug;
  Config *intermediate = codeplug.preprocess(&original, err);
  QVERIFY(nullptr != intermediate);
  if (! codeplug.encode(intermediate, Codeplug::Flags(), err)) {
    QFAIL(QString("Cannot encode codeplug: %1").arg(err.format()).toStdString().c_str());
  }
  delete intermediate;

  // Binary layout as read by OpenRTX: M17 contacts after DMR contacts, type 0x10
  QVERIFY(codeplug.isM17Contact(1));
  QVERIFY(codeplug.isM17Channel(1));
  QVERIFY(! codeplug.isM17Contact(0));
  QVERIFY(! codeplug.isM17Channel(0));

  Config config;
  if (! codeplug.decode(&config, err)) {
    QFAIL(QString("Cannot decode codeplug: %1").arg(err.format()).toStdString().c_str());
  }

  QCOMPARE(config.contacts()->count(), 4);
  QVERIFY(config.contacts()->contact(0)->is<DMRContact>());
  QVERIFY(config.contacts()->contact(1)->is<M17Contact>());
  // Inner space of the reflector module is kept, lower case is normalized
  QCOMPARE(config.contacts()->contact(1)->as<M17Contact>()->call(), QString("M17-DEU B"));
  QCOMPARE(config.contacts()->contact(2)->as<M17Contact>()->call(), QString("M17-M17 C"));
  QCOMPARE(config.contacts()->contact(3)->as<M17Contact>()->call(), QString("UNLINK"));

  QCOMPARE(config.channelList()->count(), 3);
  QVERIFY(config.channelList()->channel(0)->is<FMChannel>());
  QVERIFY(config.channelList()->channel(2)->is<DMRChannel>());
  QVERIFY(config.channelList()->channel(1)->is<M17Channel>());
  M17Channel *m17 = config.channelList()->channel(1)->as<M17Channel>();
  QCOMPARE(m17->name(), QString("Hotspot M17"));
  QCOMPARE(m17->rxFrequency(), Frequency::fromMHz(430.375));
  QCOMPARE(m17->accessNumber(), 5U);
  QVERIFY(nullptr != m17->contact());
  QCOMPARE(m17->contact()->call(), QString("M17-DEU B"));
}

void
OpenRTXUV390Test::testSkipUnsupportedChannelMode() {
  ErrorStack err;
  Config original;
  if (! original.readYAML(":/data/openrtx_uv390_m17.yaml", err)) {
    QFAIL(QString("Cannot read config: %1").arg(err.format()).toStdString().c_str());
  }
  OpenRTXUV390Codeplug codeplug;
  Config *intermediate = codeplug.preprocess(&original, err);
  QVERIFY(nullptr != intermediate);
  QVERIFY(codeplug.encode(intermediate, Codeplug::Flags(), err));
  delete intermediate;

  // Set the mode of the third channel to 0 (OPMODE_NONE in OpenRTX), as found on a real radio.
  DFUFile::Element &el = codeplug.image(0).element(1);
  QCOMPARE(el.address(), 0x110000U);
  uint8_t *ch = (uint8_t *)el.data().data() + 2*0x40;
  ch[0] &= ~0x03;

  Config config;
  if (! codeplug.decode(&config, err)) {
    QFAIL(QString("Cannot decode codeplug: %1").arg(err.format()).toStdString().c_str());
  }
  QCOMPARE(config.channelList()->count(), 2);
  QVERIFY(config.channelList()->channel(0)->is<FMChannel>());
  QVERIFY(config.channelList()->channel(1)->is<M17Channel>());
}

void
OpenRTXUV390Test::testIgnoreStaleReferences() {
  ErrorStack err;
  Config original;
  if (! original.readYAML(":/data/openrtx_uv390_m17.yaml", err)) {
    QFAIL(QString("Cannot read config: %1").arg(err.format()).toStdString().c_str());
  }
  OpenRTXUV390Codeplug codeplug;
  Config *intermediate = codeplug.preprocess(&original, err);
  QVERIFY(nullptr != intermediate);
  QVERIFY(codeplug.encode(intermediate, Codeplug::Flags(), err));
  delete intermediate;

  // Leftovers from an old TyT codeplug, as found on a real radio: the DMR channel refers to a
  // basic encryption key that does not exist, and a scan list refers to an unknown channel.
  DFUFile::Element &chEl = codeplug.image(0).element(1);
  QCOMPARE(chEl.address(), 0x110000U);
  TyTCodeplug::ChannelElement dmr((uint8_t *)chEl.data().data() + 2*0x40);
  QCOMPARE(dmr.mode(), (unsigned int)TyTCodeplug::ChannelElement::MODE_DIGITAL);
  dmr.setPrivacyType(TyTCodeplug::ChannelElement::PRIV_BASIC);
  dmr.setPrivacyIndex(0);

  DFUFile::Element &mainEl = codeplug.image(0).element(0);
  QCOMPARE(mainEl.address(), 0x2000U);
  TyTCodeplug::ScanListElement scan((uint8_t *)mainEl.data().data() + (0x018860 - 0x2000));
  scan.clear();
  scan.setName("Old scan");
  scan.setPriorityChannel1Index(0xffff);
  scan.setPriorityChannel2Index(0xffff);
  scan.setTXChannelIndex(0xffff);
  scan.setMemberIndex(0, 1);
  scan.setMemberIndex(1, 77);

  Config config;
  if (! codeplug.decode(&config, err)) {
    QFAIL(QString("Cannot decode codeplug: %1").arg(err.format()).toStdString().c_str());
  }
  QCOMPARE(config.channelList()->count(), 3);
  DMRChannel *dc = config.channelList()->channel(2)->as<DMRChannel>();
  QVERIFY(nullptr != dc);
  QVERIFY(nullptr != dc->contact());
  QCOMPARE(config.scanlists()->count(), 1);
  QCOMPARE(config.scanlists()->scanlist(0)->count(), 1);
}

void
OpenRTXUV390Test::testRTXCRoundTrip() {
  ErrorStack err;
  Config original;
  if (! original.readYAML(":/data/openrtx_uv390_m17.yaml", err)) {
    QFAIL(QString("Cannot read config: %1").arg(err.format()).toStdString().c_str());
  }
  FMChannel *fmOrig = original.channelList()->channel(0)->as<FMChannel>();
  fmOrig->setRXTone(SelectiveCall(88.5));
  fmOrig->setTXTone(SelectiveCall(123.0));
  fmOrig->setBandwidth(FMChannel::Bandwidth::Wide);
  original.channelList()->channel(1)->as<M17Channel>()->setMetaText("DB2OE Nordhessen");
  original.channelList()->channel(1)->setPowerMilliwatts(200);

  OpenRTXUV390Codeplug codeplug;
  codeplug.setRTXC(true);
  Config *intermediate = codeplug.preprocess(&original, err);
  QVERIFY(nullptr != intermediate);
  if (! codeplug.encode(intermediate, Codeplug::Flags(), err)) {
    QFAIL(QString("Cannot encode codeplug: %1").arg(err.format()).toStdString().c_str());
  }
  delete intermediate;
  QVERIFY(codeplug.hasRTXC());

  // Optionally keep the image for a check with the firmware reader
  if (qEnvironmentVariableIsSet("RTXC_DUMP")) {
    QFile f(qEnvironmentVariable("RTXC_DUMP"));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(codeplug.image(0).element(1).data());
  }

  Config config;
  if (! codeplug.decode(&config, err)) {
    QFAIL(QString("Cannot decode codeplug: %1").arg(err.format()).toStdString().c_str());
  }

  // Broadcast-free M17 contacts keep their order, the name of an M17 contact is its address
  QCOMPARE(config.contacts()->count(), 4);
  QVERIFY(config.contacts()->contact(0)->is<DMRContact>());
  QCOMPARE(config.contacts()->contact(0)->as<DMRContact>()->number(), 262U);
  QCOMPARE(config.contacts()->contact(1)->as<M17Contact>()->call(), QString("M17-DEU B"));
  QCOMPARE(config.contacts()->contact(2)->as<M17Contact>()->call(), QString("M17-M17 C"));
  QCOMPARE(config.contacts()->contact(3)->as<M17Contact>()->call(), QString("UNLINK"));

  QCOMPARE(config.channelList()->count(), 3);
  FMChannel *fm = config.channelList()->channel(0)->as<FMChannel>();
  QVERIFY(nullptr != fm);
  QCOMPARE(fm->name(), QString("FM Test"));
  QCOMPARE(fm->rxFrequency(), Frequency::fromMHz(145.5));
  QCOMPARE(fm->power(), Channel::Power::High);
  QCOMPARE(fm->bandwidth(), FMChannel::Bandwidth::Wide);
  QCOMPARE(fm->rxTone(), SelectiveCall(88.5));
  QCOMPARE(fm->txTone(), SelectiveCall(123.0));

  M17Channel *m17 = config.channelList()->channel(1)->as<M17Channel>();
  QVERIFY(nullptr != m17);
  QCOMPARE(m17->accessNumber(), 5U);
  QCOMPARE(m17->power(), Channel::Power::Min);
  QCOMPARE(m17->powerMilliwatts(), 200U);
  QCOMPARE(fm->effectiveMilliwatts(Channel::Power::Low), 5000U);
  QCOMPARE(Channel::formatMilliwatts(200), QString("0.2W"));
  QCOMPARE(Channel::formatMilliwatts(2500), QString("2.5W"));
  QCOMPARE(Channel::formatMilliwatts(5000), QString("5W"));
  QVERIFY(nullptr != m17->contact());
  QCOMPARE(m17->contact()->call(), QString("M17-DEU B"));
  QCOMPARE(m17->metaText(), QString("DB2OE Nordhessen"));

  // Meta text: printable ASCII only, at most 52 characters.
  M17Channel probe;
  probe.setMetaText(QString("abc\tdef") + QString(60, 'x'));
  QCOMPARE(probe.metaText().size(), M17Channel::MetaTextMaxLength);
  QVERIFY(probe.metaText().startsWith("abcdef"));

  DMRChannel *dmr = config.channelList()->channel(2)->as<DMRChannel>();
  QVERIFY(nullptr != dmr);
  QCOMPARE(dmr->txFrequency(), Frequency::fromMHz(431.9625));
  QCOMPARE(dmr->colorCode(), 1U);
  QCOMPARE(dmr->timeSlot(), DMRChannel::TimeSlot::TS1);
  QVERIFY(nullptr != dmr->contact());

  QCOMPARE(config.zones()->count(), 1);
  QCOMPARE(config.zones()->zone(0)->name(), QString("Zone 1"));
  QCOMPARE(config.zones()->zone(0)->A()->count(), 3);
  QCOMPARE(config.zones()->zone(0)->A()->get(1)->as<Channel>(), (Channel *)m17);
}

void
OpenRTXUV390Test::testMD3x0Codeplug() {
  ErrorStack err;
  Config original;
  QVERIFY(original.readYAML(":/data/openrtx_uv390_m17.yaml", err));

  // Firmware without RTXC: the TyT layout of the MD-UV390 must never get onto an MD-380.
  OpenRTXUV390Codeplug codeplug;
  codeplug.setMD3x0(true);
  codeplug.setRTXC(false);
  ErrorStack refused;
  QVERIFY(! codeplug.encode(&original, Codeplug::Flags(), refused));
  QVERIFY(! refused.isEmpty());

  // The channels set with the TyT software are read in the layout of the MD-380/390.
  Config tytConfig;
  auto channel = new FMChannel();
  channel->setName("MD380 FM");
  channel->setRXFrequency(Frequency::fromMHz(438.45));
  channel->setTXFrequency(Frequency::fromMHz(430.85));
  tytConfig.channelList()->add(channel);
  auto id = new DMRRadioID("DB2OE", 2621234);
  tytConfig.radioIDs()->add(id);
  tytConfig.settings()->setDefaultId(id);
  MD390Codeplug tyt;
  tyt.clear();
  QVERIFY2(tyt.encode(&tytConfig, Codeplug::Flags(), err), err.format().toLocal8Bit().constData());
  for (int i=0; i<codeplug.image(0).numElements(); i++)
    codeplug.image(0).element(i).data().fill(char(0xff));
  const DFUFile::Element &area = tyt.image(0).element(0);
  memcpy(codeplug.data(area.address()), area.data().constData(), area.data().size());
  Config decoded;
  QVERIFY2(codeplug.decode(&decoded, err), err.format().toLocal8Bit().constData());
  QCOMPARE(decoded.channelList()->count(), 1);
  QCOMPARE(decoded.channelList()->channel(0)->name(), QString("MD380 FM"));
  QCOMPARE(decoded.channelList()->channel(0)->rxFrequency(), Frequency::fromMHz(438.45));

  // Firmware with RTXC: the native codeplug leaves the TyT area alone and is read back.
  codeplug.setRTXC(true);
  QByteArray before = codeplug.image(0).element(0).data();
  Config *intermediate = codeplug.preprocess(&original, err);
  QVERIFY(nullptr != intermediate);
  QVERIFY2(codeplug.encode(intermediate, Codeplug::Flags(), err),
           err.format().toLocal8Bit().constData());
  delete intermediate;
  QVERIFY(codeplug.hasRTXC());
  QVERIFY(before == codeplug.image(0).element(0).data());
  Config native;
  QVERIFY2(codeplug.decode(&native, err), err.format().toLocal8Bit().constData());
  QCOMPARE(native.channelList()->count(), 3);

  // Clean-up: removes the TyT codeplug of the MD-380 completely, the native one stays.
  QByteArray flash(0x1000000, char(0xff));
  for (int i=0; i<codeplug.image(0).numElements(); i++) {
    const DFUFile::Element &e = codeplug.image(0).element(i);
    memcpy(flash.data()+e.address(), e.data().constData(), e.data().size());
  }
  flash[0xffb000] = 0x66;
  OpenRTXCleanup cleanup;
  QVERIFY2(cleanup.plan(flash, err), err.format().toLocal8Bit().constData());
  QByteArray cleaned = flash;
  cleanup.apply(cleaned);
  QCOMPARE(cleaned.mid(0x2000, 0x3e000), QByteArray(0x3e000, char(0xff)));
  const uint32_t tail = cleanup.codeplugEnd();
  QCOMPARE(cleaned.mid(0x110000, tail-0x110000), flash.mid(0x110000, tail-0x110000));
  QCOMPARE(uint8_t(cleaned.at(0xffb000)), uint8_t(0x66));
}

void
OpenRTXUV390Test::testRTXCInvalidFallsBackToTyT() {
  ErrorStack err;
  Config original;
  QVERIFY(original.readYAML(":/data/openrtx_uv390_m17.yaml", err));
  OpenRTXUV390Codeplug codeplug;
  codeplug.setRTXC(true);
  Config *intermediate = codeplug.preprocess(&original, err);
  QVERIFY(codeplug.encode(intermediate, Codeplug::Flags(), err));
  delete intermediate;
  QVERIFY(codeplug.hasRTXC());

  // A single flipped bit invalidates the CRC, the firmware then reads the TyT codeplug.
  uint8_t *data = (uint8_t *)codeplug.image(0).element(1).data().data();
  data[OpenRTXRTXC::ContainerHeaderSize + 100] ^= 0x01;
  QVERIFY(! codeplug.hasRTXC());

  // M17 address encoding
  uint8_t addr[6];
  QVERIFY(OpenRTXRTXC::encodeM17Address("DB2OE", addr));
  QCOMPARE(OpenRTXRTXC::decodeM17Address(addr), QString("DB2OE"));
  QVERIFY(OpenRTXRTXC::encodeM17Address("M17-DEU B", addr));
  QCOMPARE(OpenRTXRTXC::decodeM17Address(addr), QString("M17-DEU B"));
  QVERIFY(! OpenRTXRTXC::encodeM17Address("TOOLONGCALL", addr));
}

void
OpenRTXUV390Test::testLegacyCleanupPlan() {
  ErrorStack err;
  QByteArray flash(0x1000000, char(0xff));

  // Without an RTXC codeplug, nothing is planned.
  OpenRTXCleanup cleanup;
  QVERIFY(! cleanup.plan(flash));

  // RTXC codeplug at 0x110000
  Config config;
  QVERIFY(config.readYAML(":/data/openrtx_uv390_m17.yaml", err));
  QByteArray container;
  QVERIFY(OpenRTXRTXC::encode(&config, container, OpenRTXRTXC::FlashSize, err));
  memcpy(flash.data()+0x110000, container.constData(), container.size());
  uint32_t rtxcLen = OpenRTXRTXC::ContainerHeaderSize + qFromLittleEndian<quint32>(container.constData()+8);

  // Leftovers: TyT settings, a TyT channel far behind the RTXC codeplug, two DB pieces, plus data
  // that must never be touched (start of flash, OpenRTX settings).
  flash[0x2000+0x40] = 0x12;
  flash[0x150000] = 0x34;
  flash[0x200000] = 0x01; flash[0x2abcde] = 0x02;
  flash[0x0100] = 0x55;
  flash[0xffb000] = 0x66;
  flash[0xfa0000] = 0x77; flash[0xfaffff] = 0x78;   // device memory

  // A flash of 8 MB shows its content twice: no plan.
  QVERIFY(! OpenRTXCleanup().plan(flash.left(0x800000) + flash.left(0x800000)));

  QVERIFY(cleanup.plan(flash, err));
  QCOMPARE(cleanup.ranges().size(), 4);
  QCOMPARE(cleanup.ranges().at(0), OpenRTXCleanup::Range(0x2000, 0xe000));
  QCOMPARE(cleanup.ranges().at(1), OpenRTXCleanup::Range(0x150000, 0x10000));
  QCOMPARE(cleanup.ranges().at(2), OpenRTXCleanup::Range(0x200000, 0x10000));
  QCOMPARE(cleanup.ranges().at(3), OpenRTXCleanup::Range(0x2a0000, 0x10000));

  QByteArray after = flash;
  cleanup.apply(after);

  // Checks around the write: the start of the flash, read again, must be the image the plan was
  // made from; afterwards the codeplug must be unchanged and the planned ranges erased.
  uint32_t keep = cleanup.codeplugEnd();
  QVERIFY((keep >= 0x110000 + rtxcLen) && (keep < 0x150000) && (0 == (keep % 0x1000)));
  QVERIFY(cleanup.matchesBefore(flash, flash.left(keep)));
  QVERIFY(! cleanup.matchesBefore(flash, flash.left(keep-1)));
  QByteArray other = flash.left(keep);
  other[0x110000 + 40] = char(other.at(0x110000 + 40) ^ 0x01);     // another codeplug
  QVERIFY(! cleanup.matchesBefore(flash, other));
  QVERIFY(cleanup.matchesAfter(flash, after.left(keep)));
  QVERIFY(! cleanup.matchesAfter(flash, flash.left(keep)));          // nothing erased
  QVERIFY(! cleanup.matchesAfter(flash, other));                     // codeplug damaged
  QVERIFY(! OpenRTXCleanup().matchesBefore(flash, flash));           // no plan
  // A sector that keeps its content after the erase (seen at 0x2F000 on an MD-UV380): accepted
  // and reported when asked for, never anything else.
  QList<uint32_t> unerased;
  QVERIFY(cleanup.matchesAfter(flash, after.left(keep), &unerased));
  QVERIFY(unerased.isEmpty());
  QByteArray stuck = after.left(keep);
  memcpy(stuck.data()+0x2000, flash.constData()+0x2000, 0x1000);    // first sector kept
  QVERIFY(! cleanup.matchesAfter(flash, stuck));
  QVERIFY(cleanup.matchesAfter(flash, stuck, &unerased));
  QCOMPARE(unerased, QList<uint32_t>({0x2000}));
  stuck[0x2041] = 0x99;                                               // neither erased nor kept
  QVERIFY(! cleanup.matchesAfter(flash, stuck, &unerased));
  QByteArray damaged = after.left(keep);
  damaged[0x110000 + 40] = char(damaged.at(0x110000 + 40) ^ 0x01);
  QVERIFY(! cleanup.matchesAfter(flash, damaged, &unerased));        // codeplug changed
  // The next plan leaves a known stuck sector alone.
  QByteArray leftover = flash;
  cleanup.apply(leftover);
  leftover[0x2040] = 0x12;                                            // what the flash kept
  OpenRTXCleanup again;
  QVERIFY(again.plan(leftover, err));
  QCOMPARE(again.ranges().size(), 1);
  QVERIFY(again.plan(leftover, QList<uint32_t>({0x2000}), err));
  QVERIFY(again.ranges().isEmpty());
  // RTXC kept, untouched areas kept, leftovers gone
  QCOMPARE(after.mid(0x110000, rtxcLen), flash.mid(0x110000, rtxcLen));
  QCOMPARE(uint8_t(after.at(0x0100)), uint8_t(0x55));
  QCOMPARE(uint8_t(after.at(0xffb000)), uint8_t(0x66));
  QCOMPARE(uint8_t(after.at(0xfa0000)), uint8_t(0x77));
  QCOMPARE(uint8_t(after.at(0xfaffff)), uint8_t(0x78));
  foreach (const OpenRTXCleanup::Range &r, cleanup.ranges())
    QVERIFY((r.first + r.second) <= OpenRTXCleanup::DeviceMemoryStart);
  QCOMPARE(uint8_t(after.at(0x2040)), uint8_t(0xff));
  QCOMPARE(uint8_t(after.at(0x150000)), uint8_t(0xff));
  QCOMPARE(uint8_t(after.at(0x2abcde)), uint8_t(0xff));
  foreach (const OpenRTXCleanup::Range &r, cleanup.ranges()) {
    QCOMPARE(r.first % 0x1000, 0u);
    QCOMPARE(r.second % 0x1000, 0u);
  }

  // A second plan on the cleaned image is empty.
  QVERIFY(cleanup.plan(after, err));
  QCOMPARE(cleanup.ranges().size(), 0);

  // Many scattered pieces are joined to at most 64 ranges.
  QByteArray scattered = flash;
  for (uint32_t a=0x200000; a<0xfa0000; a+=0x20000)
    scattered[a] = 0x00;
  QVERIFY(cleanup.plan(scattered, err));
  QVERIFY(cleanup.ranges().size() <= OpenRTXCleanup::MaxRanges);
  QByteArray cleaned = scattered;
  cleanup.apply(cleaned);
  for (uint32_t a=0x200000; a<0xfa0000; a+=0x20000)
    QCOMPARE(uint8_t(cleaned.at(a)), uint8_t(0xff));
  QCOMPARE(uint8_t(cleaned.at(0xfa0000)), uint8_t(0x77));
  foreach (const OpenRTXCleanup::Range &r, cleanup.ranges())
    QVERIFY((r.first + r.second) <= OpenRTXCleanup::DeviceMemoryStart);
}

void
OpenRTXUV390Test::testRestorePlan() {
  ErrorStack err;
  const QByteArray regs(768, 0x42);
  QByteArray backup(OpenRTXRestore::FlashSize, char(0xff));
  // More than 64 separate pieces in the database, one in each other area, and data outside the
  // areas that must never be written.
  for (int i=0; i<200; i++)
    backup[0x200000 + i*0x3000] = char(i);
  backup[0x003000] = 0x01; backup[0x03ffff] = 0x02; backup[0x110000] = 0x03;
  backup[0xfa0000] = 0x04;
  backup[0x000100] = 0x05; backup[0x0f0000] = 0x06; backup[0x1b0000] = 0x07;
  backup[0xffb000] = 0x08;
  QByteArray radio(OpenRTXRestore::FlashSize, char(0xff));

  // File round trip, damaged files are refused
  QTemporaryDir dir;
  const QString name = dir.filePath("device.ortxdev");
  {
    const QVariant old = QSettings().value(OpenRTXUV390::backupDirectoryKey());
    QSettings().setValue(OpenRTXUV390::backupDirectoryKey(), dir.path());
    const QString written = OpenRTXUV390::saveDeviceBackup(regs, backup);
    QSettings().setValue(OpenRTXUV390::backupDirectoryKey(), old);
    QVERIFY(! written.isEmpty());
    QVERIFY(QFile::rename(written, name));
  }
  QByteArray fileRegs, fileFlash;
  QVERIFY2(OpenRTXRestore::readBackup(name, fileRegs, fileFlash, err),
           err.format().toLocal8Bit().constData());
  QVERIFY((regs == fileRegs) && (backup == fileFlash));
  QVERIFY(QFile::resize(name, 5000000));
  QVERIFY(! OpenRTXRestore::readBackup(name, fileRegs, fileFlash));

  // Only for the radio the backup was read from
  OpenRTXRestore plan;
  QByteArray otherRegs = regs; otherRegs[10] = 0x43;
  QVERIFY(! plan.plan(regs, backup, otherRegs, radio));
  QVERIFY(! plan.plan(QByteArray(), backup, QByteArray(), radio));
  QVERIFY(plan.plan(regs, backup, regs, radio, err));
  QCOMPARE(plan.areas().size(), 4);

  const QList<OpenRTXRestore::Range> ranges = plan.ranges({0, 1, 2, 3});
  QCOMPARE(ranges.size(), OpenRTXRestore::MaxRanges);
  QByteArray after = radio;
  foreach (const OpenRTXRestore::Range &r, ranges) {
    QVERIFY(OpenRTXXModemInterface::isWritableArea(r.first, r.second));
    memcpy(after.data()+r.first, backup.constData()+r.first, r.second);
  }
  for (int a: {0x003000, 0x03ffff, 0x110000, 0x200000, 0x200000 + 199*0x3000, 0xfa0000})
    QCOMPARE(after.at(a), backup.at(a));
  for (int a: {0x000100, 0x0f0000, 0x1b0000, 0xffb000})
    QCOMPARE(uint8_t(after.at(a)), uint8_t(0xff));
  QList<uint32_t> unchanged;
  QVERIFY(plan.matchesAfter(ranges, after, unchanged));
  QVERIFY(unchanged.isEmpty());

  // One area only
  QCOMPARE(plan.ranges({1}), QList<OpenRTXRestore::Range>({{0x110000, 0x1000}}));
  QVERIFY(plan.ranges({}).isEmpty());

  // A sector that kept its content is reported, any other difference fails
  QByteArray stuck = after;
  memcpy(stuck.data()+0x110000, radio.constData()+0x110000, 0x1000);
  QVERIFY(plan.matchesAfter(ranges, stuck, unchanged));
  QCOMPARE(unchanged, QList<uint32_t>({0x110000}));
  stuck[0x110005] = 0x55;
  QVERIFY(! plan.matchesAfter(ranges, stuck, unchanged));
  QVERIFY(! plan.matchesAfter(ranges, after.left(0x200000), unchanged));

  // Same content: nothing to write
  QVERIFY(plan.plan(regs, backup, regs, backup, err));
  QVERIFY(plan.ranges({0, 1, 2, 3}).isEmpty());
}

void
OpenRTXUV390Test::testRadioCompatibility() {
  typedef OpenRTXXModemInterface::Compatibility C;
  QCOMPARE(OpenRTXXModemInterface::compatibility(""), C::NoAnswer);
  QCOMPARE(OpenRTXXModemInterface::compatibility("OpenRTX MD-UV3x0 c0a9c3ef ORTXSEG1 FULL WL RTXC FW SET"),
           C::Supported);
  QCOMPARE(OpenRTXXModemInterface::compatibility("OpenRTX MD-UV3x0 abc ORTXSEG1"), C::FirmwareTooOld);
  QCOMPARE(OpenRTXXModemInterface::compatibility("OpenRTX MD-UV3x0 abc"), C::FirmwareTooOld);
  // DM-1701: same flash map, supported (untested on hardware)
  QCOMPARE(OpenRTXXModemInterface::compatibility("OpenRTX DM-1701 abc ORTXSEG1 FULL WL"), C::Supported);
  QCOMPARE(OpenRTXXModemInterface::compatibility("OpenRTX DM-1701 abc ORTXSEG1 SET RANGE"), C::FirmwareTooOld);
  QCOMPARE(OpenRTXXModemInterface::compatibility("OpenRTX MD-3x0 abc ORTXSEG1 FULL WL"), C::Supported);
  QCOMPARE(OpenRTXXModemInterface::compatibility("OpenRTX MD-9600 abc ORTXSEG1 FULL WL"), C::OtherDevice);
  QVERIFY(! OpenRTXXModemInterface::isUntestedPlatform("MD-UV3x0"));
  QVERIFY(OpenRTXXModemInterface::isUntestedPlatform("MD-3x0"));
  QVERIFY(OpenRTXXModemInterface::isUntestedPlatform("DM-1701"));
  QCOMPARE(OpenRTXXModemInterface::compatibility("MMDVM 20240101"), C::OtherDevice);

  QVERIFY(TyTFirmwareFlasher::isSupportedModel("MD-UV380"));
  QVERIFY(TyTFirmwareFlasher::isSupportedModel("MD-UV390"));
  QVERIFY(TyTFirmwareFlasher::isSupportedModel("DM-1701"));
  QVERIFY(TyTFirmwareFlasher::isSupportedModel("DR780"));   // MD-380, RT3
  QVERIFY(TyTFirmwareFlasher::isSupportedModel("MD390"));
  QVERIFY(! TyTFirmwareFlasher::isSupportedModel("MD9600"));
  QVERIFY(! TyTFirmwareFlasher::isSupportedModel(""));
}

void
OpenRTXUV390Test::testWritableAreas() {
  QVERIFY(OpenRTXXModemInterface::isWritableArea(0x110000, 0x90000));
  QVERIFY(OpenRTXXModemInterface::isWritableArea(0x2000, 0x3E000));
  QVERIFY(OpenRTXXModemInterface::isWritableArea(0x200000, 0xDA0000));
  QVERIFY(! OpenRTXXModemInterface::isWritableArea(0x0, 0x1000));          // TyT header
  QVERIFY(! OpenRTXXModemInterface::isWritableArea(0x3F000, 0x2000));      // crosses 0x40000
  QVERIFY(! OpenRTXXModemInterface::isWritableArea(0x19F000, 0x2000));     // crosses 0x1A0000
  QVERIFY(OpenRTXXModemInterface::isWritableArea(0xFA0000, 0x3000));       // device memory
  QVERIFY(! OpenRTXXModemInterface::isWritableArea(0xF9F000, 0x2000));     // crosses 0xFA0000
  QVERIFY(! OpenRTXXModemInterface::isWritableArea(0xFAF000, 0x2000));     // crosses 0xFB0000
  QVERIFY(! OpenRTXXModemInterface::isWritableArea(0xFFB000, 0x1000));     // settings
  QVERIFY(! OpenRTXXModemInterface::isWritableArea(0x110000, 0));
}

void
OpenRTXUV390Test::testDeviceMemory() {
  // Layout and CRC as in the firmware (core/devmem.c, core/crc.c)
  QCOMPARE(OpenRTXDeviceMemory::SlotsPerSector, 25U);
  QCOMPARE(OpenRTXDeviceMemory::slotAddress(0), 0xFA0000U);
  QCOMPARE(OpenRTXDeviceMemory::slotAddress(1), 0xFA0000U + 162);
  QCOMPARE(OpenRTXDeviceMemory::slotAddress(25), 0xFA1000U);
  QCOMPARE(OpenRTXDeviceMemory::slotAddress(63), 0xFA2000U + 13*162);
  QCOMPARE(OpenRTXDeviceMemory::crc((const uint8_t *)"123456789", 9), uint16_t(0x31C3));

  ErrorStack err;
  Config original;
  QVERIFY(original.readYAML(":/data/openrtx_uv390_m17.yaml", err));
  // One channel only saved on the radio, one codeplug channel also saved there
  FMChannel *saved = new FMChannel();
  saved->setName("Saved 1");
  saved->setRXFrequency(Frequency::fromMHz(145.500));
  saved->setTXFrequency(Frequency::fromMHz(145.500));
  saved->setPowerMilliwatts(500);
  original.channelList()->add(saved);
  Channel *both = original.channelList()->channel(1);
  Zone *devmem = new Zone(OpenRTXDeviceMemory::bankName());
  devmem->A()->add(saved);
  devmem->A()->add(both);
  original.zones()->add(devmem, 0);
  int numZones = original.zones()->count();
  QVERIFY(OpenRTXDeviceMemory::onlyInDeviceMemory(saved, &original));
  QVERIFY(! OpenRTXDeviceMemory::onlyInDeviceMemory(original.channelList()->channel(0), &original));

  OpenRTXUV390Codeplug codeplug;
  codeplug.setRTXC(true);
  Config *intermediate = codeplug.preprocess(&original, err);
  QVERIFY(nullptr != intermediate);
  if (! codeplug.encode(intermediate, Codeplug::Flags(), err))
    QFAIL(QString("Cannot encode codeplug: %1").arg(err.format()).toStdString().c_str());
  delete intermediate;
  QVERIFY(codeplug.writesDeviceMemory());
  QByteArray area = codeplug.encodedDeviceMemory();
  QCOMPARE(area.size(), int(OpenRTXDeviceMemory::AreaSize));
  QCOMPARE(qFromLittleEndian<quint16>(area.constData()), OpenRTXDeviceMemory::Magic);
  QCOMPARE(uint8_t(area.at(2*162)), uint8_t(0xff));                    // slot 3 empty
  QVERIFY(! OpenRTXDeviceMemory::isEmpty(area));
  QVERIFY(OpenRTXDeviceMemory::isEmpty(QByteArray(OpenRTXDeviceMemory::AreaSize, '\xff')));
  QCOMPARE(OpenRTXDeviceMemory::usedSlots(area), 2u);
  QCOMPARE(OpenRTXDeviceMemory::usedSlots(QByteArray(OpenRTXDeviceMemory::AreaSize, '\xff')), 0u);
  QByteArray broken = area; broken[10] = char(broken[10] ^ 0x01);  // CRC no longer matches
  QCOMPARE(OpenRTXDeviceMemory::usedSlots(broken), 1u);

  // Without the device memory: the codeplug has neither the bank nor the saved-only channel
  Config plain;
  QVERIFY(codeplug.decode(&plain, err));
  QCOMPARE(plain.zones()->count(), numZones - 1);
  QCOMPARE(plain.channelList()->count(), original.channelList()->count() - 1);
  for (int i=0; i<plain.channelList()->count(); i++)
    QVERIFY(plain.channelList()->channel(i)->name() != "Saved 1");

  // With it: the bank comes last, holding both channels in order
  codeplug.setDeviceMemory(area);
  Config config;
  QVERIFY(codeplug.decode(&config, err));
  QCOMPARE(config.zones()->count(), numZones);
  Zone *bank = config.zones()->zone(numZones - 1);
  QVERIFY(OpenRTXDeviceMemory::isDeviceMemory(bank));
  QCOMPARE(bank->A()->count(), 2);
  Channel *c0 = bank->A()->get(0)->as<Channel>();
  QCOMPARE(c0->name(), QString("Saved 1"));
  QVERIFY(c0->is<FMChannel>());
  QCOMPARE(c0->rxFrequency().inHz(), 145500000ULL);
  QCOMPARE(c0->powerMilliwatts(), 500U);
  QCOMPARE(bank->A()->get(1)->as<Channel>()->name(), both->name());
  QVERIFY(bank->A()->get(1)->as<Channel>()->is<M17Channel>());

  // At most 64 slots
  Config tooMany;
  Zone *full = new Zone(OpenRTXDeviceMemory::bankName());
  for (unsigned int i=0; i<=OpenRTXDeviceMemory::Slots; i++) {
    FMChannel *ch = new FMChannel();
    ch->setName(QString("M%1").arg(i));
    ch->setRXFrequency(Frequency::fromMHz(145.0));
    ch->setTXFrequency(Frequency::fromMHz(145.0));
    tooMany.channelList()->add(ch);
    full->A()->add(ch);
  }
  tooMany.zones()->add(full);
  QByteArray out;
  QVERIFY(! OpenRTXDeviceMemory::encode(&tooMany, out, err));
}

/* One record of the Last Heard log, laid out as in the firmware (core/lastheard.h). */
static void
lastHeardRecord(QByteArray &area, unsigned int sector, unsigned int slot, uint32_t seq,
                const QString &src, uint8_t flags, uint32_t time) {
  uint8_t *rec = reinterpret_cast<uint8_t *>(area.data())
      + sector*OpenRTXLastHeard::SectorSize + (slot+1)*OpenRTXLastHeard::RecordSize;
  memset(rec, 0, OpenRTXLastHeard::RecordSize);
  qToLittleEndian<quint32>(seq, rec);
  OpenRTXLastHeard::encodeCallsign(src, rec+4);
  OpenRTXLastHeard::encodeCallsign("ALL", rec+10);
  OpenRTXLastHeard::encodeCallsign("M17-M17 C", rec+16);
  qToLittleEndian<quint32>(time, rec+22);
  qToLittleEndian<quint16>(3, rec+26);
  qToLittleEndian<quint16>(123, rec+28);
  rec[30] = uint8_t(int8_t(-97));
  rec[31] = flags;
  qToLittleEndian<qint32>(52500000, rec+32);
  qToLittleEndian<qint32>(-13250000, rec+36);
  OpenRTXLastHeard::encodeCallsign("DB0ABC", rec+40);
  qToLittleEndian<quint16>(OpenRTXDeviceMemory::crc(rec, OpenRTXLastHeard::RecordSize-2), rec+46);
}

void
OpenRTXUV390Test::testLastHeard() {
  QCOMPARE(OpenRTXLastHeard::PerSector, 84U);
  QVERIFY(OpenRTXXModemInterface::isWritableArea(OpenRTXLastHeard::Address,
                                                 OpenRTXLastHeard::AreaSize));
  // Kept by the clean-up (device memory area)
  QVERIFY(OpenRTXLastHeard::Address >= OpenRTXCleanup::DeviceMemoryStart);

  // M17 spec example: "AB1CD" = 0x00 00 00 9F DD 51
  uint8_t enc[6];
  OpenRTXLastHeard::encodeCallsign("AB1CD", enc);
  QCOMPARE(QByteArray(reinterpret_cast<char *>(enc), 6), QByteArray::fromHex("0000009fdd51"));
  QCOMPARE(OpenRTXLastHeard::decodeCallsign(enc), QString("AB1CD"));

  QByteArray area = OpenRTXLastHeard::erased();
  QVERIFY(OpenRTXLastHeard::decode(area).isEmpty());

  // Sector 1 holds the older records, sector 0 the newer ones (ring wrapped)
  for (unsigned int s=0; s<2; s++)
    qToLittleEndian<quint32>(OpenRTXLastHeard::Magic,
                             reinterpret_cast<uint8_t *>(area.data()) + s*OpenRTXLastHeard::SectorSize);
  lastHeardRecord(area, 1, 0, 10, "DL1ABC", 0, 4711);
  lastHeardRecord(area, 0, 0, 11, "DB2OE", 3, 850916825);   // 2026-12-18 13:47:05 UTC
  lastHeardRecord(area, 0, 1, 12, "W2YQ", 0, 60);
  lastHeardRecord(area, 1, 1, 50, "BADCRC", 0, 1);
  area[1*OpenRTXLastHeard::SectorSize + 2*OpenRTXLastHeard::RecordSize + 5] ^= 1; // bad CRC
  lastHeardRecord(area, 2, 0, 99, "N0BODY", 0, 1);           // sector without magic word

  QList<OpenRTXLastHeard::Entry> list = OpenRTXLastHeard::decode(area);
  QCOMPARE(list.size(), 3);
  QCOMPARE(list.at(0).source, QString("DL1ABC"));
  QCOMPARE(list.at(0).timeValid, false);
  QCOMPARE(list.at(0).uptime, 4711U);
  QCOMPARE(list.at(1).source, QString("DB2OE"));
  QCOMPARE(list.at(1).time, QDateTime(QDate(2026, 12, 18), QTime(13, 47, 5), QTimeZone::utc()));
  QCOMPARE(list.at(1).destination, QString("ALL"));
  QCOMPARE(list.at(1).reflector, QString("M17-M17 C"));
  QCOMPARE(list.at(1).relay, QString("DB0ABC"));
  QCOMPARE(list.at(1).rssi, -97);
  QCOMPARE(list.at(1).duration, 12.3);
  QCOMPARE(list.at(1).powerCycle, 3U);
  QVERIFY(list.at(1).positionValid);
  QCOMPARE(list.at(1).latitude, 52.5);
  QCOMPARE(list.at(1).longitude, -13.25);
  QCOMPARE(list.at(2).source, QString("W2YQ"));

  QStringList csv = OpenRTXLastHeard::toCsv(list).split("\r\n", Qt::SkipEmptyParts);
  QCOMPARE(csv.size(), 4);
  QVERIFY(csv.at(0).startsWith("number,time_utc,"));
  QVERIFY2(csv.at(2).startsWith("11,2026-12-18T13:47:05Z,"), qPrintable(csv.at(2)));
  QVERIFY(csv.at(2).endsWith(",DB2OE,ALL,M17-M17 C,DB0ABC,-97,52.500000,-13.250000"));
  QVERIFY(csv.at(1).contains(",3,4711,12.3,DL1ABC,"));
}

void
OpenRTXUV390Test::testLimits() {
  // qRTX shows every warning before it writes, so valid channels must not cause one.
  Config config;
  auto zone = new Zone("Large bank");
  config.zones()->add(zone);
  auto addChannel = [&config, zone](Channel *ch, unsigned mW, double rx, double tx) {
    ch->setName("Test");
    ch->setRXFrequency(Frequency::fromMHz(rx));
    ch->setTXFrequency(Frequency::fromMHz(tx));
    ch->setPowerMilliwatts(mW);
    config.channelList()->add(ch);
    zone->A()->add(ch);
    return ch;
  };
  for (int i=0; i<20; i++) {
    for (unsigned mW: Channel::openRTXPowerLevels()) {
      addChannel(new FMChannel(), mW, 145.5, 145.5);
      addChannel(new M17Channel(), mW, 439.5625, 431.9625);
    }
  }
  QVERIFY(zone->A()->count() > 64);

  UV390Limits limits(true);
  RadioLimitContext valid;
  limits.verifyConfig(&config, valid);
  for (int i=0; i<valid.count(); i++)
    QVERIFY2(valid.message(i).severity() < RadioLimitIssue::Warning,
             qPrintable(valid.message(i).format()));

  // Transmitting outside of the bands of the radio prevents the write, receive only does not.
  for (Channel *ch: QList<Channel *>{new FMChannel(), new M17Channel()}) {
    addChannel(ch, 1000, 439.5, 500.0);
    RadioLimitContext invalid;
    limits.verifyConfig(&config, invalid);
    QCOMPARE(invalid.maxSeverity(), RadioLimitIssue::Critical);
    ch->setRXOnly(true);
    RadioLimitContext rxOnly;
    limits.verifyConfig(&config, rxOnly);
    QVERIFY(rxOnly.maxSeverity() < RadioLimitIssue::Warning);
  }
}

QTEST_GUILESS_MAIN(OpenRTXUV390Test)
