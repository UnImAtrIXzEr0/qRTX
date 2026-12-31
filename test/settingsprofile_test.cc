#include "settingsprofile_test.hh"
#include "settingsprofile.hh"
#include <QTest>

static const QStringList allowed = {"callsign", "locator", "meta_text", "brightness", "timer"};

void
SettingsProfileTest::testRoundTrip() {
  QMap<QString, QString> in = {{"callsign", "DB2OE"}, {"brightness", "80"}, {"timer", "6"},
                               {"meta_text", "Hello = world"}};
  QByteArray data = SettingsProfile::serialize(in, true);
  QMap<QString, QString> out; QStringList ignored; QString error;
  QVERIFY(SettingsProfile::parse(data, allowed, out, ignored, error));
  QCOMPARE(out, in);
  QVERIFY(ignored.isEmpty());
}

void
SettingsProfileTest::testPersonal() {
  QMap<QString, QString> in = {{"callsign", "DB2OE"}, {"locator", "JO31"}, {"brightness", "80"},
                               {"meta_text", "x"}, {"dtmf1", "4711"}};
  QByteArray data = SettingsProfile::serialize(in, false);
  QVERIFY(data.contains("dtmf1=4711"));   // always included
  QVERIFY(! data.contains("DB2OE"));
  QVERIFY(! data.contains("JO31"));
  QMap<QString, QString> out; QStringList ignored; QString error;
  QVERIFY(SettingsProfile::parse(data, allowed, out, ignored, error));
  QCOMPARE(out.size(), 1);
  QCOMPARE(out.value("brightness"), QString("80"));
}

void
SettingsProfileTest::testRejects() {
  QMap<QString, QString> out; QStringList ignored; QString error;
  QVERIFY(! SettingsProfile::parse("brightness=80\n", allowed, out, ignored, error));
  QVERIFY(! error.isEmpty());
  QByteArray bad = QByteArray(SettingsProfile::Magic) + "\r\njunk\r\n";
  QVERIFY(! SettingsProfile::parse(bad, allowed, out, ignored, error));
  QByteArray other = QByteArray(SettingsProfile::Magic) + "\r\n# c\r\ncontrast=3\r\ntimer=4\r\n";
  QVERIFY(SettingsProfile::parse(other, allowed, out, ignored, error));
  QCOMPARE(out.value("timer"), QString("4"));
  QCOMPARE(ignored, QStringList({"contrast"}));
}

QTEST_GUILESS_MAIN(SettingsProfileTest)
