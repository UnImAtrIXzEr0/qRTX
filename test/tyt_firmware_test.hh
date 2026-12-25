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
  void testPlanClassify();
  void testPlanFirmwareIdent();
  void testPlanCompare();
  void testDM1701();
  void testMD380();
};

#endif // TYTFIRMWARETEST_HH
