#include "radiostatus_test.hh"
#include "radiostatus.hh"
#include "openrtx_xmodem.hh"
#include <QTest>

void
RadioStatusTest::testParse() {
  RadioStatus::Values v;
  QVERIFY(RadioStatus::parse("STAT up=12 mode=m17 tx=0 rssi=-87 ber=12 future=x junk\r\n", v));
  QCOMPARE(v.size(), 6);
  QCOMPARE(v.first().first, QString("up"));
  QCOMPARE(RadioStatus::value(v, "rssi"), QString("-87"));
  QCOMPARE(RadioStatus::value(v, "future"), QString("x"));
  QCOMPARE(RadioStatus::value(v, "temp"), QString());
}

void
RadioStatusTest::testLongLine() {
  // A full reply of the firmware (ORTX-STAT with every key): must fit the line limit of the
  // serial interface, otherwise the keys at the end (battery, temperature) get lost.
  QByteArray line = "STAT up=123456 mode=m17 tx=1 ptt=1 rx=435194947 txf=435194947 rssi=-127 "
                    "sql=1 ctcss=-1 mic=-12 m17sync=1 ber=1000 frames=65535 bad=65535 "
                    "bert_bits=4294967295 bert_err=4294967295 clip=4294967295 rssi_raw=255 "
                    "at1c=0xffff noise_raw=255 pll=1 mv=8400 pct=100 mv_raw=8400 temp=-10 vol=255";
  QVERIFY(line.size() < OpenRTXXModemInterface::MaxLineLength);
  RadioStatus::Values v;
  QVERIFY(RadioStatus::parse(line, v));
  QCOMPARE(RadioStatus::value(v, "mv_raw"), QString("8400"));
  QCOMPARE(v.size(), 26);
  QCOMPARE(RadioStatus::value(v, "at1c"), QString("0xffff"));
}

void
RadioStatusTest::testParseRejects() {
  RadioStatus::Values v;
  QVERIFY(! RadioStatus::parse("", v));
  QVERIFY(! RadioStatus::parse("BATT mv=7820 pct=78", v));
  QVERIFY(! RadioStatus::parse("STATUS up=1", v));
  QVERIFY(v.isEmpty());
}

void
RadioStatusTest::testFormat() {
  QCOMPARE(RadioStatus::format("up", "3725"), QString("1:02:05"));
  QCOMPARE(RadioStatus::format("rx", "435194947"), QString("435.194947 MHz"));
  QCOMPARE(RadioStatus::format("ber", "12"), QString("1.2 %"));
  QCOMPARE(RadioStatus::format("ber", "-1"), QString("-"));
  QCOMPARE(RadioStatus::format("mv", "7920"), QString("7.92 V"));
  QCOMPARE(RadioStatus::format("mode", "nfm"), QString("NFM"));
  QCOMPARE(RadioStatus::format("ctcss", "-1"), QString("-"));
  QCOMPARE(RadioStatus::format("unknown", "abc"), QString("abc"));
}

void
RadioStatusTest::testCsv() {
  RadioStatus::Values v;
  QVERIFY(RadioStatus::parse("STAT up=5 mode=fm rssi=-100 mv=7900 pct=70 x=1", v));
  QString header = RadioStatus::csvHeader();
  QVERIFY(header.startsWith("time,up,mode,"));
  QString line = RadioStatus::csvLine("2026-12-18T10:00:00", v);
  QCOMPARE(line.split(',').size(), header.split(',').size());
  QVERIFY(line.startsWith("2026-12-18T10:00:00,5,fm,"));
  QVERIFY(line.contains(",7900,70,"));

  // Keys added later are appended, the columns of older logs stay in place.
  QVERIFY(header.endsWith(",temp,vol,at1c,sms,sms_new,sms_last,last_mic_pk,last_ms,last_frames,"
                          "last_clip,bert_bits_sum,bert_err_sum,bert_locks,stop"));
  QVERIFY(RadioStatus::parse("STAT up=5 at1c=0x0420", v));
  QVERIFY(RadioStatus::csvLine("t", v).contains(",0x0420,"));
  QVERIFY(RadioStatus::parse("STAT up=5 last_ms=2350 last_clip=3", v));
  QVERIFY(RadioStatus::csvLine("t", v).endsWith(",2350,,3,,,,"));
  QVERIFY(RadioStatus::parse("STAT up=5 bert_bits_sum=96000 bert_err_sum=12 bert_locks=2 stop=usb", v));
  QVERIFY(RadioStatus::csvLine("t", v).endsWith(",96000,12,2,usb"));
  QVERIFY(RadioStatus::label("bert_locks") != "bert_locks");
  QCOMPARE(RadioStatus::format("last_ms", "2350"), QString("2.4 s"));
  QVERIFY(RadioStatus::label("at1c") != "at1c");
}

QTEST_GUILESS_MAIN(RadioStatusTest)
