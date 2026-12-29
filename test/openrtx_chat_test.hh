#ifndef OPENRTX_CHAT_TEST_HH
#define OPENRTX_CHAT_TEST_HH

#include <QObject>

class OpenRTXChatTest : public QObject
{
  Q_OBJECT

private slots:
  void testConversationKey();
  void testMerge();
  void testRenumbered();
  void testEqualMessages();
  void testSend();
  void testSendAgain();
  void testUnread();
  void testRemove();
  void testRemoveSingle();
  void testJson();
  void testNeedsUpdate();
};

#endif // OPENRTX_CHAT_TEST_HH
