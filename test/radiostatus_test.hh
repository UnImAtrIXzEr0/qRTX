#ifndef RADIOSTATUS_TEST_HH
#define RADIOSTATUS_TEST_HH

#include <QObject>

class RadioStatusTest : public QObject
{
  Q_OBJECT

private slots:
  void testParse();
  void testLongLine();
  void testParseRejects();
  void testFormat();
  void testCsv();
};

#endif // RADIOSTATUS_TEST_HH
