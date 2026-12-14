#ifndef TYTFIRMWARETEST_HH
#define TYTFIRMWARETEST_HH

#include <QObject>

class TyTFirmwareTest : public QObject
{
  Q_OBJECT

private slots:
  void testMatchesRadioTool();
  void testRoundTrip();
  void testRejectsBootloaderArea();
  void testFromFlashImage();
};

#endif // TYTFIRMWARETEST_HH
