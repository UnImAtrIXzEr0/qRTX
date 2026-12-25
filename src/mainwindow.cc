#include "mainwindow.hh"
#include "ui_mainwindow.h"
#include <QCloseEvent>
#include <QDateTime>
#include <algorithm>
#include <QMessageBox>
#include <QStyleHints>

#include "settings.hh"
#include "logger.hh"
#include "application.hh"

#include "channellistview.hh"
#include "contactlistview.hh"
#include "extensionview.hh"
#include "generalsettingsview.hh"
#include "grouplistsview.hh"
#include "positioningsystemlistview.hh"
#include "radioidlistview.hh"
#include "roamingchannellistview.hh"
#include "roamingzonelistview.hh"
#include "satellitedatabase.hh"
#include "scanlistsview.hh"
#include "talkgroupdatabase.hh"
#include "task_progress.hh"
#include "task_progress_view.hh"
#include "zonelistview.hh"
#include "devicesettingsview.hh"
#include "qrtxui.hh"
#include "messagetemplatesview.hh"
#include "openrtx_xmodem.hh"
#include "testreportdialog.hh"
#include "livevaluesdialog.hh"
#include "lastheardview.hh"
#include "m17chatview.hh"
#include "usbaccess.hh"
#include "shortcuts.hh"
#include "logwindow.hh"
#include "selfupdate.hh"
#include "updatenotice.hh"
#include "config.hh"
#include "contact.hh"
#include "userdatabase.hh"
#include "repeaterdatabase.hh"
#include <QTreeWidget>
#include <QTabBar>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QHBoxLayout>
#include <QGridLayout>

MainWindow::MainWindow(Config *config, QWidget *parent)
  : QMainWindow(parent), ui(new Ui::MainWindow), _config(config)
{
  ui->setupUi(this);
  auto app = qobject_cast<Application*>(QApplication::instance());

  Settings settings;
  logDebug() << "Create main window using icon theme '" << QIcon::themeName() << "'.";

  auto progress = new TaskProgressListView();
  progress->setObjectName("progress");
  ui->statusbar->addPermanentWidget(progress);

  // Tool bar: brand, the radio transfers first (most used), then the codeplug file.
  const QColor frameIcon("#dfe5eb");
  ui->actionDownload->setIcon(qrtxIcon("read", frameIcon, Qt::white));
  ui->actionUpload->setIcon(qrtxIcon("write", Qt::white));
  ui->actionNewCodeplug->setIcon(qrtxIcon("new", frameIcon, Qt::white));
  ui->actionOpenCodeplug->setIcon(qrtxIcon("open", frameIcon, Qt::white));
  ui->actionSaveCodeplug->setIcon(qrtxIcon("save", frameIcon, Qt::white));
  ui->actionSettings->setIcon(qrtxIcon("settings", frameIcon, Qt::white));
  ui->actionDownload->setIconText(tr("Read"));
  ui->actionUpload->setIconText(tr("Write"));
  ui->actionNewCodeplug->setIconText(tr("New"));
  ui->actionOpenCodeplug->setIconText(tr("Open"));
  ui->actionSaveCodeplug->setIconText(tr("Save"));
  ui->actionSettings->setIconText(tr("Preferences"));
  ui->actionSettings->setShortcut(QKeySequence::Preferences);
  ui->toolBar->clear();
  ui->toolBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  ui->toolBar->setIconSize(QSize(20, 20));
  ui->toolBar->setMovable(false);
  ui->toolBar->setFloatable(false);
  ui->toolBar->setContextMenuPolicy(Qt::PreventContextMenu);
  {
    auto brand = new QWidget();
    auto bl = new QHBoxLayout(brand);
    bl->setContentsMargins(4, 0, 18, 0);
    bl->setSpacing(8);
    auto logo = new QLabel();
    logo->setPixmap(QIcon(":/branding/qrtx-64.png").pixmap(28, 28));
    auto texts = new QVBoxLayout(); texts->setSpacing(0);
    auto name = new QLabel("qRTX"); name->setObjectName("brandLabel");
    name->setStyleSheet("padding: 0px;");
    auto sub = new QLabel(tr("OpenRTX CPS")); sub->setObjectName("brandSub");
    texts->addWidget(name); texts->addWidget(sub);
    bl->addWidget(logo); bl->addLayout(texts);
    ui->toolBar->addWidget(brand);
  }
  ui->toolBar->addAction(ui->actionDownload);
  ui->toolBar->addAction(ui->actionUpload);
  if (QWidget *w = ui->toolBar->widgetForAction(ui->actionUpload))
    w->setObjectName("primaryAction");
  ui->toolBar->addSeparator();
  ui->toolBar->addAction(ui->actionNewCodeplug);
  ui->toolBar->addAction(ui->actionOpenCodeplug);
  ui->toolBar->addAction(ui->actionSaveCodeplug);

  ui->actionImport->setIcon(QIcon::fromTheme("document-import"));
  ui->actionRefreshCallsignDB->setIcon(QIcon::fromTheme("document-download"));
  ui->actionRefreshTalkgroupDB->setIcon(QIcon::fromTheme("document-download"));
  ui->actionRefreshOrbitalElements->setIcon(QIcon::fromTheme("document-download"));
  ui->actionWriteSatellites->setIcon(QIcon::fromTheme("device-write-satellites"));
  ui->actionEditSatellites->setIcon(QIcon::fromTheme("edit-satellites"));

  connect(ui->actionNewCodeplug, SIGNAL(triggered()), app, SLOT(newCodeplug()));
  connect(ui->actionOpenCodeplug, SIGNAL(triggered()), app, SLOT(loadCodeplug()));
  connect(ui->actionSaveCodeplug, SIGNAL(triggered()), app, SLOT(saveCodeplug()));
  connect(ui->actionImport, SIGNAL(triggered()), app, SLOT(importCodeplug()));
  connect(ui->actionQuit, SIGNAL(triggered()), this, SLOT(close()));
  connect(ui->actionAbout, SIGNAL(triggered()), app, SLOT(showAbout()));
  connect(ui->actionSettings, SIGNAL(triggered()), app, SLOT(showSettings()));
  connect(ui->actionHelp, SIGNAL(triggered()), app, SLOT(showHelp()));

  // The DMR databases (callsigns, talk groups, satellites) are only created when used, so a
  // radio running OpenRTX never downloads or loads them.
  connect(ui->actionRefreshCallsignDB, &QAction::triggered, [app, progress]() {
    progress->addTask(app->user()->download());
  });
  connect(ui->actionRefreshTalkgroupDB, &QAction::triggered, [app, progress]() {
    progress->addTask(app->talkgroup()->download());
  });
  connect(ui->actionRefreshOrbitalElements, &QAction::triggered, this, [this, app]() {
    SatelliteDatabase *sat = app->satellite();
    connect(sat, &SatelliteDatabase::error, this, [this](const QString &msg) {
      this->ui->statusbar->showMessage(tr("Cannot update orbital elements: %1").arg(msg), 10000);
    }, Qt::UniqueConnection);
    sat->update();
  });
  connect(ui->actionUploadCallsignDB, SIGNAL(triggered()), app, SLOT(uploadCallsignDB()));

  connect(app->repeater(), &RepeaterDatabase::error, this, [this](const QString &msg) {
    this->ui->statusbar->showMessage(msg);
  }, Qt::QueuedConnection);

  connect(ui->actionEditSatellites, SIGNAL(triggered()), app, SLOT(editSatellites()));
  connect(ui->actionDetectDevice, SIGNAL(triggered()), app, SLOT(detectRadio()));
  connect(ui->actionVerifyCodeplug, SIGNAL(triggered()), app, SLOT(verifyCodeplug()));
  connect(ui->actionDownload, SIGNAL(triggered()), app, SLOT(downloadCodeplug()));
  connect(ui->actionFullBackup, SIGNAL(triggered()), app, SLOT(fullDeviceBackup()));
  connect(ui->actionRestoreBackup, SIGNAL(triggered()), app, SLOT(restoreDeviceBackup()));
  connect(ui->actionCleanUpLegacy, SIGNAL(triggered()), app, SLOT(cleanUpLegacyData()));
  _testReportAction = new QAction(tr("Create Test Report..."), this);
  _testReportAction->setToolTip(tr("Report how the firmware works on your radio."));
  connect(_testReportAction, &QAction::triggered, this, [this]() {
    TestReportDialog dialog(this);
    dialog.exec();
  });
  _liveValuesAction = new QAction(tr("Live Values..."), this);
  _liveValuesAction->setToolTip(tr("Show and log RSSI, battery, temperature and other values of "
                                   "the radio."));
  connect(_liveValuesAction, &QAction::triggered, this, [this]() {
    LiveValuesDialog dialog(this);
    dialog.exec();
  });
  _lastHeardAction = new QAction(tr("M17 Last Heard..."), this);
  _lastHeardAction->setToolTip(tr("Read the M17 transmissions the radio received, save them as "
                                  "CSV or clear the list."));
  connect(_lastHeardAction, &QAction::triggered, this, [this]() {
    LastHeardDialog dialog(this);
    dialog.exec();
  });
  _smsAction = new QAction(tr("M17 Messages"), this);
  _smsAction->setToolTip(tr("Read the messages on the radio, send M17 text messages through it and follow their state."));
  connect(_smsAction, &QAction::triggered, this, [this]() { _nav->setCurrentItem(_chatItem); });
  // Radio menu, in the order of the navigation: codeplug transfer, activity, maintenance, setup.
  // Verify is part of Write to Radio and the radio card in the navigation shows the connected
  // radio, so neither has an entry of its own.
  ui->menuDevice->clear();
  ui->menuDevice->addAction(ui->actionDownload);
  ui->menuDevice->addAction(ui->actionUpload);
  ui->menuDevice->addSeparator();
  ui->menuDevice->addAction(_smsAction);
  ui->menuDevice->addAction(_lastHeardAction);
  ui->menuDevice->addAction(_liveValuesAction);
  ui->menuDevice->addSeparator();
  ui->menuDevice->addAction(ui->actionUpdateFirmware);
  ui->menuDevice->addAction(ui->actionFirmwareLibrary);
  ui->menuDevice->addAction(ui->actionFullBackup);
  ui->menuDevice->addAction(ui->actionRestoreBackup);
  ui->menuDevice->addAction(ui->actionCleanUpLegacy);
  ui->menuDevice->addSeparator();
  ui->menuDevice->addAction(_testReportAction);
  ui->menuDevice->addAction(ui->actionUsbAccess);
  _dmrMenuSeparator = ui->menuDevice->addSeparator();
  ui->menuDevice->addAction(ui->actionUploadCallsignDB);
  ui->menuDevice->addAction(ui->actionWriteSatellites);
  connect(ui->actionUpdateFirmware, SIGNAL(triggered()), app, SLOT(updateFirmware()));
  connect(ui->actionFirmwareLibrary, SIGNAL(triggered()), app, SLOT(showFirmwareLibrary()));
  connect(ui->actionUsbAccess, &QAction::triggered, this, [this]() { UsbAccess::showDialog(this); });
  connect(ui->actionShortcuts, &QAction::triggered, this, [this]() { Shortcuts::showDialog(this); });
  ui->actionShortcuts->setVisible(Shortcuts::supported());
  connect(ui->actionCheckUpdates, &QAction::triggered, this, [this]() { SelfUpdate::checkForUpdates(this); });
  connect(ui->actionLog, &QAction::triggered, this, [this]() { LogWindow::showWindow(this); });
  connect(ui->actionUpload, SIGNAL(triggered()), app, SLOT(uploadCodeplug()));
  connect(ui->actionWriteSatellites, SIGNAL(triggered()), app, SLOT(uploadSatellites()));

  /* Navigation on the left instead of tabs, grouped like the menu of the OpenRTX firmware
   * (DB2OE edition): the radio itself, the memory (channels, memory banks, reflectors), then
   * maintenance. DMR and TyT specific pages only appear with "Show DMR features". The pages
   * stay in the tab widget, its tab bar is hidden. */
  ui->tabs->tabBar()->hide();
  ui->tabs->setDocumentMode(true);

  _deviceSettings = new DeviceSettingsView();
  auto devicePage = new PageFrame(tr("Device Settings"),
      tr("Callsign, display, radio, M17 and audio settings of the radio. They are exchanged with the radio "
         "directly and take effect right away, independent of the codeplug."), _deviceSettings);
  {
    auto read = new QPushButton(qrtxIcon("read", QColor("#3c4853")), tr("Read from Radio"));
    auto write = new QPushButton(qrtxIcon("write", Qt::white), tr("Write to Radio"));
    write->setObjectName("primary");
    auto exportProfile = new QPushButton(tr("Save Profile..."));
    exportProfile->setToolTip(tr("Save these settings to a file, e.g. for another radio."));
    auto importProfile = new QPushButton(tr("Load Profile..."));
    importProfile->setToolTip(tr("Load settings from a file into this page. Write to Radio "
                                 "sends them."));
    devicePage->addHeaderWidget(exportProfile);
    devicePage->addHeaderWidget(importProfile);
    devicePage->addHeaderWidget(read);
    devicePage->addHeaderWidget(write);
    connect(exportProfile, &QPushButton::clicked, _deviceSettings,
            &DeviceSettingsView::exportProfile);
    connect(importProfile, &QPushButton::clicked, _deviceSettings,
            &DeviceSettingsView::importProfile);
    connect(read, &QPushButton::clicked, _deviceSettings, &DeviceSettingsView::readFromRadio);
    connect(write, &QPushButton::clicked, _deviceSettings, &DeviceSettingsView::writeToRadio);
    connect(_deviceSettings, &DeviceSettingsView::message, this, [this](const QString &msg) {
      ui->statusbar->showMessage(msg, 8000);
    });
  }

  _channelList = new ChannelListView(config);
  _channelPage = new PageFrame(tr("Channels"),
      tr("Memory channels of the radio: frequency, repeater offset and mode. "
         "Double-click a channel to edit it."), _channelList);
  {
    auto multi = new QPushButton(qrtxIcon("channels", QColor("#3c4853")), tr("Create Multiple..."));
    multi->setToolTip(tr("Create a range of channels at once."));
    _channelPage->addHeaderWidget(multi);
    connect(multi, &QPushButton::clicked, _channelList, &ChannelListView::onCreateMultiple);
  }
  _zoneTab = new ZoneListView(config);
  _zonePage = new PageFrame(tr("Memory Banks"),
      tr("Groups of channels. On the radio, select a bank under Memory Banks, the channel knob "
         "then only steps through its channels. \"Device Memory\" holds the channels saved on "
         "the radio with Save Channel."), _zoneTab);
  _contactList = new ContactListView(config);
  _contactPage = new PageFrame(tr("Destinations"),
      tr("Destinations menu on the radio: Reflectors (also on F1 held + "
         "channel knob) and Stations (callsigns), up to 64. UNLINK, INFO, ECHO are built in."), _contactList);
  {
    auto directory = new QPushButton(qrtxIcon("globe", Qt::white), tr("Reflector Directory..."));
    directory->setObjectName("primary");
    directory->setToolTip(tr("Pick reflectors from the public M17 reflector list."));
    _contactPage->addHeaderWidget(directory);
    connect(directory, &QPushButton::clicked, _contactList, &ContactListView::onAddReflector);
    auto station = new QPushButton(tr("Add Station..."));
    station->setToolTip(tr("Add a callsign as destination (tab Stations on the radio)."));
    _contactPage->addHeaderWidget(station);
    connect(station, &QPushButton::clicked, _contactList, &ContactListView::onAddStation);
    _stationButton = station;
  }
  auto templatesView = new MessageTemplatesView(config);
  auto templatesPage = new PageFrame(tr("Message Templates"),
      tr("Texts to pick on the radio when writing an M17 message."), templatesView);
  templatesPage->addHeaderWidget(templatesView->addButton());
  _chat = new M17ChatView(config);
  auto chatPage = new PageFrame(tr("M17 Messages"),
      tr("Text messages received and sent by the radio. This computer keeps the history."), _chat);
  {
    auto start = new QPushButton(qrtxIcon("message", Qt::white), tr("New Message..."));
    start->setObjectName("primary");
    chatPage->addHeaderWidget(start);
    connect(start, &QPushButton::clicked, _chat, &M17ChatView::newMessage);
    connect(_chat, &M17ChatView::unreadChanged, this, &MainWindow::updateUnread);
  }
  auto stationPage = new PageFrame(tr("Activity"),
      tr("The stations the radio heard and its live values. Each opens a window that talks to the "
         "connected radio."), createStationView());
  auto toolsPage = new PageFrame(tr("Maintenance"),
      tr("Firmware, backups and clean-up of a radio running OpenRTX."), createToolsView());

  QWidget *positioning = new PositioningSystemListView(config);
  _radioIdTab = new RadioIDListView(config);
  _generalSettings = new GeneralSettingsView(config);
  QWidget *groupLists = new GroupListsView(config), *scanLists = new ScanListsView(config),
      *roamingChannels = new RoamingChannelListView(config);
  _roamingZoneList = new RoamingZoneListView(config);
  _extensionView = new ExtensionView();
  _extensionView->setObject(config, config);

  // Navigation panel
  _nav = new QTreeWidget();
  _nav->setObjectName("nav");
  _nav->setHeaderHidden(true);
  _nav->setRootIsDecorated(false);
  _nav->setIndentation(0);
  _nav->setIconSize(QSize(20, 20));
  _nav->setFocusPolicy(Qt::NoFocus);
  _nav->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  const QColor navIcon("#9aa7b4");
  auto section = [this](const QString &title) {
    auto item = new QTreeWidgetItem(_nav, QStringList(title.toUpper()));
    item->setFlags(Qt::ItemIsEnabled);
    QFont f = item->font(0); f.setPointSizeF(7.5); f.setBold(true); f.setLetterSpacing(QFont::AbsoluteSpacing, 1.2);
    item->setFont(0, f);
    item->setForeground(0, QColor("#7d8a97"));
    item->setSizeHint(0, QSize(0, 30));
    return item;
  };
  auto page = [this, &navIcon](const QString &title, const QString &icon, QWidget *widget) {
    int idx = ui->tabs->addTab(widget, title);
    auto item = new QTreeWidgetItem(_nav, QStringList(title));
    item->setIcon(0, qrtxIcon(icon, navIcon, Qt::white));
    item->setData(0, Qt::UserRole, idx);
    return item;
  };
  section(tr("Radio"));
  page(tr("Device Settings"), "device", devicePage);
  _chatItem = page(tr("M17 Messages"), "message", chatPage);
  updateUnread();
  page(tr("Activity"), "station", stationPage);
  section(tr("Memory"));
  _channelItem = page(tr("Channels"), "channels", _channelPage);
  _zoneItem = page(tr("Memory Banks"), "banks", _zonePage);
  _contactItem = page(tr("Destinations"), "reflectors", _contactPage);
  page(tr("Message Templates"), "message", templatesPage);
  section(tr("Tools"));
  page(tr("Maintenance"), "firmware", toolsPage);
  _dmrNavItems.append(section(tr("DMR and TyT")));
  _dmrNavItems.append(page(tr("General Settings"), "grid", _generalSettings));
  _dmrNavItems.append(page(tr("Radio IDs"), "grid", _radioIdTab));
  _dmrNavItems.append(page(tr("GPS / APRS"), "grid", positioning));
  _dmrNavItems.append(page(tr("Group Lists"), "grid", groupLists));
  _dmrNavItems.append(page(tr("Scan Lists"), "grid", scanLists));
  _dmrNavItems.append(page(tr("Roaming Channels"), "grid", roamingChannels));
  _dmrNavItems.append(page(tr("Roaming Zones"), "grid", _roamingZoneList));
  _dmrNavItems.append(page(tr("Extensions"), "grid", _extensionView));
  connect(_nav, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
    if (item && item->data(0, Qt::UserRole).isValid())
      ui->tabs->setCurrentIndex(item->data(0, Qt::UserRole).toInt());
  });

  // Radio status at the bottom of the navigation: is a radio running OpenRTX connected?
  auto card = new QFrame(); card->setObjectName("radioCard");
  auto cl = new QVBoxLayout(card);
  cl->setContentsMargins(16, 12, 16, 14);
  cl->setSpacing(3);
  auto cardTitle = new QLabel(tr("RADIO")); cardTitle->setObjectName("radioCardTitle");
  _radioStatus = new QLabel(); _radioStatus->setObjectName("radioCardText");
  _radioStatus->setTextFormat(Qt::RichText);
  cl->addWidget(cardTitle);
  cl->addWidget(_radioStatus);

  auto navPanel = new QWidget(); navPanel->setObjectName("navPanel");
  navPanel->setAttribute(Qt::WA_StyledBackground, true);
  navPanel->setFixedWidth(220);
  auto nl = new QVBoxLayout(navPanel);
  nl->setContentsMargins(0, 0, 0, 0);
  nl->setSpacing(0);
  nl->addWidget(_nav, 1);
  nl->addWidget(card);

  auto central = new QWidget();
  auto hl = new QHBoxLayout(central);
  hl->setContentsMargins(0, 0, 0, 0);
  hl->setSpacing(0);
  hl->addWidget(navPanel);
  _updateNotice = new UpdateNotice();
  connect(_updateNotice, &UpdateNotice::installQrtx, this, [this]() { SelfUpdate::checkForUpdates(this); });
  connect(_updateNotice, &UpdateNotice::showFirmware, ui->actionFirmwareLibrary, &QAction::trigger);
  auto content = new QVBoxLayout();
  content->setSpacing(0);
  content->addWidget(_updateNotice);
  content->addWidget(ui->tabs, 1);
  hl->addLayout(content, 1);
  QWidget *old = takeCentralWidget();
  setCentralWidget(central);
  old->deleteLater();

  auto poll = new QTimer(this);
  connect(poll, &QTimer::timeout, this, &MainWindow::updateRadioStatus);
  poll->start(2000);
  updateRadioStatus();

  connect(config, &ConfigItem::modified, this, &MainWindow::updateCounts);
  updateCounts();
  updateFeatureVisibility();
  _nav->setCurrentItem(_channelItem);

  restoreGeometry(settings.windowState(objectName()));

  connect(config, &ConfigItem::modified, [this, config]() {
    this->setWindowModified(config->isModified());
  });
}


void
MainWindow::updateFeatureVisibility() {
  bool dmr = Settings().showDMRFeatures();
  _channelList->updateFeatureVisibility();
  _updateNotice->settingsChanged();
  _contactList->updateFeatureVisibility();
  foreach (QTreeWidgetItem *item, _dmrNavItems)
    item->setHidden(! dmr);
  // With DMR features, the lists hold contacts and zones of any radio.
  QString contacts = dmr ? tr("Contacts") : tr("Destinations");
  _contactItem->setText(0, contacts);
  _contactPage->setTitle(contacts);
  _contactPage->setSubtitle(dmr ? tr("DMR, DTMF and M17 contacts.")
      : tr("Destinations menu on the radio: Reflectors (also on F1 held + "
           "channel knob) and Stations (callsigns), up to 64. UNLINK, INFO, ECHO are built in."));
  if (_stationButton)
    _stationButton->setVisible(! dmr);
  QString zones = dmr ? tr("Zones") : tr("Memory Banks");
  _zoneItem->setText(0, zones);
  _zonePage->setTitle(zones);
  // Callsign/talk group databases and satellites are written to DMR radios only.
  ui->menuDatabases->menuAction()->setVisible(dmr);
  ui->actionUploadCallsignDB->setVisible(dmr);
  ui->actionWriteSatellites->setVisible(dmr);
  if (_dmrMenuSeparator)
    _dmrMenuSeparator->setVisible(dmr);
  if (_nav->currentItem() && _nav->currentItem()->isHidden())
    _nav->setCurrentItem(_channelItem);
}

void
MainWindow::updateCounts() {
  _channelPage->setBadge(QString::number(_config->channelList()->count()));
  _zonePage->setBadge(QString::number(_config->zones()->count()));
  int m17 = 0;
  for (int i=0; i<_config->contacts()->count(); i++)
    if (_config->contacts()->get(i)->is<M17Contact>())
      m17++;
  _contactPage->setBadge(Settings().showDMRFeatures()
                         ? QString::number(_config->contacts()->count())
                         : QString("%1 / 64").arg(m17));
}

void
MainWindow::updateUnread() {
  const int unread = _chat->unread();
  _chatItem->setText(0, unread ? tr("M17 Messages (%1)").arg(unread) : tr("M17 Messages"));
  QFont f = _chatItem->font(0);
  f.setBold(unread > 0);
  _chatItem->setFont(0, f);
}

void
MainWindow::checkForUpdates() {
  _updateNotice->start();
}

void
MainWindow::updateRadioStatus() {
  QList<USBDeviceDescriptor> ports = OpenRTXXModemInterface::detect();
  if (ports.isEmpty()) {
    _probed = false; _probedPort.clear(); _probedIdent.clear();
    _chat->setRadio(QString(), QString());
    _updateNotice->setRadio(QString());
    ui->actionDownload->setEnabled(true);
    ui->actionUpload->setEnabled(true);
    _radioStatus->setText(tr("<span style='color:#6b7783'>&#9679;</span>&nbsp; Not connected"));
    _radioStatus->setToolTip(QString());
    return;
  }

  // Ask newly connected devices once who they are. Never while a job uses the port (or just
  // released it, the radio restarts after each transfer). Other devices (e.g. a tinySA) use the
  // same USB ID, so every port is asked until one answers as OpenRTX.
  QStringList names;
  foreach (const USBDeviceDescriptor &p, ports)
    names.append(p.device().toString());
  std::sort(names.begin(), names.end());
  QString port = names.join(",");
  // The message page asks the radio all the time: stop it if the devices changed, else the port
  // never counts as idle and the new ones are not asked.
  if (port != _probedPort)
    _chat->setRadio(QString(), QString());
  // A port that did not answer (radio still starting, menu open) is asked again every 10 s.
  bool retry = _probed && _probedIdent.isEmpty()
      && (QDateTime::currentMSecsSinceEpoch() - _probedAt > 10000);
  if (((! _probed) || retry || (port != _probedPort))
      && (! OpenRTXXModemInterface::recentlyBusy(8000))) {
    USBDeviceDescriptor found;
    // Runs in the user interface: do not wait for a port that another program uses.
    OpenRTXXModemInterface::findRadio(found, _probedIdent, 500, 0);
    _radioPort = found.device().toString();
    _probedPort = port;
    _probedAt = QDateTime::currentMSecsSinceEpoch();
    _probed = true;
  }

  if (! _probed) {
    _radioStatus->setText(tr("<span style='color:#6b7783'>&#9679;</span>&nbsp; Checking radio..."));
    return;
  }
  auto compat = OpenRTXXModemInterface::compatibility(_probedIdent);
  // A device that is known to be unsuitable cannot be read or written at all. A port that did not
  // answer is not locked: Read and Write ask again and say what is wrong.
  bool ok = (OpenRTXXModemInterface::Compatibility::Supported == compat)
      || (OpenRTXXModemInterface::Compatibility::NoAnswer == compat);
  if ((OpenRTXXModemInterface::Compatibility::Supported == compat) && (port == _probedPort))
    _chat->setRadio(_radioPort, _probedIdent);
  else
    _chat->setRadio(QString(), QString());
  _updateNotice->setRadio(OpenRTXXModemInterface::Compatibility::Supported == compat
                          ? _probedIdent : QString());
  ui->actionDownload->setEnabled(ok);
  ui->actionUpload->setEnabled(ok);
  _radioStatus->setToolTip(OpenRTXXModemInterface::compatibilityText(compat, _probedIdent));
  if (OpenRTXXModemInterface::Compatibility::Supported == compat) {
    QStringList t = _probedIdent.split(' ', Qt::SkipEmptyParts);
    // Name the radio that answered: the DM-1701 is supported too.
    _radioStatus->setText(tr("<span style='color:#3ecf6e'>&#9679;</span>&nbsp; %1, OpenRTX %2")
                          .arg(OpenRTXXModemInterface::platformDisplayName(t.value(1)).toHtmlEscaped(),
                               t.value(2).toHtmlEscaped()));
  } else if (OpenRTXXModemInterface::Compatibility::NoAnswer == compat) {
    _radioStatus->setText(tr("<span style='color:#e0a030'>&#9679;</span>&nbsp; Radio does not answer (%1)")
                          .arg(names.join(", ").toHtmlEscaped()));
  } else if (OpenRTXXModemInterface::Compatibility::FirmwareTooOld == compat) {
    _radioStatus->setText(tr("<span style='color:#e0a030'>&#9679;</span>&nbsp; Firmware too old, locked"));
  } else {
    _radioStatus->setText(tr("<span style='color:#e5484d'>&#9679;</span>&nbsp; Unsupported device, locked"));
  }
}

/** A tool card on the Activity and Maintenance pages: icon, title, text and a button that
 * triggers the action. */
struct ToolCard { QAction *action; QString icon, title, text; };

static QWidget *
createCardGrid(const QList<ToolCard> &tools) {
  auto w = new QWidget();
  auto grid = new QGridLayout(w);
  grid->setContentsMargins(0, 0, 0, 0);
  grid->setSpacing(16);
  int i = 0;
  foreach (ToolCard t, tools) {
    auto card = new QFrame(); card->setObjectName("card");
    auto l = new QHBoxLayout(card);
    l->setContentsMargins(18, 16, 18, 16);
    l->setSpacing(14);
    auto icon = new QLabel();
    icon->setPixmap(qrtxIcon(t.icon, QColor("#c8161d")).pixmap(32, 32));
    icon->setAlignment(Qt::AlignTop);
    auto texts = new QVBoxLayout(); texts->setSpacing(4);
    auto title = new QLabel(t.title); title->setObjectName("cardTitle");
    auto text = new QLabel(t.text); text->setObjectName("cardHint"); text->setWordWrap(true);
    texts->addWidget(title); texts->addWidget(text); texts->addStretch(1);
    auto button = new QPushButton(QObject::tr("Open..."));
    QObject::connect(button, &QPushButton::clicked, t.action, &QAction::trigger);
    l->addWidget(icon); l->addLayout(texts, 1); l->addWidget(button, 0, Qt::AlignVCenter);
    grid->addWidget(card, i/2, i%2);
    i++;
  }
  grid->setColumnStretch(0, 1);
  grid->setColumnStretch(1, 1);
  grid->setRowStretch((i+1)/2, 1);
  return w;
}

QWidget *
MainWindow::createStationView() {
  return createCardGrid({
    { _lastHeardAction, "reflectors", tr("M17 Last Heard"),
      tr("The M17 stations the radio received: time, duration, signal and destination. Save "
         "the list as CSV or clear it.") },
    { _liveValuesAction, "station", tr("Live Values"),
      tr("Show and log RSSI, battery, temperature and other values of the radio, e.g. for "
         "a battery curve.") } });
}

QWidget *
MainWindow::createToolsView() {
  return createCardGrid({
    { ui->actionUpdateFirmware, "firmware", tr("Update Firmware"),
      tr("Write a new OpenRTX firmware to the radio. The firmware on the radio is saved first.") },
    { ui->actionFirmwareLibrary, "globe", tr("Firmware Library"),
      tr("Download releases, keep saved firmware, restore an older version.") },
    { ui->actionFullBackup, "backup", tr("Full Device Backup"),
      tr("Save the complete flash memory and the calibration of the radio.") },
    { ui->actionRestoreBackup, "backup", tr("Restore Device Backup"),
      tr("Write a full backup back to the same radio. The current state is saved first.") },
    { ui->actionCleanUpLegacy, "banks", tr("Clean Up Legacy Data"),
      tr("Remove the old TyT codeplug and DMR database. A full backup is saved first.") },
    { _testReportAction, "check", tr("Create Test Report"),
      tr("Tell us how the firmware works on your radio: model, firmware, hardware info and "
         "a short checklist, ready to paste.") },
    { ui->actionUsbAccess, "device", tr("USB Access"),
      tr("Set up this computer for the radio: udev rules (Linux) or the WinUSB driver for "
         "firmware updates (Windows). No extra tools needed.") } });
}

void
MainWindow::closeEvent(QCloseEvent *event) {
  if (qobject_cast<Application*>(Application::instance())->isModified()) {
    if (QMessageBox::Ok != QMessageBox::question(nullptr, tr("Unsaved changes to codeplug."),
                                                 tr("There are unsaved changes to the current codeplug. "
                                                    "These changes are lost if you proceed."),
                                                 QMessageBox::Cancel|QMessageBox::Ok,
                                                 QMessageBox::Cancel))
      event->ignore();
    return;
  }

  Settings().setWindowState(objectName(), saveGeometry());
  event->accept();
}
