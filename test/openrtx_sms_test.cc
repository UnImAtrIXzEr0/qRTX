#include <QTimeZone>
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

void
OpenRTXSmsTest::testList() {
  int count = -1, unread = -1; QList<quint32> seqs;
  QVERIFY(OpenRTXSms::parseList("OK list 3 1 42 41 7\r\n", count, unread, seqs));
  QCOMPARE(count, 3);
  QCOMPARE(unread, 1);
  QCOMPARE(seqs, QList<quint32>({42, 41, 7}));
  QVERIFY(OpenRTXSms::parseList("OK list 0 0", count, unread, seqs));
  QCOMPARE(count, 0);
  QVERIFY(seqs.isEmpty());
  QVERIFY(! OpenRTXSms::parseList("ERR MODE", count, unread, seqs));
  QVERIFY(! OpenRTXSms::parseList("OK list 2 0 4 x", count, unread, seqs));
}

void
OpenRTXSmsTest::testInfo() {
  OpenRTXSms::Info info;
  QVERIFY(OpenRTXSms::parseInfo("OK info 42 rx received new db2oe all m17-m17_c 261220153005 12 0",
                                info));
  QCOMPARE(info.sequence, quint32(42));
  QVERIFY(! info.outgoing);
  QVERIFY(info.unread);
  QCOMPARE(info.status, QString("received"));
  QCOMPARE(info.sender, QString("db2oe"));
  QCOMPARE(info.recipient, QString("all"));
  QCOMPARE(info.via, QString("m17-m17 c"));
  QCOMPARE(info.time.date(), QDate(2026,12,20));
  QCOMPARE(info.time.time(), QTime(15,30,5));
  QCOMPARE(info.length, 12);

  QVERIFY(OpenRTXSms::parseInfo("OK info 7 tx sent read - dd5xl - - 5 0", info));
  QVERIFY(info.outgoing);
  QVERIFY(! info.unread);
  QVERIFY(info.sender.isEmpty());
  QVERIFY(info.via.isEmpty());
  QVERIFY(! info.time.isValid());
  QCOMPARE(info.length, 5);

  QVERIFY(! OpenRTXSms::parseInfo("OK info 7 tx sent read - dd5xl -", info));
  QVERIFY(! OpenRTXSms::parseInfo("ERR NOTFOUND", info));
}

void
OpenRTXSmsTest::testRead() {
  quint32 seq = 0; int offset = -1; QByteArray data;
  QVERIFY(OpenRTXSms::parseRead("OK read 42 0 48616c6c6f\r\n", seq, offset, data));
  QCOMPARE(seq, quint32(42));
  QCOMPARE(offset, 0);
  QCOMPARE(data, QByteArray("Hallo"));
  QVERIFY(OpenRTXSms::parseRead("OK read 42 160", seq, offset, data));
  QCOMPARE(offset, 160);
  QVERIFY(data.isEmpty());
  QVERIFY(! OpenRTXSms::parseRead("OK read 42 0 48616", seq, offset, data));
  QVERIFY(! OpenRTXSms::parseRead("OK read 42 0 4G", seq, offset, data));
  QVERIFY(! OpenRTXSms::parseRead("OK read 42 0 48616C", seq, offset, data));
  QVERIFY(OpenRTXSms::errorText("ERR NOTFOUND").contains("no longer"));
  // The radio returns the original UTF-8 bytes (umlauts).
  QVERIFY(OpenRTXSms::parseRead("OK read 42 0 4772c3bcc39f65", seq, offset, data));
  QCOMPARE(QString::fromUtf8(data), QString::fromUtf8("Grüße"));
}

QTEST_GUILESS_MAIN(OpenRTXSmsTest)
