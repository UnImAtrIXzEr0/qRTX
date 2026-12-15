#ifndef BATTERYCHECK_TEST_HH
#define BATTERYCHECK_TEST_HH

#include <QObject>

class BatteryCheckTest : public QObject
{
  Q_OBJECT

private slots:
  void testParse();
  void testParseRejects();
  void testJudge();
  void testDescribe();
};

#endif // BATTERYCHECK_TEST_HH
