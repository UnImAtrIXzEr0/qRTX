#ifndef MAINWINDOW_HH
#define MAINWINDOW_HH

#include <QMainWindow>

class Config;
class GeneralSettingsView;
class RadioIDListView;
class RoamingZoneListView;
class ExtensionView;
namespace Ui {
  class MainWindow;
}


class MainWindow: public QMainWindow
{
  Q_OBJECT

public:
  explicit MainWindow(Config *config, QWidget *parent=nullptr);

public slots:
  /** Shows or hides the DMR tabs according to the settings. */
  void updateFeatureVisibility();

protected slots:
  /** Updates the counters in the page headers. */
  void updateCounts();
  /** Shows whether a radio running OpenRTX is connected. */
  void updateRadioStatus();

protected:
  void closeEvent(QCloseEvent *event);
  QWidget *createToolsView();

private:
  Ui::MainWindow *ui;
  GeneralSettingsView *_generalSettings;
  RadioIDListView *_radioIdTab;
  RoamingZoneListView *_roamingZoneList;
  ExtensionView *_extensionView;
  /** Tabs only shown with "Show DMR features". */
  QList<class QTreeWidgetItem *> _dmrNavItems;
  Config *_config;
  class QTreeWidget *_nav;
  class QTreeWidgetItem *_channelItem, *_zoneItem, *_contactItem;
  class PageFrame *_channelPage, *_zonePage, *_contactPage;
  class DeviceSettingsView *_deviceSettings;
  class QLabel *_radioStatus;
  QWidget *_zoneTab;
  class ChannelListView *_channelList;
  class ContactListView *_contactList;
};

#endif // MAINWINDOW_HH
