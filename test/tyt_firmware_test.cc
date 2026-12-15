#include "tyt_firmware_test.hh"
#include "tyt_firmware.hh"
#include "firmwareplan.hh"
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

QTEST_GUILESS_MAIN(TyTFirmwareTest)
