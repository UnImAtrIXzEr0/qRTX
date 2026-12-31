#include "application.hh"
#include <QProgressDialog>
#include <QFileDialog>
#include <QMessageBox>
#include <QDialogButtonBox>
#include <QAbstractButton>
#include <QWindow>
#include <QDialog>
#include <QtUiTools>
#include <QDesktopServices>
#include <QTranslator>
#include <QProcess>
#include <QPushButton>
#include <QLocale>
#include <QFileInfo>
#include <QStandardPaths>
#include <QStyleFactory>
#include <QTextBrowser>
#include <QLabel>
#include <QPushButton>

#include "chirpformat.hh"
#include "codeplug.hh"
#include "config.h"
#include "build_info.h"
#include "shortcuts.hh"
#include "selfupdate.hh"
#include "firmwaredialog.hh"
#include "devicesettingsview.hh"
#include "legacycleanupdialog.hh"
#include "configmergedialog.hh"
#include "configmergevisitor.hh"
#include "deviceselectiondialog.hh"
#include "errormessageview.hh"
#include "generalsettingsview.hh"
#include "hearhamrepeatersource.hh"
#include "logger.hh"
#include "mainwindow.hh"
#include "radio.hh"
#include "openrtx_xmodem.hh"
#include "openrtx_uv390.hh"
#include "radiotransferdialog.hh"
#include "radioidrepeatersource.hh"
#include "radiolimits.hh"
#include "radioselectiondialog.hh"
#include "repeaterbooksource.hh"
#include "repeaterdatabase.hh"
#include "repeatermapsource.hh"
#include "satellitedatabase.hh"
#include "satellitedatabasedialog.hh"
#include "settings.hh"
#include "talkgroupdatabase.hh"
#include "task_progress.hh"
#include <QSettings>
#include <QDir>
#include <QDirIterator>
#include <QTimer>
#include <QDateTime>
#include <QFile>
#include "task_progress_view.hh"
#include "userdatabase.hh"
#include "verifydialog.hh"
#include "batterygate.hh"
#include "confirmdialog.hh"

/* Settings and data of an earlier install (as "qdmr") are taken over once, so that the radio
 * settings and the OpenRTX flash backups are not lost by the rename. */
void
Application::migrateFromQdmr() {
  // Earlier builds used the organisation "DM3MAT" (qdmr's). Paths and settings of those builds,
  // and of qdmr itself, are found by switching the organisation name for a moment.
  const QString OldOrganization = "DM3MAT";
  const QList<QStandardPaths::StandardLocation> locations = {
    QStandardPaths::AppDataLocation, QStandardPaths::AppLocalDataLocation,
    QStandardPaths::AppConfigLocation, QStandardPaths::CacheLocation };
  QStringList newPaths, oldPaths;
  foreach (QStandardPaths::StandardLocation loc, locations)
    newPaths.append(QStandardPaths::writableLocation(loc));
  QString org = organizationName();
  setOrganizationName(OldOrganization);
  foreach (QStandardPaths::StandardLocation loc, locations)
    oldPaths.append(QStandardPaths::writableLocation(loc));
  setOrganizationName(org);

  // Settings: from the old qRTX builds, else from qdmr.
  QSettings current;
  if (current.allKeys().isEmpty()) {
    QSettings oldQrtx(OldOrganization, applicationName());
    QSettings oldQdmr(OldOrganization, "qdmr");
    QSettings &old = oldQrtx.allKeys().isEmpty() ? oldQdmr : oldQrtx;
    foreach (QString key, old.allKeys())
      current.setValue(key, old.value(key));
    current.sync();
  }

  // Data (backups, firmware library, log, caches): copy every file that is not there yet. Never
  // overwrite, never delete: the old folders stay as they are.
  for (int i=0; i<locations.size(); i++) {
    if (newPaths.at(i).isEmpty() || oldPaths.at(i).isEmpty() || (newPaths.at(i) == oldPaths.at(i)))
      continue;
    copyMissingFiles(oldPaths.at(i), newPaths.at(i));
  }

  // qdmr's own backups of radios running OpenRTX.
  QDir oldQdmrData(QDir::cleanPath(QDir(oldPaths.first()).absoluteFilePath("../qdmr")));
  QString sub = "openrtx-uv390-backups";
  if (oldQdmrData.exists(sub))
    copyMissingFiles(oldQdmrData.absoluteFilePath(sub), QDir(newPaths.first()).absoluteFilePath(sub));
}

int
Application::copyMissingFiles(const QString &from, const QString &to) {
  QDir src(from);
  if (! src.exists())
    return 0;
  int copied = 0;
  QDirIterator it(from, QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
  while (it.hasNext()) {
    QString file = it.next();
    QString target = QDir(to).absoluteFilePath(src.relativeFilePath(file));
    if (QFileInfo::exists(target))
      continue;
    QDir().mkpath(QFileInfo(target).absolutePath());
    if (QFile::copy(file, target))
      copied++;
  }
  if (copied)
    _migrated.append(QString("%1 -> %2 (%3 files)").arg(from, to).arg(copied));
  return copied;
}

/* Started from an AppImage there is no installed desktop entry and no icon in the icon theme.
 * Desktop panels (and Wayland compositors in general) take the task bar icon from the desktop
 * entry matching the application id ("qrtx"), so without them a generic icon is shown. Install
 * the icons and, unless qRTX is installed system-wide, a desktop entry pointing to this AppImage
 * into the user's data directory (~/.local/share). Files are only rewritten when they change. */
void
Application::integrateAppImage() {
#if defined(Q_OS_LINUX)
  // AppImage and unpacked builds (tar.gz); a system-wide installation has its own icons.
  if (! Shortcuts::supported())
    return;
  QString dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
  if (dataHome.isEmpty())
    return;

  auto writeIfChanged = [](const QString &path, const QByteArray &content) {
    QFile f(path);
    if (f.open(QIODevice::ReadOnly) && (f.readAll() == content))
      return false;
    f.close();
    QDir().mkpath(QFileInfo(path).absolutePath());
    if (! f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
      logWarn() << "Cannot write '" << path << "': " << f.errorString() << ".";
      return false;
    }
    f.write(content);
    return true;
  };

  bool iconsChanged = false;
  foreach (int size, QList<int>({16, 24, 32, 48, 64, 128, 256, 512})) {
    QFile res(QString(":/branding/qrtx-%1.png").arg(size));
    if (! res.open(QIODevice::ReadOnly))
      continue;
    iconsChanged |= writeIfChanged(
          QString("%1/icons/hicolor/%2x%2/apps/qrtx.png").arg(dataHome).arg(size), res.readAll());
  }
  if (iconsChanged) {
    // Icon theme caches are refreshed when the theme directory is newer than the cache.
    QFile hicolor(dataHome + "/icons/hicolor");
    hicolor.open(QIODevice::ReadOnly);
    hicolor.setFileTime(QDateTime::currentDateTime(), QFileDevice::FileModificationTime);
  }

  // Start menu entry (and desktop icon, if chosen) pointing to this AppImage: shortcuts.cc.
#endif
}

void
Application::setupLanguage() {
  // The program texts are English, English needs no translation. German: the texts of qRTX and
  // those of Qt (standard buttons, file dialogs), both compiled in from i18n/.
  QString lang = Settings().uiLanguage();
  if ("en" == lang)
    return;
  foreach (QString file, QStringList({"qtbase_" + lang, lang})) {
    auto translator = new QTranslator(this);
    if (translator->load(":/i18n/" + file + ".qm"))
      installTranslator(translator);
    else
      logWarn() << "Cannot load translation '" << file << "'.";
  }
  // Names of days and months in the same language, also on a system in another language.
  QLocale locale(lang);
  if (QLocale::system().language() != locale.language())
    QLocale::setDefault(locale);
}

void
Application::setupLook() {
  // Application icon from the embedded resources, so it is the same on Linux (AppImage) and
  // Windows, independent of installed icon themes.
  QIcon icon;
  foreach (int size, QList<int>({16, 24, 32, 48, 64, 128, 256}))
    icon.addFile(QString(":/branding/qrtx-%1.png").arg(size), QSize(size, size));
  setWindowIcon(icon);

  // Fusion looks the same on all platforms and follows the light/dark palette.
  if (QStyle *style = QStyleFactory::create("Fusion"))
    setStyle(style);

  // One fixed, light palette: the dark navigation frame and the red accent are drawn by the
  // style sheet, so qRTX looks the same on every desktop, also with a dark system theme.
  QPalette pal;
  pal.setColor(QPalette::Window, QColor("#eef1f4"));
  pal.setColor(QPalette::WindowText, QColor("#1b2229"));
  pal.setColor(QPalette::Base, Qt::white);
  pal.setColor(QPalette::AlternateBase, QColor("#f6f8fa"));
  pal.setColor(QPalette::Text, QColor("#1b2229"));
  pal.setColor(QPalette::PlaceholderText, QColor("#8a96a3"));
  pal.setColor(QPalette::Button, QColor("#f7f9fb"));
  pal.setColor(QPalette::ButtonText, QColor("#1b2229"));
  pal.setColor(QPalette::ToolTipBase, QColor("#1f262d"));
  pal.setColor(QPalette::ToolTipText, Qt::white);
  pal.setColor(QPalette::Highlight, QColor("#dbe6f1"));
  pal.setColor(QPalette::HighlightedText, QColor("#0f1720"));
  pal.setColor(QPalette::Light, Qt::white);
  pal.setColor(QPalette::Midlight, QColor("#e4e9ee"));
  pal.setColor(QPalette::Mid, QColor("#cfd6dd"));
  pal.setColor(QPalette::Dark, QColor("#9aa5b1"));
  pal.setColor(QPalette::Link, QColor("#c8161d"));
  pal.setColor(QPalette::Disabled, QPalette::Text, QColor("#9aa5b1"));
  pal.setColor(QPalette::Disabled, QPalette::WindowText, QColor("#9aa5b1"));
  pal.setColor(QPalette::Disabled, QPalette::ButtonText, QColor("#9aa5b1"));
  setPalette(pal);
  QIcon::setThemeName("light");

  QFile qss(":/branding/style.qss");
  if (qss.open(QIODevice::ReadOnly))
    setStyleSheet(QString::fromUtf8(qss.readAll()));
}


Application::Application(int &argc, char *argv[])
  : QApplication(argc, argv), _config(nullptr), _mainWindow(nullptr), 
    _users(nullptr), _talkgroups(nullptr), _repeater(nullptr), _satellites(nullptr), _lastDevice()
{
  // qRTX: fork of qdmr for radios running OpenRTX. Own name, so it can be installed next to qdmr.
  setApplicationName("qrtx");
  setApplicationDisplayName("qRTX");
  // Own organisation name: settings and data live under "qRTX" (e.g. ~/.local/share/qRTX/qrtx),
  // no longer under the call sign of the qdmr author. migrateFromQdmr() takes the old ones over.
  setOrganizationName("qRTX");
  setOrganizationDomain(QString());
  setApplicationVersion(QRTX_VERSION_TEXT);
  setDesktopFileName("qrtx");
  migrateFromQdmr();
  setupLanguage();
  setupLook();
  integrateAppImage();
  // Start menu entry and desktop icon follow the program if it was moved (Linux and Windows).
  Shortcuts::refresh();
  SelfUpdate::cleanUp();
  installEventFilter(this);

  // open logfile
  QString logdir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
  // Log all messages to file
  Logger::get().addHandler(new FileLogHandler(logdir+"/qrtx.log", LogMessage::Level::DEBUG));
  foreach (QString m, _migrated)
    logInfo() << "Took over data of an earlier build: " << m << ".";

  // register icon themes
  QStringList iconPaths = QIcon::themeSearchPaths();
  iconPaths.prepend(":/icons");
  QIcon::setThemeSearchPaths(iconPaths);
  onPaletteChanged(palette());

  // load settings
  Settings settings;
  // load databases
  _repeater   = new RepeaterDatabase(this);
  // The online repeater lists (RepeaterBook, radioid.net, ...) are only used in the DMR view,
  // the M17/FM view does not query them at start.
  if (settings.showDMRFeatures()) {
    if (settings.repeaterBookSourceEnabled() && !settings.repeaterBookAPIToken().isEmpty())
      _repeater->addSource(new RepeaterBookSource());
    if (settings.repeaterMapSourceEnabled() && !settings.repeaterMapAPIToken().isEmpty())
      _repeater->addSource(new RepeaterMapSource(settings.repeaterMapAPIToken(),
        settings.position(), settings.repeaterSearchRadius()));
    if (settings.hearhamSourceEnabled())
      _repeater->addSource(new HearhamRepeaterSource());
    if (settings.radioIdRepeaterSourceEnabled())
      _repeater->addSource(new RadioidRepeaterSource());
  }
  // The DMR databases (callsigns, talk groups) and the satellite database are created on first
  // use: OpenRTX on the MD-UV3x0 uses neither, so they are not loaded or downloaded at start.

  // create empty codeplug
  _config     = new Config(this);

  // load position
  _currentPosition = settings.position();
  _source = QGeoPositionInfoSource::createDefaultSource(this);
  if (_source) {    
    connect(_source, SIGNAL(positionUpdated(QGeoPositionInfo)),
            this, SLOT(positionUpdated(QGeoPositionInfo)));
    if (settings.queryPosition()) {
      _source->startUpdates();
      _currentPosition = _source->lastKnownPosition().coordinate();
    }
  }

  logDebug() << "Last known position: " << _currentPosition.toString();
  connect(_config, SIGNAL(modified(ConfigItem*)), this, SLOT(onConfigModifed()));
}

Application::~Application() {
  if (_mainWindow)
    delete _mainWindow;
  _mainWindow = nullptr;
}

bool
Application::isDarkMode() const {
  return isDarkMode(palette());
}

bool
Application::isDarkMode(const QPalette &palette) const {
  int text_hsv_value = palette.color(QPalette::WindowText).value(),
      bg_hsv_value = palette.color(QPalette::Base).value();
  return text_hsv_value > bg_hsv_value;
}


bool
Application::isModified() const {
  return _config->isModified();
}

MainWindow *
Application::mainWindow() {
  if (_mainWindow)
    return _mainWindow;
  _mainWindow = new MainWindow(_config);
  if (_documentTitle.isEmpty())
    _documentTitle = tr("Untitled codeplug");
  setDocumentTitle(_documentTitle);
  return _mainWindow;
}

void
Application::setDocumentTitle(const QString &title) {
  _documentTitle = title;
  // The application display name is appended by Qt ("<title> - qRTX").
  if (_mainWindow)
    _mainWindow->setWindowTitle(title + "[*]");
}

UserDatabase *
Application::user() const {
  if (nullptr == _users)
    _users = new UserDatabase(true, 30, const_cast<Application *>(this));
  return _users;
}

TalkGroupDatabase *
Application::talkgroup() const {
  if (nullptr == _talkgroups)
    _talkgroups = new TalkGroupDatabase(30, const_cast<Application *>(this));
  return _talkgroups;
}

RepeaterDatabase *
Application::repeater() const{
  return _repeater;
}

SatelliteDatabase *
Application::satellite() const {
  if (nullptr == _satellites)
    _satellites = new SatelliteDatabase(7, const_cast<Application *>(this));
  return _satellites;
}


void
Application::newCodeplug() {
  if (_config->isModified()) {
    if (QMessageBox::Ok != QMessageBox::question(0, tr("Unsaved changes to codeplug"),
                                                 tr("There are unsaved changes to the current codeplug. "
                                                    "These changes are lost if you proceed."),
                                                 QMessageBox::Cancel|QMessageBox::Ok,
                                                 QMessageBox::Cancel))
      return;
  }

  _config->clear();
  _config->setModified(false);
  setDocumentTitle(tr("Untitled codeplug"));
}


void
Application::loadCodeplug() {
  if (! _mainWindow)
    return;

  if (_config->isModified()) {
    if (QMessageBox::Ok != QMessageBox::question(nullptr, tr("Unsaved changes to codeplug"),
                                                 tr("There are unsaved changes to the current codeplug. "
                                                    "These changes are lost if you proceed."),
                                                 QMessageBox::Cancel|QMessageBox::Ok,
                                                 QMessageBox::Cancel))
      return;
  }

  Settings settings;
  QString filename = QFileDialog::getOpenFileName(
        nullptr, tr("Open codeplug"),
        settings.lastDirectory().absolutePath(),
        tr("Codeplug Files (*.yaml *.yml);;Codeplug Files, old format (*.conf *.csv *.txt);;All Files (*)"));
  if (filename.isEmpty())
    return;


  ErrorStack err;
  if (! loadCodeplug(filename, err)) {
    QMessageBox::critical(nullptr, tr("Cannot read codeplug"),
                          tr("Cannot read codeplug from file '%1': %2")
                              .arg(filename).arg(err.format()));
    return;
  }

  processEvents();
  _config->setModified(false);
}


bool
Application::loadCodeplug(const QString &filename, const ErrorStack &err) {
  QFile file(filename);
  if (!file.open(QIODevice::ReadOnly)) {
    errMsg(err) << tr("Cannot read codeplug from file '%1': %2").arg(filename).arg(file.errorString());
    return false;;
  }

  logDebug() << "Load codeplug from '" << filename << "'.";

  QFileInfo info(filename);
  Settings().setLastDirectoryDir(info.absoluteDir());

  if (("yaml" == info.suffix()) || ("yml" == info.suffix())) {
    ErrorStack err;
    if (! _config->readYAML(filename, err)) {
      _config->clear();
      return false;
    }
  } else {
    QString errorMessage;
    QTextStream stream(&file);
    if (!_config->readCSV(stream, errorMessage)) {
      errMsg(err) << tr("Cannot read codeplug from file '%1': %2").arg(filename).arg(errorMessage);
      _config->clear();
      return false;
    }
  }

  setDocumentTitle(info.fileName());
  return true;
}


void
Application::saveCodeplug() {
  if (! _mainWindow)
    return;

  Settings settings;
  QString filename = QFileDialog::getSaveFileName(
        nullptr, tr("Save codeplug"), settings.lastDirectory().absolutePath(),
        tr("Codeplug Files (*.yaml *.yml)"));

  if (filename.isEmpty())
    return;

  if (filename.endsWith(".conf") || filename.endsWith("csv")){
    QMessageBox::critical(nullptr, tr("Please use new YAML format"),
                          tr("Saving in the old table-based conf format was disabled with 0.9.0. "
                             "Reading these files still works."));
    return;
  }

  // append .yaml if missing
  if ((!filename.endsWith(".yaml")) && (!filename.endsWith(".yml")))
    filename.append(".yaml");

  QFile file(filename);
  if (! file.open(QIODevice::WriteOnly)) {
    QMessageBox::critical(nullptr, tr("Cannot open file"),
                          tr("Cannot save codeplug to file '%1': %2").arg(filename).arg(file.errorString()));
    return;
  }

  QTextStream stream(&file);
  QFileInfo info(filename);
  if (_config->toYAML(stream)) {
    _config->setModified(false);
    setDocumentTitle(info.fileName());
  } else {
    QMessageBox::critical(nullptr, tr("Cannot save codeplug"),
                          tr("Cannot save codeplug to file '%1'.").arg(filename));
  }

  file.flush();
  file.close();

  settings.setLastDirectoryDir(info.absoluteDir());
}


void
Application::exportCodeplugToChirp() {
  if (! _mainWindow)
    return;

  Settings settings;
  QString filename = QFileDialog::getSaveFileName(
        nullptr, tr("Export codeplug"), settings.lastDirectory().absolutePath(),
        tr("CHIRP CSV Files (*.csv)"));

  if (filename.isEmpty())
    return;


  QFile file(filename);
  if (! file.open(QIODevice::WriteOnly)) {
    QMessageBox::critical(nullptr, tr("Cannot open file"),
                          tr("Cannot save codeplug to file '%1': %2").arg(filename).arg(file.errorString()));
    return;
  }

  QTextStream stream(&file);
  QFileInfo info(filename);
  ErrorStack err;
  if (! ChirpWriter::write(stream, _config, err))
    QMessageBox::critical(nullptr, tr("Cannot export codeplug"),
                          tr("Cannot export codeplug to file '%1':\n%2").arg(filename).arg(err.format()));

  file.flush();
  file.close();

  settings.setLastDirectoryDir(info.absoluteDir());
}


void
Application::importCodeplug() {
  if (! _mainWindow)
    return;

  Settings settings;
  QString filename = QFileDialog::getOpenFileName(
        nullptr, tr("Import codeplug"), settings.lastDirectory().absolutePath(),
        tr("CHIRP CSV Files (*.csv);;YAML Files (*.yaml *.yml)"));

  if (filename.isEmpty())
    return;

  Config merging;
  ErrorStack err;

  if (filename.endsWith(".csv")) {
    // import CHIRP CSV file
    QFile file(filename);
    if (! file.open(QIODevice::ReadOnly)) {
      QMessageBox::critical(nullptr, tr("Cannot open file"),
                            tr("Cannot read codeplug from file '%1': %2").arg(filename).arg(file.errorString()));
      return;
    }

    QTextStream stream(&file);
    if (! ChirpReader::read(stream, &merging, err)) {
      QMessageBox::critical(nullptr, tr("Cannot import codeplug"),
                            tr("Cannot import codeplug from '%1': %2")
                            .arg(filename).arg(err.format()));
      return;
    }
  } else if (filename.endsWith(".yaml") || filename.endsWith(".yml")) {
    // import QDMR YAML codeplug
    if (! merging.readYAML(filename, err)) {
      QMessageBox::critical(nullptr, tr("Cannot import codeplug"),
                            tr("Cannot import codeplug from '%1': %2")
                            .arg(filename).arg(err.format()));
      return;
    }
  } else {
    QMessageBox::critical(nullptr, tr("Cannot import codeplug"),
                          tr("Unknown file type of '%1'.")
                          .arg(filename));
    return;
  }

  ConfigMergeDialog mergeDialog;
  if (QDialog::Accepted != mergeDialog.exec())
    return;

  logDebug() << "Merging codeplugs ...";
  if (! ConfigMerge::mergeInto(_config, &merging, mergeDialog.itemStrategy(),
                               mergeDialog.setStrategy(), err)) {
    QMessageBox::critical(nullptr, tr("Cannot import codeplug"),
                          tr("Cannot import codeplug from '%1': %2")
                          .arg(filename).arg(err.format()));
    return;
  }
}


Radio *
Application::autoDetect(const ErrorStack &err) {
  Settings settings;
  // Other devices (e.g. a tinySA) use the radio's USB ID. Take the port that answers as OpenRTX,
  // whatever was used before; ask the user only if no port answers.
  if (! settings.disableAutoDetect()) {
    USBDeviceDescriptor found; QString ident;
    if (OpenRTXXModemInterface::findRadio(found, ident))
      _lastDevice = found;
  }
  // If the last detected device is still valid
  //  -> skip interface detection and selection
  if ((! _lastDevice.isValid()) || settings.disableAutoDetect()) {
    logDebug() << "Last device is invalid, search for new one.";
    // First get all devices that are known by VID/PID
    QList<USBDeviceDescriptor> interfaces = USBDeviceDescriptor::detect();
    if (interfaces.isEmpty()) {
      logDebug() << "No save device found, continue searching for unsave ones.";
      interfaces = USBDeviceDescriptor::detect(false);
    }
    if (interfaces.isEmpty()) {
      errMsg(err) << tr("No matching devices found.");
      return nullptr;
    } else if ((1 != interfaces.count()) || (! interfaces.first().isSave()) || settings.disableAutoDetect()) {
      // More than one device found, or device not save -> select by user
      DeviceSelectionDialog dialog(interfaces);
      if (QDialog::Accepted != dialog.exec()) {
        return nullptr;
      }
      _lastDevice = dialog.device();
    } else {
      _lastDevice = interfaces.first();
    }
  }

  // Check if device supports identification
  RadioInfo radioInfo;
  if ((! _lastDevice.isSave()) || settings.disableAutoDetect()){
    RadioSelectionDialog dialog(_lastDevice);
    if (QDialog::Accepted != dialog.exec()) {
      return nullptr;
    }
    radioInfo = dialog.radioInfo();
  }

  // qRTX only programs MD-UV380/390 / RT3S radios running OpenRTX. Other devices qdmr knows
  // (vendor firmware, other manufacturers) are never accessed.
  Radio *radio = nullptr;
  if (! (OpenRTXXModemInterface::interfaceInfo() == _lastDevice)) {
    errMsg(err) << tr("The selected device (%1) is not supported. qRTX only works with an "
                      "MD-UV380/390, RT3S, MD-380/390, RT3 (partly tested) or DM-1701 (untested) running "
                      "OpenRTX.").arg(_lastDevice.description());
    _lastDevice = USBDeviceDescriptor();
  } else {
    radio = Radio::detect(_lastDevice, radioInfo, err);
  }
  if (nullptr == radio) {
    // Let the next attempt search again (and offer the port selection) instead of reusing a
    // port that did not work.
    _lastDevice = USBDeviceDescriptor();
    QMessageBox::critical(nullptr, tr("Cannot connect to radio"),
                          tr("Cannot connect to radio: %1").arg(err.format()));
    return nullptr;
  }

  return radio;
}

void
Application::detectRadio() {
  if (Radio *radio = autoDetect()) {
    QMessageBox::information(nullptr, tr("Radio found"), tr("Found device '%1'.").arg(radio->name()));
    delete radio;
  } else {
    QMessageBox::information(nullptr, tr("No radio found"),
                             tr("No matching device was found."));
  }
}


bool
Application::verifyCodeplug(Radio *radio, bool showSuccess) {
  Radio *myRadio = radio;

  // If no radio is given -> try to detect the radio
  if (nullptr == myRadio)
    myRadio = autoDetect();

  if (nullptr == myRadio) {
    if (showSuccess) {
      QMessageBox::warning(nullptr, tr("No radio found"),
                           tr("No matching device was found."));
    }
    return false;
  }

  ErrorStack err;
  Config *intermediate = myRadio->codeplug().preprocess(_config, err);
  if (nullptr == intermediate) {
    ErrorMessageView(err).exec();
    return false;
  }

  // Frequency limits always apply and warnings are always shown.
  RadioLimitContext ctx;
  myRadio->limits().verifyConfig(intermediate, ctx);

  bool verified = true;
  if (ctx.maxSeverity() >= RadioLimitIssue::Warning) {
    VerifyDialog dialog(ctx, (nullptr != radio));
    if (QDialog::Accepted != dialog.exec())
      verified = false;
  } else if (showSuccess) {
    QMessageBox::information(
          nullptr, tr("Verification success"),
          tr("The codeplug was successfully verified with the radio '%1'").arg(myRadio->name()));
  }

  // Delete intermediate representation
  delete intermediate;

  // If no radio was given -> close connection to radio again
  if (nullptr == radio)
    myRadio->deleteLater();

  return verified;
}


void
Application::downloadCodeplug() {
  if (! _mainWindow)
    return;

  // The device settings are read as well, so changes on their page are lost too.
  auto deviceSettings = _mainWindow->findChild<DeviceSettingsView *>();
  const bool settingsEdited = deviceSettings && deviceSettings->isEdited();
  if (_config->isModified() || settingsEdited) {
    QStringList lost;
    if (_config->isModified())
      lost.append(tr("There are unsaved changes to the current codeplug. "
                     "These changes are lost if you proceed."));
    if (settingsEdited)
      lost.append(tr("Changes on the Device Settings page were not written to the radio. "
                     "They are lost if you proceed."));
    if (QMessageBox::Ok != QMessageBox::question(nullptr,
                                                 _config->isModified()
                                                 ? tr("Unsaved changes to codeplug")
                                                 : tr("Unwritten device settings"),
                                                 lost.join("\n\n"),
                                                 QMessageBox::Cancel|QMessageBox::Ok,
                                                 QMessageBox::Cancel))
      return;
  }

  Radio *radio = autoDetect();
  if (nullptr == radio) {
    QMessageBox::warning(nullptr, tr("No radio found"),
                         tr("No matching device was found."));
    return;
  }



  connect(radio, SIGNAL(downloadError(Radio *)), this, SLOT(onCodeplugDownloadError(Radio *)));
  connect(radio, SIGNAL(downloadFinished(Radio *, Codeplug *)),
          this, SLOT(onCodeplugDownloaded(Radio *, Codeplug *)));

  TransferFlags flags; flags.setBlocking(false);
  ErrorStack err;
  if (radio->startDownload(flags, err)) {
    _mainWindow->setEnabled(false);
    auto progress = _mainWindow->findChild<TaskProgressListView *>("progress");
    progress->addTask(new RadioTransferTaskProgress(tr("Read codeplug"), radio));
    showTransferDialog(tr("Read codeplug"), radio, true);
  } else {
    ErrorMessageView(err).exec();
  }
}

void
Application::fullDeviceBackup() {
  if (! _mainWindow)
    return;

  if (_config->isModified()) {
    if (QMessageBox::Ok != QMessageBox::question(nullptr, tr("Unsaved changes to codeplug"),
                                                 tr("There are unsaved changes to the current codeplug. "
                                                    "These changes are lost if you proceed."),
                                                 QMessageBox::Cancel|QMessageBox::Ok,
                                                 QMessageBox::Cancel))
      return;
  }

  // Before autoDetect() opens the port for the backup.
  if (! BatteryGate::check(_mainWindow, tr("The full device backup")))
    return;

  Radio *radio = autoDetect();
  if (nullptr == radio) {
    QMessageBox::warning(nullptr, tr("No radio found"),
                         tr("No matching device was found."));
    return;
  }

  // Only radios running OpenRTX (see OpenRTXUV390::setFullBackup()).
  if (! radio->inherits("OpenRTXUV390")) {
    QMessageBox::warning(nullptr, tr("Not supported"),
                         tr("A full device backup is only available for radios running OpenRTX."));
    radio->deleteLater();
    return;
  }

  // Closing this window must not start the backup.
  if (! confirmAction(
        _mainWindow, tr("Full Device Backup"),
        tr("The complete flash (16 MB) and, with current firmware, the calibration data are read "
           "and saved in\n%1\n\nThis takes a few minutes. The codeplug is shown afterwards as "
           "usual. The folder can be changed in the preferences.")
        .arg(QDir::toNativeSeparators(OpenRTXUV390::backupDirectory())),
        tr("Start Backup"))) {
    radio->deleteLater();
    return;
  }

  QMetaObject::invokeMethod(radio, "setFullBackup", Qt::DirectConnection, Q_ARG(bool, true));
  radio->setProperty("qrtxFullBackup", true);
  // Same end as a normal read: close the transfer dialog, show the codeplug or the error.
  // Without these the dialog stayed open and the main window disabled after the backup.
  connect(radio, SIGNAL(downloadError(Radio *)), this, SLOT(onCodeplugDownloadError(Radio *)));
  connect(radio, SIGNAL(downloadFinished(Radio *, Codeplug *)),
          this, SLOT(onCodeplugDownloaded(Radio *, Codeplug *)));
  TransferFlags flags; flags.setBlocking(false);
  ErrorStack err;
  if (radio->startDownload(flags, err)) {
    _mainWindow->setEnabled(false);
    auto progress = _mainWindow->findChild<TaskProgressListView *>("progress");
    progress->addTask(new RadioTransferTaskProgress(tr("Full device backup"), radio));
    showTransferDialog(tr("Full device backup"), radio, true);
  } else {
    ErrorMessageView(err).exec();
  }
}

void
Application::onCodeplugDownloadError(Radio *radio) {
  closeTransferDialog();
  if (radio->downloadCancelled()) {
    // Cancelled by the user: no error, the codeplug shown stays as it is.
    _mainWindow->statusBar()->showMessage(tr("Read cancelled"));
    _mainWindow->setEnabled(true);
    if (radio->wait(250))
      radio->deleteLater();
    return;
  }
  _mainWindow->statusBar()->showMessage(tr("Read error"));
  ErrorMessageView(radio->errorStack()).exec();
  _mainWindow->setEnabled(true);

  if (radio->wait(250))
    radio->deleteLater();

  _mainWindow->setWindowModified(false);
}


void
Application::onCodeplugDownloaded(Radio *radio, Codeplug *codeplug) {
  closeTransferDialog();
  _config->clear();
  _mainWindow->setWindowModified(false);

  ErrorStack err;
  if (codeplug->decode(_config, err)) {
    _mainWindow->statusBar()->showMessage(tr("Read complete"));
    _config->setModified(false);
    setDocumentTitle(tr("Read from %1").arg(radio->name()));
  } else {
    ErrorMessageView(err).exec();
    _config->clear();
  }

  if (! codeplug->postprocess(_config, err)) {
    ErrorMessageView(err).exec();
    _config->clear();
  }

  _mainWindow->setEnabled(true);

  if (auto openrtx = qobject_cast<OpenRTXUV390 *>(radio)) {
    const OpenRTXUV390::DeviceSettings &read = openrtx->deviceSettings();
    auto page = _mainWindow->findChild<DeviceSettingsView *>();
    if (page && (! read.values.isEmpty()))
      page->showRadioSettings(read.values, read.defaults, read.descriptions);
    else if (! read.error.isEmpty())
      QMessageBox::warning(_mainWindow, tr("Device Settings Not Read"),
                           tr("The codeplug was read, but not the device settings. Their page still "
                              "shows the previous values. Try again with Read from Radio on that "
                              "page.\n\n%1").arg(read.error));
  }

  if (radio->property("qrtxFullBackup").toBool()) {
    QString file = radio->property("deviceBackupFile").toString();
    QMessageBox done(QMessageBox::Information, tr("Full Device Backup"),
                     tr("The full device backup is complete and saved as\n%1\n\nThe codeplug "
                        "read with it is shown.").arg(QDir::toNativeSeparators(file)),
                     QMessageBox::Ok, _mainWindow);
    QPushButton *open = done.addButton(tr("Open Folder"), QMessageBox::ActionRole);
    done.setDefaultButton(QMessageBox::Ok);
    done.exec();
    if (done.clickedButton() == open)
      QDesktopServices::openUrl(QUrl::fromLocalFile(
                                  file.isEmpty() ? OpenRTXUV390::backupDirectory()
                                                 : QFileInfo(file).absolutePath()));
    // First backup after OpenRTX replaced another firmware: offer to remove its old data.
    Settings settings;
    if (settings.value("firmware/firstBackupPending", false).toBool() && (! file.isEmpty())) {
      settings.remove("firmware/firstBackupPending");
      if (QMessageBox::Yes == QMessageBox::question(
            _mainWindow, tr("Remove Old Data"),
            tr("The memory of the radio may still hold data of the previous firmware (TYT "
               "codeplug, DMR contact database). It is in the backup just saved.\n\n"
               "Remove it now? You see what is removed and confirm it once more."),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes))
        QTimer::singleShot(0, this, &Application::cleanUpLegacyData);
    }
  }

  if (radio->wait(250))
    radio->deleteLater();
}


void
Application::uploadCodeplug() {
  // Start upload
  Settings settings;

  Radio *radio = autoDetect();
  if (nullptr == radio) {
    QMessageBox::warning(nullptr, tr("No radio found"),
                         tr("No matching device was found."));
    return;
  }

  if (! verifyCodeplug(radio, false)) {
    radio->deleteLater();
    return;
  }

  connect(radio, SIGNAL(uploadError(Radio *)), this, SLOT(onCodeplugUploadError(Radio *)));
  connect(radio, SIGNAL(uploadComplete(Radio *)), this, SLOT(onCodeplugUploaded(Radio *)));

  ErrorStack err;
  Config *intermediate = radio->codeplug().preprocess(_config, err);
  if (nullptr == intermediate) {
    ErrorMessageView(err).exec();
    return;
  }

  Codeplug::Flags flags = settings.codePlugFlags();
  flags.setBlocking(false);

  if (radio->startUpload(intermediate, flags, err)) {
    _mainWindow->setEnabled(false);
    auto progress = _mainWindow->findChild<TaskProgressListView *>("progress");
    progress->addTask(new RadioTransferTaskProgress(tr("Write codeplug"), radio));
    showTransferDialog(tr("Write codeplug"), radio, false);
  } else {
    ErrorMessageView(err).exec();
  }
}


void
Application::uploadCallsignDB() {
  // Start upload
  Radio *radio = autoDetect();
  if (nullptr == radio) {
    QMessageBox::warning(nullptr, tr("No radio found"),
                         tr("No matching device was found."));
    return;
  }

  if (! radio->limits().hasCallSignDB()) {
    logDebug() << "Radio " << radio->name() << " does not support callsign DB.";
    QMessageBox::information(nullptr, tr("Cannot write callsign DB"),
                             tr("The detected radio '%1' does not support "
                                "a callsign DB.")
                             .arg(radio->name()));
    radio->deleteLater();
    return;
  }
  if (! radio->limits().callSignDBImplemented()) {
    logDebug() << "Radio " << radio->name()
               << " does support callsign DB but it is not implemented yet.";
    QMessageBox::critical(nullptr, tr("Cannot write callsign DB"),
                          tr("The detected radio '%1' does support a callsign DB. "
                             "This feature, however, is not implemented yet.").arg(radio->name()));
    radio->deleteLater();
    return;
  }

  // Sort callsign DB w.r.t. the current DMR ID in _config
  // this is part of the "auto-selection" of calls-signs for upload
  Settings settings;
  if (settings.selectUsingUserDMRID()) {
    if (nullptr == _config->settings()->defaultId()) {
      QMessageBox::critical(nullptr, tr("Cannot write callsign DB"),
                            tr("qRTX selects the callsigns to be written based on the default DMR "
                               "ID of the radio. No default ID set."));
      radio->deleteLater();
      return;
    }
    // Sort w.r.t users DMR ID
    unsigned id = _config->settings()->defaultId()->number();
    logDebug() << "Sort callsigns closest to ID=" << id << ".";
    user()->sortUsers(id);
  } else {
    // sort w.r.t. chosen prefixes
    QSet<unsigned> ids=settings.callSignDBPrefixes(); QStringList prefs;
    foreach (unsigned pref, ids)
      prefs.append(QString::number(pref));
    logDebug() << "Sort callsigns closest to IDs={" << prefs.join(", ") << "}.";
    user()->sortUsers(ids);
  }

  // Assemble flags for callsign DB encoding
  CallsignDB::Flags css;
  css.setUpdateDeviceClock(settings.updateDeviceClock());
  if (settings.limitCallSignDBEntries()) {
    logDebug() << "Limit callsign DB entries to " << settings.maxCallSignDBEntries() << ".";
    css.setCountLimit(settings.maxCallSignDBEntries());
  }

  connect(radio, SIGNAL(uploadError(Radio *)), this, SLOT(onCodeplugUploadError(Radio *)));
  connect(radio, SIGNAL(uploadComplete(Radio *)), this, SLOT(onCodeplugUploaded(Radio *)));

  ErrorStack err;
  css.setBlocking(false);
  if (radio->startUploadCallsignDB(user(), css, err)) {
    logDebug() << "Start callsign DB write...";
    _mainWindow->setEnabled(false);
    auto progress = _mainWindow->findChild<TaskProgressListView *>("progress");
    progress->addTask(new RadioTransferTaskProgress(tr("Write callsign DB"), radio));
  } else {
    ErrorMessageView(err).exec();
  }
}


void
Application::uploadSatellites() {
  // Start upload satellites
  Radio *radio = autoDetect();
  if (nullptr == radio) {
    QMessageBox::warning(nullptr, tr("No radio found"),
                         tr("No matching device was found."));
    return;
  }

  if (! radio->limits().hasSatelliteConfig()) {
    logDebug() << "Radio " << radio->name() << " does not support satellite tracking.";
    QMessageBox::information(nullptr, tr("Cannot write satellite config"),
                             tr("The detected radio '%1' does not support satellite tracking.")
                             .arg(radio->name()));
    radio->deleteLater();
    return;
  }

  if (! radio->limits().satelliteConfigImplemented()) {
    logDebug() << "Radio " << radio->name()
               << " does support satellite tracking but it is not implemented yet.";
    QMessageBox::critical(nullptr, tr("Cannot write satellite config"),
                          tr("The detected radio '%1' does support satellite tracking. "
                             "This feature, however, is not implemented yet.").arg(radio->name()));
    radio->deleteLater();
    return;
  }

  Settings settings;
  TransferFlags flags;
  flags.setUpdateDeviceClock(settings.updateDeviceClock());

  connect(radio, SIGNAL(uploadError(Radio *)), this, SLOT(onCodeplugUploadError(Radio *)));
  connect(radio, SIGNAL(uploadComplete(Radio *)), this, SLOT(onCodeplugUploaded(Radio *)));

  ErrorStack err;  
  flags.setBlocking(false);
  if (radio->startUploadSatelliteConfig(satellite(), flags, err)) {
    logDebug() << "Start satellite config write...";
    _mainWindow->setEnabled(false);
    auto progress = _mainWindow->findChild<TaskProgressListView *>("progress");
    progress->addTask(new RadioTransferTaskProgress(tr("Write satellites"), radio));
  } else {
    ErrorMessageView(err).exec();
  }
}


void
Application::onCodeplugUploadError(Radio *radio) {
  closeTransferDialog();
  _mainWindow->statusBar()->showMessage(tr("Write error"));
  ErrorMessageView(radio->errorStack()).exec();
  _mainWindow->setEnabled(true);

  if (radio->wait(250))
    radio->deleteLater();
}


void
Application::onCodeplugUploaded(Radio *radio) {
  closeTransferDialog();
  _mainWindow->statusBar()->showMessage(tr("Write complete"));
  _mainWindow->setEnabled(true);

  logDebug() << "Write complete.";

  if (radio->wait(250))
    radio->deleteLater();
}


void
Application::offerLanguageRestart() {
  QMessageBox box(QMessageBox::Information, tr("Language Changed"),
                  tr("qRTX uses the new language after a restart."), QMessageBox::NoButton,
                  _mainWindow);
  // With unsaved changes the user saves first and restarts by hand.
  QPushButton *restart = nullptr;
  if (! isModified())
    restart = box.addButton(tr("Restart Now"), QMessageBox::AcceptRole);
  box.addButton(restart ? tr("Later") : tr("OK"), QMessageBox::RejectRole);
  box.exec();
  if ((nullptr == restart) || (box.clickedButton() != restart))
    return;
  QString program = Shortcuts::runningProgram();
  if (QProcess::startDetached(program, {}, QFileInfo(program).absolutePath()))
    quit();
  else
    logError() << "Cannot start '" << program << "'.";
}


void
Application::showSettings() {
  QString language = Settings().uiLanguage();
  SettingsDialog dialog;
  if (QDialog::Accepted != dialog.exec())
    return;
  if (language != Settings().uiLanguage())
    offerLanguageRestart();

  if (_mainWindow)
    _mainWindow->updateFeatureVisibility();


  Settings settings;
  // Handle positioning
  if (! settings.queryPosition()) {
    if (_source)
      _source->stopUpdates();
    setSearchRadius(settings.position(), settings.repeaterSearchRadius());
  } else {
    if (_source)
      _source->startUpdates();
    _searchRadius = settings.repeaterSearchRadius();
  }
}


void
Application::showAbout() {
  QUiLoader loader;
  QFile uiFile("://ui/aboutdialog.ui");
  uiFile.open(QIODevice::ReadOnly);
  auto obj = loader.load(&uiFile);
  if (nullptr == obj) return;
  QDialog *dialog = qobject_cast<QDialog *>(obj);
  if (nullptr == dialog) return;

  // Banner in the style of the start-up screen.
  if (QLabel *banner = dialog->findChild<QLabel *>("banner")) {
    QPixmap pix(":/branding/about-banner@2x.png");
    pix.setDevicePixelRatio(2);
    banner->setPixmap(pix);
    banner->setStyleSheet("background-color: #262626;");
  }

  QString version = QString(QRTX_VERSION).isEmpty()
      ? tr("Test build %1, %2").arg(QRTX_BUILD_STRING).arg(QRTX_BUILD_DATE)
      : tr("Version %1 (build %2, %3)").arg(QRTX_VERSION).arg(QRTX_BUILD_STRING).arg(QRTX_BUILD_DATE);

  if (QTextBrowser *about = dialog->findChild<QTextBrowser *>("aboutText")) {
    about->setHtml(tr(
      "<p><b>qRTX</b> &ndash; codeplug programming and backup for radios running OpenRTX<br/>"
      "%1</p>"
      "<p>qRTX programs the TYT MD-UV380/MD-UV390 and the Retevis RT3S (MD-UV3x0 family) "
      "running the OpenRTX firmware, DB2OE edition. Support for the TYT MD-380/MD-390, the "
      "Retevis RT3 and the Baofeng DM-1701 is new and not tested with qRTX on a real radio "
      "yet.</p>"
      "<ul>"
      "<li>Read and write the codeplug over USB: FM and M17 channels, memory banks and M17 "
      "reflectors, in the native OpenRTX format (RTXC).</li>"
      "<li>Device settings such as callsign, display and M17 options.</li>"
      "<li>Firmware update, firmware backup and full device backup (flash memory and "
      "calibration data).</li>"
      "<li>Other radios or firmware are detected and never written.</li>"
      "</ul>"
      "<p>Before writing to a radio for the first time, create a full device backup "
      "(<i>Radio &gt; Full Device Backup</i>).</p>"
      "<p><b>DB2OE edition</b> maintained by Dennis, DB2OE<br/>"
      "<a href=\"https://github.com/UnImAtrIXzEr0/qRTX\">github.com/UnImAtrIXzEr0/qRTX</a> "
      "&middot; Firmware: "
      "<a href=\"https://github.com/UnImAtrIXzEr0/OpenRTX\">github.com/UnImAtrIXzEr0/OpenRTX</a></p>")
      .arg(version));
  }

  if (QTextBrowser *license = dialog->findChild<QTextBrowser *>("licenseText")) {
    license->setHtml(tr(
      "<p>qRTX is a fork of <b>qdmr</b>, the codeplug programming tool for DMR radios written by "
      "<b>Hannes Matuschek, DM3MAT</b>. Almost all of qRTX is his work and the work of the qdmr "
      "contributors; the DB2OE edition adds support for radios running OpenRTX.<br/>"
      "qdmr: <a href=\"https://github.com/hmatuschek/qdmr\">github.com/hmatuschek/qdmr</a> "
      "&middot; Manual: <a href=\"https://static.dm3mat.de/qdmr/manual/\">static.dm3mat.de/qdmr/manual</a></p>"
      "<p>Copyright &copy; Hannes Matuschek, DM3MAT, and the qdmr contributors.<br/>"
      "OpenRTX additions copyright &copy; 2026 Dennis, DB2OE.</p>"
      "<p>qRTX is not an official qdmr or OpenRTX release and is not endorsed by their authors. "
      "Please report problems with qRTX to the DB2OE edition, not to the qdmr project.</p>"
      "<p>This program is free software: you can redistribute it and/or modify it under the "
      "terms of the GNU General Public License as published by the Free Software Foundation, "
      "either version 3 of the License, or (at your option) any later version.</p>"
      "<p>This program is distributed in the hope that it will be useful, but WITHOUT ANY "
      "WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A "
      "PARTICULAR PURPOSE. See the GNU General Public License for more details.</p>"
      "<p>You should have received a copy of the GNU General Public License along with this "
      "program. If not, see <a href=\"https://www.gnu.org/licenses/\">www.gnu.org/licenses</a>.</p>"
      "<p>The source code of this version is available at %1.</p>"
      "<p>qRTX uses Qt (LGPL-3.0, <a href=\"https://www.qt.io/\">qt.io</a>), libusb (LGPL-2.1), "
      "yaml-cpp (MIT) and further libraries as shared libraries; on Windows the USB driver "
      "installer is wdi-simple from libwdi (LGPL-3.0). The packages list every bundled library "
      "with its version, license texts and source in THIRD-PARTY.md, the folder licenses/ and "
      "SOURCE.txt (in the AppImage under usr/share/doc/qrtx).</p>")
      .arg(QString(QRTX_BUILD_COMMIT).isEmpty()
           ? QString("<a href=\"https://github.com/UnImAtrIXzEr0/qRTX\">github.com/UnImAtrIXzEr0/qRTX</a>")
           : QString("<a href=\"https://github.com/UnImAtrIXzEr0/qRTX/tree/%1\">"
                     "github.com/UnImAtrIXzEr0/qRTX, commit %2</a>")
             .arg(QRTX_BUILD_COMMIT).arg(QString(QRTX_BUILD_COMMIT).left(8))));
  }

  // qRTX only accesses OpenRTX on the MD-UV3x0 family, the MD-3x0 and the DM-1701 (see OpenRTXXModemInterface::verifyRadio),
  // the other radios of qdmr are not listed: they are never read or written.
  QTreeWidget *radioTab = dialog->findChild<QTreeWidget *>("radioTable");
  radioTab->setColumnCount(1);
  auto ortx = new QTreeWidgetItem(QStringList(tr("Running OpenRTX (DB2OE edition)")));
  for (QString name: {tr("TYT MD-UV380 (with or without GPS)"), tr("TYT MD-UV390 (with or without GPS)"),
                      tr("Retevis RT3S (with or without GPS)"), tr("TYT MD-380, MD-390, Retevis RT3 (partly tested)"),
                      tr("Baofeng DM-1701 (untested)")})
    ortx->addChild(new QTreeWidgetItem(QStringList(name)));
  radioTab->addTopLevelItem(ortx);
  ortx->setExpanded(true);
  auto note = new QTreeWidgetItem(QStringList(tr("Other firmware or radios are not accessed")));
  note->addChild(new QTreeWidgetItem(QStringList(
    tr("Radios with the original firmware: install OpenRTX first (Maintenance > Update Firmware)."))));
  note->addChild(new QTreeWidgetItem(QStringList(
    tr("Other radios known to qdmr are disabled in qRTX; use qdmr for them."))));
  radioTab->addTopLevelItem(note);
  note->setExpanded(true);

  connect(dialog, &QDialog::finished, dialog, &QObject::deleteLater);
  dialog->open();
}

void
Application::updateFirmware() {
  QString filename = QFileDialog::getOpenFileName(
        _mainWindow, tr("Update Firmware"), Settings().lastDirectory().absolutePath(),
        tr("Firmware Files (*.bin *_wrap);;All Files (*)"));
  if (filename.isEmpty())
    return;
  FirmwareDialog dialog(_mainWindow);
  int idx = dialog.importFile(filename);
  if (idx < 0)
    return;
  dialog.writeToRadio(idx);
  if (dialog.firstBackupWanted())
    QTimer::singleShot(0, this, &Application::fullDeviceBackup);
}

void
Application::cleanUpLegacyData() {
  LegacyCleanupDialog::run(_mainWindow);
}

void
Application::showFirmwareLibrary() {
  FirmwareDialog dialog(_mainWindow);
  dialog.exec();
  if (dialog.firstBackupWanted())
    QTimer::singleShot(0, this, &Application::fullDeviceBackup);
}


void
Application::showHelp() {
  QDesktopServices::openUrl(QUrl("https://static.dm3mat.de/qdmr/manual"));
}


void
Application::editSatellites() {
  SatelliteDatabaseDialog dialog(satellite());
  if (QDialog::Accepted == dialog.exec()) {
    _satellites->save();
  } else {
    _satellites->load();
  }
}


void
Application::onConfigModifed() {
  if (! _mainWindow)
    return;

  _mainWindow->setWindowModified(true);
}

void
Application::positionUpdated(const QGeoPositionInfo &info) {
  if (info.isValid())
    setSearchRadius(info.coordinate(), _searchRadius);
}

bool
Application::hasPosition() const {
  return _currentPosition.isValid();
}

QGeoCoordinate
Application::position() const {
  return _currentPosition;
}

void
Application::setSearchRadius(const QGeoCoordinate &position, unsigned int radius) {
  QGeoCoordinate lastPosition = _currentPosition;
  _currentPosition = position;
  _searchRadius = radius;
  if (_searchRadius && _currentPosition.isValid()
    && (!lastPosition.isValid() || _currentPosition.distanceTo(lastPosition)>100*_searchRadius)) {
    _repeater->setSearchRadius(_currentPosition, _searchRadius);
  }
}

bool
Application::eventFilter(QObject *obj, QEvent *event) {
  // Many dialogs are created without a parent: on some desktops (Wayland) they then open small,
  // in a corner of the screen. Centre each dialog over the main window when it is first shown,
  // tie it to the main window and give small editor dialogs room.
  if ((QEvent::Show == event->type()) && _mainWindow && obj->isWidgetType()) {
    QDialog *dialog = qobject_cast<QDialog *>(obj);
    if (dialog && dialog->isWindow() && (static_cast<QWidget *>(dialog) != static_cast<QWidget *>(_mainWindow))
        && (! dialog->property("qrtxPlaced").toBool())) {
      dialog->setProperty("qrtxPlaced", true);
      // Plain text buttons: the old icon theme's OK/Cancel icons do not fit the flat look.
      for (auto box: dialog->findChildren<QDialogButtonBox *>())
        for (auto button: box->buttons())
          button->setIcon(QIcon());
      if (dialog->windowHandle() && _mainWindow->windowHandle()
          && (nullptr == dialog->windowHandle()->transientParent()))
        dialog->windowHandle()->setTransientParent(_mainWindow->windowHandle());
      bool simple = qobject_cast<QMessageBox *>(dialog) || qobject_cast<QFileDialog *>(dialog)
          || qobject_cast<QProgressDialog *>(dialog) || dialog->inherits("QInputDialog");
      if ((! simple) && (dialog->width() < 460))
        dialog->resize(460, dialog->height());
      QRect main = _mainWindow->frameGeometry();
      dialog->move(main.center() - QPoint(dialog->width()/2, dialog->height()/2));
    }
  }
  return QApplication::eventFilter(obj, event);
}

void
Application::onPaletteChanged(const QPalette &palette) {
  // qRTX uses a fixed light palette (see setupLook()), so the light icon theme always fits.
  Q_UNUSED(palette);
  QIcon::setThemeName("light");
}

void
Application::showTransferDialog(const QString &title, Radio *radio, bool reading) {
  closeTransferDialog();
  // No parent: the main window is disabled during the transfer, the dialog must stay usable to
  // look at. The dialog filter centres it over the main window.
  _transferDialog = new RadioTransferDialog(title, radio, reading);
  _transferDialog->show();
}

void
Application::closeTransferDialog() {
  if (_transferDialog)
    _transferDialog->finish();
  _transferDialog = nullptr;
}
