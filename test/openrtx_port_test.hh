#ifndef OPENRTX_PORT_TEST_HH
#define OPENRTX_PORT_TEST_HH

#include <QObject>

/** Opening the serial port of the radio while another program uses it, with a pseudo terminal
 * in place of the radio. */
class OpenRTXPortTest : public QObject
{
  Q_OBJECT

private slots:
  void initTestCase();
  void cleanupTestCase();
  void testWaitsForBusyPort();
  void testBusyPortMessage();
  void testMissingPortMessage();
  void testTransferKeepsPollsAway();

private:
  int _master = -1;
  QString _port;
};

#endif // OPENRTX_PORT_TEST_HH
