#ifndef OPENRTX_SMS_TEST_HH
#define OPENRTX_SMS_TEST_HH

#include <QObject>

class OpenRTXSmsTest : public QObject
{
  Q_OBJECT

private slots:
  void testNormalize();
  void testAddCommands();
  void testDestination();
  void testState();
  void testErrors();
  void testList();
  void testInfo();
  void testRead();
};

#endif // OPENRTX_SMS_TEST_HH
