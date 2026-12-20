#include "openrtx_sms_test.hh"
#include "openrtx_sms.hh"
#include <QTest>

void
OpenRTXSmsTest::testNormalize() {
  QCOMPARE(OpenRTXSms::normalizeText("  Hallo\nWelt\t!\r\n "), QByteArray("Hallo Welt !"));
  // UTF-8 stays, no byte below 0x20 or 0x7F reaches the radio
  QByteArray u = OpenRTXSms::normalizeText(QString::fromUtf8("Grüße\x7f aus DB2OE"));
  QCOMPARE(u, QString::fromUtf8("Grüße  aus DB2OE").toUtf8());
  for (char c: u)
    QVERIFY((uchar(c) >= 0x20) && (uchar(c) != 0x7F));
  QVERIFY(OpenRTXSms::normalizeText(" \n\t ").isEmpty());
}

void
OpenRTXSmsTest::testAddCommands() {
  QByteArray text(OpenRTXSms::ChunkBytes*2 + 3, 'C');   // upper case 'C' becomes hex "43"
  QStringList cmds = OpenRTXSms::addCommands(text);
  QCOMPARE(cmds.size(), 3);
  for (const QString &c: cmds) {
    QVERIFY(c.startsWith("ORTX-SMS add "));
    QVERIFY(c.size() + 2 <= 95);              // with CR LF: one USB command line
    QVERIFY(! c.mid(9).contains('C'));        // never an upper case C after the command word
    QCOMPARE(c.mid(13), c.mid(13).toLower());
  }
  QCOMPARE(cmds.last(), QString("ORTX-SMS add 434343"));
  // A multi-byte character may be split between two lines, the radio joins the bytes again.
  QByteArray joined;
  for (const QString &c: OpenRTXSms::addCommands(QString::fromUtf8("äöü").repeated(20).toUtf8()))
    joined += QByteArray::fromHex(c.mid(13).toLatin1());
  QCOMPARE(QString::fromUtf8(joined), QString::fromUtf8("äöü").repeated(20));
}

void
OpenRTXSmsTest::testDestination() {
  QString d;
  QVERIFY(OpenRTXSms::validDestination(" DB2OE ", &d));
  QCOMPARE(d, QString("db2oe"));
  QVERIFY(OpenRTXSms::validDestination("ALL", &d));
  QCOMPARE(d, QString("all"));
  QVERIFY(OpenRTXSms::validDestination("M17-DEU/C"));
  QVERIFY(! OpenRTXSms::validDestination(""));
  QVERIFY(! OpenRTXSms::validDestination("DB2OE X"));
  QVERIFY(! OpenRTXSms::validDestination("ABCDEFGHIJ"));   // 10 characters
  QVERIFY(! OpenRTXSms::validDestination(QString::fromUtf8("DÖ1ABC")));
}

void
OpenRTXSmsTest::testState() {
  OpenRTXSms::State s;
  QVERIFY(OpenRTXSms::parseState("OK state sending 1234\r\n", s));
  QVERIFY(OpenRTXSms::State::Kind::Sending == s.kind);
  QCOMPARE(s.sequence, quint32(1234));
  QVERIFY(s.pending());
  QVERIFY(OpenRTXSms::parseState("OK state failed mode", s));
  QVERIFY(OpenRTXSms::State::Kind::Failed == s.kind);
  QCOMPARE(s.reason, QString("mode"));
  QVERIFY(! s.pending());
  QVERIFY(OpenRTXSms::parseState("OK state echoed 7", s));
  QVERIFY(OpenRTXSms::State::Kind::Echoed == s.kind);
  QVERIFY(OpenRTXSms::parseState("OK state idle", s));
  QVERIFY(OpenRTXSms::State::Kind::Idle == s.kind);
  QVERIFY(! OpenRTXSms::parseState("ERR SYNTAX", s));
  QVERIFY(! OpenRTXSms::parseState("OK send", s));
}

void
OpenRTXSmsTest::testErrors() {
  QVERIFY(OpenRTXSms::errorText("ERR MODE").contains("M17"));
  QVERIFY(OpenRTXSms::errorText("ERR LEN").contains("821"));
  QVERIFY(OpenRTXSms::errorText("ERR XYZ").contains("ERR XYZ"));
  QVERIFY(OpenRTXSms::errorText("garbage").contains("garbage"));
}

QTEST_GUILESS_MAIN(OpenRTXSmsTest)
