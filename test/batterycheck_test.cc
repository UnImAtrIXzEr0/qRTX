#include "batterycheck_test.hh"
#include "batterycheck.hh"
#include <QTest>

void
BatteryCheckTest::testParse() {
  BatteryCheck::Reading r;
  QVERIFY(BatteryCheck::parse("BATT mv=7820 pct=78", r));
  QVERIFY(r.known);
  QCOMPARE(r.millivolt, 7820);
  QCOMPARE(r.percent, 78);
  // Order and unknown keys do not matter, trailing CR/LF is ignored.
  QVERIFY(BatteryCheck::parse("BATT pct=100 chg=1 mv=8400\r\n", r));
  QCOMPARE(r.millivolt, 8400);
  QCOMPARE(r.percent, 100);
}

void
BatteryCheckTest::testParseRejects() {
  BatteryCheck::Reading r;
  QVERIFY(! BatteryCheck::parse("", r));
  QVERIFY(! r.known);
  QVERIFY(! BatteryCheck::parse("OK", r));
  QVERIFY(! BatteryCheck::parse("BATT mv=7820", r));
  QVERIFY(! BatteryCheck::parse("BATT pct=78", r));
  QVERIFY(! BatteryCheck::parse("BATT mv=x pct=78", r));
  QVERIFY(! BatteryCheck::parse("BATT mv=7820 pct=101", r));
  QVERIFY(! BatteryCheck::parse("BATTERY mv=7820 pct=78", r));
  QVERIFY(! r.known);
}

void
BatteryCheckTest::testJudge() {
  BatteryCheck::Reading r;
  QCOMPARE(BatteryCheck::judge(r), BatteryCheck::Verdict::Unknown);
  QVERIFY(BatteryCheck::parse("BATT mv=7550 pct=60", r));
  QCOMPARE(BatteryCheck::judge(r), BatteryCheck::Verdict::Ok);
  QVERIFY(BatteryCheck::parse("BATT mv=7530 pct=59", r));
  QCOMPARE(BatteryCheck::judge(r), BatteryCheck::Verdict::Low);
  QVERIFY(BatteryCheck::parse("BATT mv=6400 pct=0", r));
  QCOMPARE(BatteryCheck::judge(r), BatteryCheck::Verdict::Low);
}

void
BatteryCheckTest::testDescribe() {
  BatteryCheck::Reading r;
  QCOMPARE(BatteryCheck::describe(r), QString("unknown"));
  QVERIFY(BatteryCheck::parse("BATT mv=7820 pct=78", r));
  QCOMPARE(BatteryCheck::describe(r), QString("78 % (7.82 V)"));
}

QTEST_GUILESS_MAIN(BatteryCheckTest)
