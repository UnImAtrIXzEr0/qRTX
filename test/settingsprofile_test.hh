#ifndef SETTINGSPROFILE_TEST_HH
#define SETTINGSPROFILE_TEST_HH

#include <QObject>

class SettingsProfileTest : public QObject
{
  Q_OBJECT

private slots:
  void testRoundTrip();
  void testPersonal();
  void testRejects();
};

#endif // SETTINGSPROFILE_TEST_HH
