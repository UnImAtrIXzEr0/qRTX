#include "openrtx_port_test.hh"
#include "openrtx_xmodem.hh"
#include <QTest>
#include <QElapsedTimer>
#include <QSerialPort>
#include <QThread>
#include <atomic>
#include <memory>
#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>

void
OpenRTXPortTest::initTestCase() {
  _master = posix_openpt(O_RDWR | O_NOCTTY);
  QVERIFY(_master >= 0);
  QCOMPARE(grantpt(_master), 0);
  QCOMPARE(unlockpt(_master), 0);
  _port = QString::fromLocal8Bit(ptsname(_master));

  QSerialPort port;
  port.setPortName(_port);
  if (! port.open(QIODevice::ReadWrite))
    QSKIP("Cannot open a pseudo terminal as serial port on this system.");
}

void
OpenRTXPortTest::cleanupTestCase() {
  if (_master >= 0)
    ::close(_master);
}

void
OpenRTXPortTest::testWaitsForBusyPort() {
  // Someone else has the port for a moment, e.g. a second qRTX asking for the identification.
  std::atomic<bool> taken(false);
  std::unique_ptr<QThread> other(QThread::create([&]() {
    QSerialPort port;
    port.setPortName(_port);
    taken = port.open(QIODevice::ReadWrite);
    QThread::msleep(700);
  }));
  other->start();
  QTRY_VERIFY(taken);

  ErrorStack err;
  OpenRTXXModemInterface dev(_port, err);
  QVERIFY2(dev.isOpen(), qPrintable(err.format()));
  other->wait();
}

void
OpenRTXPortTest::testBusyPortMessage() {
  QSerialPort other;
  other.setPortName(_port);
  QVERIFY(other.open(QIODevice::ReadWrite));

  // A poll does not wait.
  QElapsedTimer timer; timer.start();
  ErrorStack err;
  OpenRTXXModemInterface dev(_port, err, nullptr, 0);
  QVERIFY(! dev.isOpen());
  QVERIFY(timer.elapsed() < 1000);
  // The cause is the other program, not the access rights.
  QVERIFY2(err.format().contains("Another program is using the radio"), qPrintable(err.format()));
  QVERIFY2(! err.format().contains("udev"), qPrintable(err.format()));
}

void
OpenRTXPortTest::testMissingPortMessage() {
  // A port that is not there is no reason to wait.
  QElapsedTimer timer; timer.start();
  ErrorStack err;
  OpenRTXXModemInterface dev(QString("/dev/qrtx-no-such-port"), err);
  QVERIFY(! dev.isOpen());
  QVERIFY(timer.elapsed() < 1000);
  QVERIFY(! err.format().contains("Another program"));
}

void
OpenRTXPortTest::testTransferKeepsPollsAway() {
  QVERIFY(! OpenRTXXModemInterface::recentlyBusy(0));
  {
    OpenRTXXModemInterface::Transfer transfer;
    QVERIFY(OpenRTXXModemInterface::recentlyBusy(0));
    OpenRTXXModemInterface::BackgroundAccess access;
    QVERIFY(access.giveWay(0));
  }
  QVERIFY(! OpenRTXXModemInterface::recentlyBusy(0));
}

QTEST_GUILESS_MAIN(OpenRTXPortTest)
