#include "tyt_firmware_test.hh"
#include "tyt_firmware.hh"
#include "firmwareplan.hh"
#include "tyt_firmware_flasher.hh"
#include "openrtx_xmodem.hh"
#include <QTest>
#include <QCryptographicHash>
#include <QtEndian>

/* 5000 bytes of test firmware: vector table (SP 0x20020000, reset 0x0800C201), then a pattern. */
static QByteArray testFirmware() {
  QByteArray data(5000, 0);
  for (int i=0; i<data.size(); i++)
    data[i] = char((i*7+3) % 251);
  qToLittleEndian<quint32>(0x20020000, data.data());
  qToLittleEndian<quint32>(0x0800C201, data.data()+4);
  return data;
}

void
TyTFirmwareTest::testMatchesRadioTool() {
  // Reference: radio_tool (v0l/radio_tool, rust firmware crate), TytFirmware::new(model),
  // append_segment(0x0800c000, data, 0), serialise().
  TyTFirmware uv(TyTFirmware::Model::UV3x0);
  QVERIFY(uv.addRegion(0x0800C000, testFirmware()));
  QCOMPARE(QCryptographicHash::hash(uv.serialize(), QCryptographicHash::Sha256).toHex(),
           QByteArray("547abdee36d5726fa20d5195582ebdb610e689649180d408c3dbc7fbdb3d54bd"));

  TyTFirmware gps(TyTFirmware::Model::UV3x0GPS);
  QVERIFY(gps.addRegion(0x0800C000, testFirmware()));
  QCOMPARE(QCryptographicHash::hash(gps.serialize(), QCryptographicHash::Sha256).toHex(),
           QByteArray("071e69b33195e2fd5d8b92c547360eb325a5cc4145a5ed0b0175b25186cdd242"));
}

void
TyTFirmwareTest::testRoundTrip() {
  TyTFirmware fw(TyTFirmware::Model::UV3x0GPS);
  QVERIFY(fw.addRegion(0x0800C000, testFirmware()));
  QByteArray file = fw.serialize();
  QVERIFY(TyTFirmware::isContainer(file));

  TyTFirmware parsed;
  ErrorStack err;
  QVERIFY2(TyTFirmware::parse(file, parsed, err), err.format().toLocal8Bit().constData());
  QVERIFY(TyTFirmware::Model::UV3x0GPS == parsed.model());
  QCOMPARE(parsed.regions().size(), 1);
  QCOMPARE(parsed.regions().first().address, uint32_t(0x0800C000));
  QCOMPARE(parsed.regions().first().data, testFirmware());
  QVERIFY(parsed.check(err));
  // The encrypted region is what the file holds after the header and region table.
  QCOMPARE(parsed.encryptedRegion(0), file.mid(0x100, testFirmware().size()));
}

void
TyTFirmwareTest::testRejectsBootloaderArea() {
  TyTFirmware fw;
  QVERIFY(fw.addRegion(0x08000000, testFirmware()));
  QVERIFY(! fw.check());

  TyTFirmware tooLong;
  QVERIFY(tooLong.addRegion(0x080FF000, testFirmware()));
  QVERIFY(! tooLong.check());

  // Data that is no Cortex-M image (e.g. encrypted with another key) is rejected.
  TyTFirmware garbage;
  QVERIFY(garbage.addRegion(0x0800C000, QByteArray(4096, char(0x5a))));
  QVERIFY(! garbage.check());
}

void
TyTFirmwareTest::testFromFlashImage() {
  // 1 MB flash image: bootloader (48 kB), firmware, erased rest.
  QByteArray image(1024*1024, char(0xff));
  image.replace(0, 4, QByteArray(4, 0x11));
  image.replace(0xC000, testFirmware().size(), testFirmware());

  TyTFirmware fw;
  ErrorStack err;
  QVERIFY(TyTFirmware::fromFlashImage(image, 0x08000000, TyTFirmware::Model::UV3x0, fw, err));
  QCOMPARE(fw.regions().size(), 1);
  QCOMPARE(fw.regions().first().address, uint32_t(0x0800C000));
  // Trimmed to whole kB blocks past the last used byte, the bootloader is not included.
  QCOMPARE(fw.regions().first().data.size(), 5120);
  QCOMPARE(fw.regions().first().data.left(5000), testFirmware());
  QVERIFY(fw.check(err));
}



static const char *Test34 = "OpenRTX MD-UV3x0 d858384 ORTXSEG1 FULL WL RTXC FW SET RANGE BOOT";

void
TyTFirmwareTest::testPlanClassify() {
  // Identification per firmware kind, as seen on USB
  QCOMPARE(FirmwarePlan::classify(Test34, true, false, false), FirmwarePlan::Running::OpenRTX);
  QCOMPARE(FirmwarePlan::classify("OpenRTX MD-3x0 1234567 ORTXSEG1", true, false, false),
           FirmwarePlan::Running::OpenRTX);
  QCOMPARE(FirmwarePlan::classify("OpenRTX MD-9600 1234567 ORTXSEG1", true, false, false),
           FirmwarePlan::Running::OpenRTXOtherRadio);
  QCOMPARE(FirmwarePlan::classify("", true, false, false), FirmwarePlan::Running::UnknownSerial);
  QCOMPARE(FirmwarePlan::classify("", false, true, false), FirmwarePlan::Running::OpenGD77);
  QCOMPARE(FirmwarePlan::classify("", false, false, true),
           FirmwarePlan::Running::VendorOrBootloader);
  QCOMPARE(FirmwarePlan::classify("", false, false, false), FirmwarePlan::Running::Nothing);
  // Only OpenRTX can send its own image
  QVERIFY(! FirmwarePlan::cannotBackUp(FirmwarePlan::Running::OpenRTX));
  QVERIFY(FirmwarePlan::cannotBackUp(FirmwarePlan::Running::VendorOrBootloader));
  QVERIFY(FirmwarePlan::cannotBackUp(FirmwarePlan::Running::OpenGD77));
}

void
TyTFirmwareTest::testPlanFirmwareIdent() {
  QByteArray data = testFirmware();
  QCOMPARE(FirmwarePlan::firmwareIdent(data), QString());
  // A stray "OpenRTX " without ORTXSEG1 is skipped, the USB identification string is found
  QByteArray id = QByteArray("OpenRTX MD-UV3x0 ") + QByteArray(1, '\0')
      + QByteArray(Test34) + QByteArray(1, '\0');
  data.replace(1000, id.size(), id);
  QCOMPARE(FirmwarePlan::firmwareIdent(data), QString(Test34));

  TyTFirmware fw(TyTFirmware::Model::UV3x0);
  QVERIFY(fw.addRegion(0x0800C000, data));
  QCOMPARE(FirmwarePlan::firmwareIdent(fw), QString(Test34));
  QCOMPARE(FirmwarePlan::version(Test34), QString("d858384"));
  QCOMPARE(FirmwarePlan::platform(Test34), QString("MD-UV3x0"));
  QCOMPARE(FirmwarePlan::capabilities(Test34),
           QStringList({"FULL", "WL", "RTXC", "FW", "SET", "RANGE", "BOOT"}));
}

void
TyTFirmwareTest::testPlanCompare() {
  using U = FirmwarePlan::Update;
  QCOMPARE(FirmwarePlan::compare(Test34, Test34).kind, U::Reinstall);
  QCOMPARE(FirmwarePlan::compare(Test34,
             "OpenRTX MD-UV3x0 abcdef0 ORTXSEG1 FULL WL RTXC FW SET RANGE BOOT NEW").kind, U::Update);
  FirmwarePlan::Check c = FirmwarePlan::compare(Test34,
             "OpenRTX MD-UV3x0 abcdef0 ORTXSEG1 FULL WL RTXC FW SET RANGE");
  QCOMPARE(c.kind, U::LosesFunctions);
  QCOMPARE(c.missing, QStringList({"BOOT"}));
  c = FirmwarePlan::compare(Test34, "OpenRTX MD-UV3x0 0000001 ORTXSEG1 FULL WL");
  QCOMPARE(c.kind, U::LosesData);
  QVERIFY(c.missing.contains("RTXC"));
  QCOMPARE(FirmwarePlan::compare(Test34, "OpenRTX MD-3x0 abcdef0 ORTXSEG1 FULL WL RTXC").kind,
           U::OtherRadio);
  QCOMPARE(FirmwarePlan::compare(Test34, "").kind, U::Unknown);
  QVERIFY(! FirmwarePlan::describe(c, Test34, "OpenRTX MD-UV3x0 0000001 ORTXSEG1 FULL WL").isEmpty());
}

void
TyTFirmwareTest::testDM1701() {
  // Container: same reference as testMatchesRadioTool, TytFirmware::new("DM1701").
  TyTFirmware dm(TyTFirmware::Model::DM1701);
  QVERIFY(dm.addRegion(0x0800C000, testFirmware()));
  QByteArray file = dm.serialize();
  QCOMPARE(QCryptographicHash::hash(file, QCryptographicHash::Sha256).toHex(),
           QByteArray("83af7d401b1e672025904cc96270503855c2ed6ade8abb3cef021e0dcb8af5fc"));
  QCOMPARE(file.mid(0x10, 7), QByteArray("DM1701\0", 7));
  QCOMPARE(file.mid(0x30, 2), QByteArray::fromHex("010f"));

  TyTFirmware parsed; ErrorStack err;
  QVERIFY2(TyTFirmware::parse(file, parsed, err), err.format().toLocal8Bit().constData());
  QVERIFY(TyTFirmware::Model::DM1701 == parsed.model());
  QCOMPARE(parsed.regions().first().data, testFirmware());
  QVERIFY(parsed.check(err));
  // Another key: the MD-UV3x0 image of the same data differs
  TyTFirmware uv(TyTFirmware::Model::UV3x0);
  QVERIFY(uv.addRegion(0x0800C000, testFirmware()));
  QVERIFY(uv.encryptedRegion(0) != dm.encryptedRegion(0));

  // Bootloader names: a firmware is only written to the radio its container is made for.
  QVERIFY(TyTFirmware::matchesBootloader(TyTFirmware::Model::DM1701, "DM-1701"));
  QVERIFY(! TyTFirmware::matchesBootloader(TyTFirmware::Model::DM1701, "MD-UV390"));
  QVERIFY(! TyTFirmware::matchesBootloader(TyTFirmware::Model::UV3x0, "DM-1701"));
  QVERIFY(! TyTFirmware::matchesBootloader(TyTFirmware::Model::UV3x0GPS, "DM-1701"));
  QVERIFY(TyTFirmware::matchesBootloader(TyTFirmware::Model::UV3x0GPS, "MD-UV380"));
  QVERIFY(TyTFirmwareFlasher::isSupportedModel("DM-1701"));
  QVERIFY(! TyTFirmwareFlasher::isSupportedModel("2017"));

  // OpenRTX identification inside must match the container model.
  const char *dmIdent = "OpenRTX DM-1701 c8e4193 ORTXSEG1 FULL WL RTXC FW SET RANGE";
  QByteArray data = testFirmware();
  QByteArray id = QByteArray(dmIdent) + QByteArray(1, '\0');
  data.replace(1000, id.size(), id);
  TyTFirmware good(TyTFirmware::Model::DM1701), wrong(TyTFirmware::Model::UV3x0);
  QVERIFY(good.addRegion(0x0800C000, data));
  QVERIFY(wrong.addRegion(0x0800C000, data));
  QVERIFY(TyTFirmwareFlasher::FirmwareKind::OpenRTXMatching == TyTFirmwareFlasher::firmwareKind(good));
  QVERIFY(TyTFirmwareFlasher::FirmwareKind::OpenRTXOther == TyTFirmwareFlasher::firmwareKind(wrong));
  bool ok = false;
  QVERIFY(TyTFirmware::Model::DM1701 == TyTFirmware::modelForPlatform(
            FirmwarePlan::platform(FirmwarePlan::firmwareIdent(data)), &ok));
  QVERIFY(ok);
  TyTFirmware::modelForPlatform("MD-9600", &ok);
  QVERIFY(! ok);

  // USB identification
  QCOMPARE(FirmwarePlan::classify(dmIdent, true, false, false), FirmwarePlan::Running::OpenRTX);
  QVERIFY(OpenRTXXModemInterface::Compatibility::Supported
          == OpenRTXXModemInterface::compatibility(dmIdent));
  QVERIFY(OpenRTXXModemInterface::Compatibility::OtherDevice
          == OpenRTXXModemInterface::compatibility("OpenRTX unknown d858384 ORTXSEG1 SET RANGE"));
  QVERIFY(OpenRTXXModemInterface::isUntestedPlatform("DM-1701"));
  QVERIFY(! OpenRTXXModemInterface::isUntestedPlatform("MD-UV3x0"));
  QCOMPARE(FirmwarePlan::compare(Test34, dmIdent).kind, FirmwarePlan::Update::OtherRadio);
}

void
TyTFirmwareTest::testMD380() {
  // One OpenRTX image for the MD-380 and the MD-390, in the container of the MD-380.
  const char *ident = "OpenRTX MD-3x0 95f53fd ORTXSEG1 FULL WL FW SET RANGE";
  QByteArray data = testFirmware();
  QByteArray id = QByteArray(ident) + QByteArray(1, '\0');
  data.replace(1000, id.size(), id);

  TyTFirmware md(TyTFirmware::Model::MD380);
  QVERIFY(md.addRegion(0x0800C000, data));
  QByteArray file = md.serialize();
  QCOMPARE(file.mid(0x10, 6), QByteArray("JST51\0", 6));
  QCOMPARE(file.mid(0x30, 2), QByteArray::fromHex("010d"));

  TyTFirmware parsed; ErrorStack err;
  QVERIFY2(TyTFirmware::parse(file, parsed, err), err.format().toLocal8Bit().constData());
  QVERIFY(TyTFirmware::Model::MD380 == parsed.model());
  QCOMPARE(parsed.regions().first().data, data);
  QVERIFY(TyTFirmwareFlasher::FirmwareKind::OpenRTXMatching
          == TyTFirmwareFlasher::firmwareKind(parsed));

  // The original firmware of the MD-390 names its own radio in the container.
  TyTFirmware md390(TyTFirmware::Model::MD390);
  QVERIFY(md390.addRegion(0x0800C000, testFirmware()));
  QVERIFY2(TyTFirmware::parse(md390.serialize(), parsed, err),
           err.format().toLocal8Bit().constData());
  QVERIFY(TyTFirmware::Model::MD390 == parsed.model());
  QVERIFY(TyTFirmwareFlasher::FirmwareKind::Other == TyTFirmwareFlasher::firmwareKind(parsed));

  // The same OpenRTX in the container of another radio is refused.
  TyTFirmware wrong(TyTFirmware::Model::UV3x0);
  QVERIFY(wrong.addRegion(0x0800C000, data));
  QVERIFY(TyTFirmwareFlasher::FirmwareKind::OpenRTXOther
          == TyTFirmwareFlasher::firmwareKind(wrong));

  // Bootloader names: never across radio families.
  QVERIFY(TyTFirmware::matchesBootloader(TyTFirmware::Model::MD380, "DR780"));
  QVERIFY(TyTFirmware::matchesBootloader(TyTFirmware::Model::MD380, "MD390"));
  for (const char *other: {"MD-UV380", "MD-UV390", "DM-1701", "2017", ""})
    QVERIFY(! TyTFirmware::matchesBootloader(TyTFirmware::Model::MD380, other));
  for (TyTFirmware::Model m: {TyTFirmware::Model::UV3x0, TyTFirmware::Model::UV3x0GPS,
                              TyTFirmware::Model::DM1701})
    QVERIFY(! TyTFirmware::matchesBootloader(m, "DR780"));

  bool ok = false;
  QVERIFY(TyTFirmware::Model::MD380 == TyTFirmware::modelForPlatform("MD-3x0", &ok));
  QVERIFY(ok);
}

QTEST_GUILESS_MAIN(TyTFirmwareTest)
