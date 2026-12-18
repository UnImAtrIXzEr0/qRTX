#include "radiostatus_test.hh"
#include "radiostatus.hh"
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
}

QTEST_GUILESS_MAIN(RadioStatusTest)
