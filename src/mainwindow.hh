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

  /** Looks for a newer qRTX and firmware in the background. */
  void checkForUpdates();

public slots:
  /** Applies the preferences: DMR tabs, update notice. */
  void updateFeatureVisibility();

protected slots:
  /** Updates the counters in the page headers. */
  void updateCounts();
  /** Shows the number of new M17 messages in the navigation. */
  void updateUnread();
  /** Shows whether a radio running OpenRTX is connected. */
  void updateRadioStatus();

protected:
  void closeEvent(QCloseEvent *event);
  QWidget *createStationView();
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
  class QPushButton *_stationButton = nullptr;
  class DeviceSettingsView *_deviceSettings;
  class M17ChatView *_chat;
  class QTreeWidgetItem *_chatItem;
  class QLabel *_radioStatus;
  class UpdateNotice *_updateNotice;
  class QAction *_testReportAction = nullptr;
  class QAction *_liveValuesAction = nullptr;
  class QAction *_lastHeardAction = nullptr;
  class QAction *_smsAction = nullptr;
  class QAction *_dmrMenuSeparator = nullptr;
  /** Port of the radio last identified by the status card, its identification and whether it
   * was checked (the card only asks a radio once, when it appears). */
  QString _probedPort, _probedIdent;
  /** Port of the radio that answered. */
  QString _radioPort;
  bool _probed = false;
  qint64 _probedAt = 0;
  QWidget *_zoneTab;
  class ChannelListView *_channelList;
  class ContactListView *_contactList;
};

#endif // MAINWINDOW_HH
