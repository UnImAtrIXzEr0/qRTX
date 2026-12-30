#include "openrtx_chat_test.hh"
#include "openrtx_chat.hh"
#include <QTest>

static const QDateTime Now(QDate(2026,12,22), QTime(21,0));

static OpenRTXSms::Info
info(quint32 seq, bool outgoing, const QString &from, const QString &to, const QByteArray &text,
     const QString &status=QString(), bool unread=false) {
  OpenRTXSms::Info i;
  i.sequence = seq;
  i.outgoing = outgoing;
  i.sender = from;
  i.recipient = to;
  i.text = text;
  i.length = text.size();
  i.status = status.isEmpty() ? QString(outgoing ? "sent" : "received") : status;
  i.unread = unread;
  return i;
}

static QStringList
texts(const OpenRTXChat &chat, const QString &key) {
  QStringList list;
  for (const OpenRTXChat::Message &m: chat.messages(key))
    list.append(m.text);
  return list;
}

void
OpenRTXChatTest::testConversationKey() {
  QCOMPARE(OpenRTXChat::conversationKey(false, "DL0XYZ", "DB2OE"), QString("DL0XYZ"));
  QCOMPARE(OpenRTXChat::conversationKey(true, "DB2OE", "DL0XYZ"), QString("DL0XYZ"));
  // Broadcasts and services, whoever wrote
  QCOMPARE(OpenRTXChat::conversationKey(false, "DL0XYZ", "ALL"), QString("ALL"));
  QCOMPARE(OpenRTXChat::conversationKey(false, "DL0XYZ", "@all"), QString("ALL"));
  QCOMPARE(OpenRTXChat::conversationKey(true, "DB2OE", "ECHO"), QString("ECHO"));
  QCOMPARE(OpenRTXChat::conversationKey(false, "DB2OE", "ECHO"), QString("ECHO"));
  // The module letter of a station does not count, that of a reflector does
  QCOMPARE(OpenRTXChat::conversationKey(false, "DL0XYZ  D", "DB2OE"), QString("DL0XYZ"));
  QCOMPARE(OpenRTXChat::conversationKey(false, "M17-DEU C", "DB2OE"), QString("M17-DEU C"));
  QCOMPARE(OpenRTXChat::conversationKey(false, "DL0XYZ-7", "DB2OE"), QString("DL0XYZ-7"));
}

void
OpenRTXChatTest::testMerge() {
  OpenRTXChat chat;
  QList<OpenRTXSms::Info> radio = {
    info(1, false, "DL0XYZ", "DB2OE", "Hallo"),
    info(2, true, "DB2OE", "DL0XYZ", QString::fromUtf8("Grüße").toUtf8()),
    info(3, false, "DL1ABC", "ALL", "CQ") };
  QVERIFY(chat.merge(radio, Now));
  QCOMPARE(texts(chat, "DL0XYZ"), QStringList({"Hallo", QString::fromUtf8("Grüße")}));
  QCOMPARE(texts(chat, "ALL"), QStringList({"CQ"}));
  QCOMPARE(chat.conversations().size(), 2);
  QCOMPARE(chat.conversations().first().key, QString("ALL"));   // newest first
  // The same list again changes nothing
  QVERIFY(! chat.merge(radio, Now));
  // What the radio dropped stays in the history
  radio.removeFirst();
  radio.append(info(4, false, "DL0XYZ", "DB2OE", "73"));
  QVERIFY(chat.merge(radio, Now));
  QCOMPARE(texts(chat, "DL0XYZ"), QStringList({"Hallo", QString::fromUtf8("Grüße"), "73"}));
  QCOMPARE(chat.conversations().first().key, QString("DL0XYZ"));
}

void
OpenRTXChatTest::testRenumbered() {
  OpenRTXChat chat;
  chat.merge({ info(40, false, "DL0XYZ", "DB2OE", "a"), info(41, false, "DL0XYZ", "DB2OE", "b") }, Now);
  // After a restart, the radio starts at 1 again
  QVERIFY(! chat.merge({ info(1, false, "DL0XYZ", "DB2OE", "a"),
                         info(2, false, "DL0XYZ", "DB2OE", "b") }, Now));
  QCOMPARE(texts(chat, "DL0XYZ").size(), 2);
}

void
OpenRTXChatTest::testEqualMessages() {
  OpenRTXChat chat;
  auto a = info(1, false, "DL0XYZ", "DB2OE", "QRV?"), b = info(2, false, "DL0XYZ", "DB2OE", "QRV?");
  chat.merge({a, b}, Now);              // no clock: nothing tells them apart, still two
  QCOMPARE(texts(chat, "DL0XYZ").size(), 2);
  QVERIFY(! chat.merge({a, b}, Now));
  b.time = Now;                         // another time is another message
  chat.merge({a, b}, Now);
  QCOMPARE(texts(chat, "DL0XYZ").size(), 3);
}

void
OpenRTXChatTest::testSend() {
  OpenRTXChat chat;
  quint32 id = chat.addOutgoing("dl0xyz", "Test", Now);
  QCOMPARE(chat.message(id)->status, QString("queued"));
  QVERIFY(chat.message(id)->pending());
  // The radio lists it: the same message, now with sender, time and state
  auto i = info(5, true, "DB2OE", "DL0XYZ", "Test", "sending");
  i.time = Now;
  QVERIFY(chat.merge({i}, Now));
  QCOMPARE(texts(chat, "DL0XYZ").size(), 1);
  QCOMPARE(chat.message(id)->status, QString("sending"));
  QCOMPARE(chat.message(id)->sender, QString("DB2OE"));
  i.status = "sent";
  QVERIFY(chat.merge({i}, Now));
  QCOMPARE(chat.message(id)->status, QString("sent"));
  QVERIFY(! chat.message(id)->pending());
}

void
OpenRTXChatTest::testSendAgain() {
  OpenRTXChat chat;
  quint32 first = chat.addOutgoing("DL0XYZ", "Test", Now);
  chat.setStatus(first, "failed", "RX only");
  quint32 second = chat.addOutgoing("DL0XYZ", "Test", Now);
  chat.merge({ info(5, true, "DB2OE", "DL0XYZ", "Test") }, Now);
  // The failed try never reached the list of the radio
  QCOMPARE(chat.message(first)->status, QString("failed"));
  QCOMPARE(chat.message(first)->reason, QString("RX only"));
  QCOMPARE(chat.message(second)->status, QString("sent"));
  QCOMPARE(texts(chat, "DL0XYZ").size(), 2);
}

void
OpenRTXChatTest::testUnread() {
  OpenRTXChat chat;
  auto a = info(1, false, "DL0XYZ", "DB2OE", "a", "received", true);
  chat.merge({ a, info(2, false, "DL0XYZ", "DB2OE", "b") }, Now);
  QCOMPARE(chat.unread(), 1);           // b was read on the radio
  QVERIFY(chat.markSeen("DL0XYZ"));
  QVERIFY(! chat.markSeen("DL0XYZ"));
  QCOMPARE(chat.unread(), 0);
  // Still new on the radio, but seen here
  chat.merge({ a }, Now);
  QCOMPARE(chat.unread(), 0);
  // Read on the radio
  auto c = info(3, false, "DL1ABC", "ALL", "c", "received", true);
  chat.merge({ a, c }, Now);
  QCOMPARE(chat.conversations().first().unread, 1);
  c.unread = false;
  QVERIFY(chat.merge({ a, c }, Now));
  QCOMPARE(chat.unread(), 0);
}

void
OpenRTXChatTest::testRemove() {
  OpenRTXChat chat;
  auto a = info(1, false, "DL0XYZ", "DB2OE", "a"), b = info(2, false, "DL0XYZ", "DB2OE", "b");
  chat.merge({a, b}, Now);
  chat.merge({b}, Now);
  QCOMPARE(chat.removable("DL0XYZ").size(), 2);
  QVERIFY(chat.remove(chat.removable("DL0XYZ")));
  QVERIFY(! chat.remove(chat.removable("DL0XYZ")));
  QCOMPARE(chat.removable().size(), 1);  // b, to delete it on the radio later
  QVERIFY(chat.conversations().isEmpty());
  // The radio still has b: it does not come back, a new message does show
  chat.merge({b}, Now);
  QVERIFY(chat.conversations().isEmpty());
  OpenRTXChat copy;
  QVERIFY(! chat.toJson().contains("\"text\": \"b\""));   // nor does its text stay in the file
  QVERIFY(copy.fromJson(chat.toJson()));
  copy.merge({b, info(3, false, "DL0XYZ", "DB2OE", "c")}, Now);
  QCOMPARE(texts(copy, "DL0XYZ"), QStringList({"c"}));
}

void
OpenRTXChatTest::testRemoveSingle() {
  OpenRTXChat chat;
  chat.merge({ info(7, false, "DL0XYZ", "DB2OE", "a"), info(8, false, "DL0XYZ", "DB2OE", "b"),
               info(9, false, "DL1ABC", "ALL", "c") }, Now);
  const OpenRTXChat::Message a = chat.messages("DL0XYZ").first();
  QCOMPARE(a.sequence, quint32(7));
  QVERIFY(chat.remove({a.id}));
  QCOMPARE(texts(chat, "DL0XYZ"), QStringList({"b"}));
  QCOMPARE(texts(chat, "ALL"), QStringList({"c"}));
  // Renumbered by the radio, a deleted there
  chat.merge({ info(1, false, "DL0XYZ", "DB2OE", "b"), info(2, false, "DL1ABC", "ALL", "c") }, Now);
  QCOMPARE(chat.messages("DL0XYZ").first().sequence, quint32(1));
  QVERIFY(nullptr == chat.message(a.id));
  // Gone from the radio, kept here
  chat.merge({}, Now);
  QCOMPARE(chat.messages("DL0XYZ").first().sequence, quint32(0));
  // One being sent cannot be deleted
  const quint32 id = chat.addOutgoing("DL0XYZ", "d", Now);
  QVERIFY(! chat.removable().contains(id));
  chat.setStatus(id, "failed");
  QVERIFY(chat.removable("DL0XYZ").contains(id));
  QVERIFY(chat.remove(chat.removable()));
  QVERIFY(chat.conversations().isEmpty());
}

void
OpenRTXChatTest::testJson() {
  OpenRTXChat chat, copy;
  auto a = info(1, false, "DL0XYZ", "DB2OE", QString::fromUtf8("Grüße\n73").toUtf8(), "received", true);
  a.time = Now;
  a.via = "M17-DEU C";
  chat.merge({ a, info(2, true, "DB2OE", "ECHO", "QRV?", "echoed") }, Now);
  quint32 id = chat.addOutgoing("DL0XYZ", "x", Now);
  QVERIFY(copy.fromJson(chat.toJson()));
  QCOMPARE(copy.messages("DL0XYZ").size(), 2);
  auto m = copy.messages("DL0XYZ").first();
  QCOMPARE(m.text, QString::fromUtf8("Grüße\n73"));
  QCOMPARE(m.time, Now);
  QCOMPARE(m.added, Now);
  QCOMPARE(m.via, QString("M17-DEU C"));
  QVERIFY(! m.seen);
  QCOMPARE(copy.messages("ECHO").first().status, QString("echoed"));
  // Nobody knows how sending ended
  QCOMPARE(chat.message(id)->status, QString("queued"));
  QCOMPARE(copy.messages("DL0XYZ").last().status, QString("unknown"));
  // The radio list is recognised again
  copy.merge({ a, info(2, true, "DB2OE", "ECHO", "QRV?", "echoed") }, Now);
  QCOMPARE(copy.messages("DL0XYZ").size(), 2);
  QCOMPARE(copy.messages("ECHO").size(), 1);

  QVERIFY(! copy.fromJson("{}"));
  QVERIFY(! copy.fromJson("garbage"));
  QCOMPARE(copy.messages("DL0XYZ").size(), 2);
}

void
OpenRTXChatTest::testNeedsUpdate() {
  QVERIFY(OpenRTXChatLink::needsUpdate(info(1, true, "DB2OE", "ALL", "a", "sending"), false));
  QVERIFY(! OpenRTXChatLink::needsUpdate(info(1, true, "DB2OE", "ALL", "a", "sent"), true));
  QVERIFY(OpenRTXChatLink::needsUpdate(info(1, true, "DB2OE", "ECHO", "a", "sent"), false));
  QVERIFY(! OpenRTXChatLink::needsUpdate(info(1, true, "DB2OE", "ECHO", "a", "echoed"), false));
  auto rx = info(1, false, "DL0XYZ", "ALL", "a", "received", true);
  QVERIFY(! OpenRTXChatLink::needsUpdate(rx, false));
  QVERIFY(OpenRTXChatLink::needsUpdate(rx, true));
}

QTEST_GUILESS_MAIN(OpenRTXChatTest)
