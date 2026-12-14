#include "openrtx_uv390_test.hh"
#include "config.hh"
#include "contact.hh"
#include "channel.hh"
#include "openrtx_uv390_codeplug.hh"
#include "errorstack.hh"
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

QTEST_GUILESS_MAIN(OpenRTXUV390Test)
