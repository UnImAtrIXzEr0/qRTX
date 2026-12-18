#include "settings.hh"
#include "openrtx_xmodem.hh"
#include "logger.hh"
#include "config.h"
#include "utils.hh"
#include <QStandardPaths>
#include <QDir>
#include <QFormLayout>
#include <QPushButton>
#include <QTabBar>
#include "reflectordirectory.hh"
#include "openrtx_uv390.hh"
#include <QFileDialog>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QUrl>


/* ********************************************************************************************* *
 * Implementation of SettingsDialog
 * ********************************************************************************************* */
Settings::Settings(QObject *parent)
  : QSettings(parent)
{
  // pass...
}

QDateTime
Settings::lastRepeaterUpdate() const {
  if (! contains("lastRepeaterUpdate"))
    return QDateTime();
  return value("lastRepeaterUpdate").toDateTime();
}

void
Settings::repeaterUpdated() {
  setValue("lastRepeaterUpdate", QDateTime::currentDateTime());
}

bool
Settings::repeaterUpdateNeeded(unsigned period) const {
  QDateTime last = lastRepeaterUpdate();
  if (! last.isValid())
    return true;
  QDateTime now = QDateTime::currentDateTime();
  return last.daysTo(now) >= period;
}


bool
Settings::queryPosition() const {
  return value("queryPosition", false).toBool();
}

void
Settings::setQueryPosition(bool enable) {
  setValue("queryPosition", enable);
}

QString
Settings::locator() const {
  return value("locator","").toString();
}

void
Settings::setLocator(const QString &locator) {
  setValue("locator", locator);
}

QGeoCoordinate
Settings::position() const {
  return loc2deg(locator());
}

int
Settings::repeaterSearchRadius() const {
  return value("repeaterSource/repeaterSearchRadius", 50).toInt();
}
void
Settings::setRepeaterSearchRadius(int radius) {
  radius = std::min(150, std::max(20, radius));
  setValue("repeaterSource/repeaterSearchRadius", radius);
}


bool
Settings::repeaterBookSourceEnabled() const {
  return value("repeaterSource/repeaterBook", true).toBool();
}
void
Settings::enableRepeaterBookSource(bool enabled) {
  return setValue("repeaterSource/repeaterBook", enabled);
}

bool
Settings::repeaterMapSourceEnabled() const {
  return value("repeaterSource/repeaterMap", true).toBool();
}
void
Settings::enableRepeaterMapSource(bool enabled) {
  return setValue("repeaterSource/repeaterMap", enabled);
}

QByteArray
Settings::repeaterMapAPIToken() const {
  return value("repeaterSource/repeaterMapAPIToken", QByteArray()).toByteArray();
}
void
Settings::setRepeaterMapAPIToken(const QByteArray &token) {
  setValue("repeaterSource/repeaterMapAPIToken", token);
}

bool
Settings::hearhamSourceEnabled() const {
  return value("repeaterSource/hearham", false).toBool();
}
void
Settings::enableHearhamSource(bool enabled) {
  return setValue("repeaterSource/hearham", enabled);
}

bool
Settings::radioIdRepeaterSourceEnabled() const {
  return value("repeaterSource/radioId", true).toBool();
}
void
Settings::enableRadioIdRepeaterSource(bool enabled) {
  return setValue("repeaterSource/radioId", enabled);
}


RepeaterBookSource::Region
Settings::repeaterBookRegion() const {
  return value("repeaterBookRegion", RepeaterBookSource::Region::World).value<RepeaterBookSource::Region>();
}
void
Settings::setRepeaterBookRegion(RepeaterBookSource::Region region) {
  setValue("repeaterBookRegion", region);
}

QByteArray
Settings::repeaterBookAPIToken() const {
  return value("repeaterSource/repeaterBookAPIToken", QByteArray()).toByteArray();
}
void
Settings::setRepeaterBookAPIToken(const QByteArray &token) {
  setValue("repeaterSource/repeaterBookAPIToken", token);
}


bool
Settings::disableAutoDetect() const {
  return value("disableAutoDetect", false).toBool();
}
void
Settings::setDisableAutoDetect(bool disable) {
  setValue("disableAutoDetect", disable);
}

bool
Settings::updateCodeplug() const {
  return value("updateCodeplug", true).toBool();
}
void
Settings::setUpdateCodeplug(bool update) {
  setValue("updateCodeplug", update);
}

bool
Settings::updateDeviceClock() const {
  return value("updateDeviceClock", false).toBool();
}
void
Settings::setUpdateDeviceClock(bool update) {
  setValue("updateDeviceClock", update);
}

bool
Settings::autoEnableGPS() const {
  return value("autoEnableGPS", false).toBool();
}
void
Settings::setAutoEnableGPS(bool update) {
  setValue("autoEnableGPS", update);
}

bool
Settings::autoEnableRoaming() const {
  return value("autoEnableRoaming", false).toBool();
}
void
Settings::setAutoEnableRoaming(bool update) {
  setValue("autoEnableRoaming", update);
}

QDir
Settings::lastDirectory() const {
  return QDir(value("lastDir", QStandardPaths::standardLocations(QStandardPaths::HomeLocation).first()).toString());
}
void
Settings::setLastDirectoryDir(const QDir &dir) {
  setValue("lastDir", dir.absolutePath());
}

Codeplug::Flags
Settings::codePlugFlags() const {
  Codeplug::Flags flags;
  flags.setUpdateDeviceClock(updateDeviceClock());
  flags.setUpdateCodeplug(updateCodeplug());
  flags.setAutoEnableGPS(autoEnableGPS());
  flags.setAutoEnableRoaming(autoEnableRoaming());
  return flags;
}

bool
Settings::limitCallSignDBEntries() const {
  return value("limitCallSignDBEntries", false).toBool();
}
void
Settings::setLimitCallSignDBEnties(bool enable) {
  setValue("limitCallSignDBEntries", enable);
}

unsigned
Settings::maxCallSignDBEntries() const {
  return value("maxCallSignDBEntries", 1).toInt();
}
void
Settings::setMaxCallSignDBEntries(unsigned max) {
  setValue("maxCallSignDBEntries", max);
}

bool
Settings::selectUsingUserDMRID() {
  int num = beginReadArray("callSignDBPrefixes"); endArray();
  return value("selectCallSignDBUsingUserDMRID", true).toBool() || (0 == num);
}
void
Settings::setSelectUsingUserDMRID(bool enable) {
  setValue("selectCallSignDBUsingUserDMRID", enable);
}

QSet<unsigned>
Settings::callSignDBPrefixes() {
  QSet<unsigned> prefixes;
  int num = beginReadArray("callSignDBPrefixes");
  for (int i=0; i<num; i++) {
    setArrayIndex(i);
    bool ok=true; unsigned prefix = value("prefix").toInt(&ok);
    if (ok)
      prefixes.insert(prefix);
  }
  endArray();
  return prefixes;
}
void
Settings::setCallSignDBPrefixes(const QSet<unsigned> &prefixes) {
  beginWriteArray("callSignDBPrefixes");
  unsigned i = 0;
  foreach (unsigned prefix, prefixes) {
    setArrayIndex(i);
    setValue("prefix", prefix);
    i++;
  }
  endArray();
}

bool
Settings::ignoreVerificationWarning() const {
  return value("ignoreVerificationWarning", true).toBool();
}
void
Settings::setIgnoreVerificationWarning(bool ignore) {
  setValue("ignoreVerificationWarning", ignore);
}

bool
Settings::ignoreFrequencyLimits() const {
  return value("ignoreFrequencyLimits", false).toBool();
}
void
Settings::setIgnoreFrequencyLimits(bool ignore) {
  setValue("ignoreFrequencyLimits", ignore);
}

bool
Settings::holdTxWhileConnected() const {
  return value("holdTxWhileConnected", true).toBool();
}
void
Settings::setHoldTxWhileConnected(bool hold) {
  setValue("holdTxWhileConnected", hold);
  OpenRTXXModemInterface::setHoldTxWhileConnected(hold);
}

bool
Settings::showDMRFeatures() const {
  return value("showDMRFeatures", false).toBool();
}
void
Settings::setShowDMRFeatures(bool show) {
  setValue("showDMRFeatures", show);
}

bool
Settings::hideChannelNote() const {
  return value("hideChannelNote", false).toBool();
}
void
Settings::setHideChannelNote(bool hide) {
  setValue("hideChannelNote", hide);
}

bool
Settings::hideGSPNote() const {
  return value("hideGPSNote", false).toBool();
}

void
Settings::setHideGPSNote(bool hide) {
  setValue("hideGPSNote", hide);
}

bool
Settings::hideRoamingChannelNote() const {
  return value("hideRoamingChannelNote", false).toBool();
}

void
Settings::setHideRoamingChannelNote(bool hide) {
  setValue("hideRoamingChannelNote", hide);
}

bool
Settings::hideRoamingNote() const {
  return value("hideRoamingNote", false).toBool();
}

void
Settings::setHideRoamingNote(bool hide) {
  setValue("hideRoamingNote", hide);
}

bool
Settings::hideZoneNote() const {
  return value("hideZoneNote", false).toBool();
}

void
Settings::setHideZoneNote(bool hide) {
  setValue("hideZoneNote", hide);
}

bool
Settings::showDisclaimer() const {
  return value("showDisclaimer", true).toBool();
}
void
Settings::setShowDisclaimer(bool show) {
  setValue("showDisclaimer", show);
}

ConfigMergeVisitor::ItemStrategy
Settings::configMergeItemStrategy() const {
  return (ConfigMergeVisitor::ItemStrategy)value(
        "configMergeItemStrategy", (uint) ConfigMergeVisitor::ItemStrategy::Duplicate).toUInt();
}
void
Settings::setConfigMergeItemStrategy(ConfigMergeVisitor::ItemStrategy strategy) {
  setValue("configMergeItemStrategy", (uint)strategy);
}

ConfigMergeVisitor::SetStrategy
Settings::configMergeSetStrategy() const {
  return (ConfigMergeVisitor::SetStrategy)value(
        "configMergeSetStrategy", (uint) ConfigMergeVisitor::SetStrategy::Merge).toUInt();
}
void
Settings::setConfigMergeSetStrategy(ConfigMergeVisitor::SetStrategy strategy) {
  setValue("configMergeSetStrategy", (uint)strategy);
}


QByteArray
Settings::windowState(const QString &objName) const {
  if (objName.isEmpty())
    return QByteArray();
  return value(QString("windowState/%1").arg(objName), QByteArray()).toByteArray();
}

void
Settings::setWindowState(const QString &objName, const QByteArray &state) {
  if (objName.isEmpty())
    return;
  setValue(QString("windowState/%1").arg(objName), state);
}

QByteArray
Settings::headerState(const QString &objName) const {
  if (objName.isEmpty())
    return QByteArray();
  QString key = QString("headerState/%1").arg(objName);
  return value(key, QByteArray()).toByteArray();
}
void
Settings::setHeaderState(const QString &objName, const QByteArray &state) {
  if (objName.isEmpty())
    return;
  QString key = QString("headerState/%1").arg(objName);
  setValue(key, state);
}


bool
Settings::sortFilterEnabled(const QString &objName) const {
  if (objName.isEmpty())
    return false;
  QString key = QString("sortFilter/%1").arg(objName);
  return value(key, false).toBool();
}

void
Settings::enableSortFilter(const QString &objName, bool enable) {
  if (objName.isEmpty())
    return;
  QString key = QString("sortFilter/%1").arg(objName);
  setValue(key, enable);
}

bool
Settings::isUpdated() const {
  if (! contains("version"))
    return false;
  return VERSION_STRING == value("version").toString();
}
void
Settings::markUpdated() {
  setValue("version", VERSION_STRING);
}


/* ********************************************************************************************* *
 * Implementation of SettingsDialog
 * ********************************************************************************************* */
SettingsDialog::SettingsDialog(QWidget *parent)
  : QDialog(parent)
{
  setupUi(this);

  Settings settings;

  _source = QGeoPositionInfoSource::createDefaultSource(this);
  if (_source) {
    connect(_source, SIGNAL(positionUpdated(QGeoPositionInfo)),
            this, SLOT(positionUpdated(QGeoPositionInfo)));
    if (settings.queryPosition())
      _source->startUpdates();
  }

  queryLocation->setChecked(settings.queryPosition());
  locatorEntry->setText(settings.locator());
  if (queryLocation->isChecked())
    locatorEntry->setEnabled(false);
  Ui::SettingsDialog::searchRadius->setValue(settings.repeaterSearchRadius());

  Ui::SettingsDialog::repeaterBookEnable->setChecked(settings.repeaterBookSourceEnabled());
  switch (settings.repeaterBookRegion()) {
  case RepeaterBookSource::World: Ui::SettingsDialog::repeaterBookRegion->setCurrentIndex(0); break;
  case RepeaterBookSource::NorthAmerica: Ui::SettingsDialog::repeaterBookRegion->setCurrentIndex(1); break;
  }
  Ui::SettingsDialog::repeaterBookAPIToken->setText(QString::fromLatin1(settings.repeaterBookAPIToken()));

  Ui::SettingsDialog::repeaterMapEnable->setChecked(settings.repeaterMapSourceEnabled());
  Ui::SettingsDialog::repeatermapAPIToken->setText(settings.repeaterMapAPIToken().toHex());
  Ui::SettingsDialog::hearhamEnable->setChecked(settings.hearhamSourceEnabled());
  Ui::SettingsDialog::radioIdEnable->setChecked(settings.radioIdRepeaterSourceEnabled());

  connect(Ui::SettingsDialog::ignoreFrequencyLimits, SIGNAL(toggled(bool)),
          this, SLOT(onIgnoreFrequencyLimitsSet(bool)));
  connect(queryLocation, SIGNAL(toggled(bool)), this, SLOT(onSystemLocationToggled(bool)));

  Ui::SettingsDialog::disableAutoDetect->setChecked(settings.disableAutoDetect());
  Ui::SettingsDialog::updateCodeplug->setChecked(settings.updateCodeplug());
  Ui::SettingsDialog::updateDeviceClock->setChecked(settings.updateDeviceClock());
  Ui::SettingsDialog::autoEnableGPS->setChecked(settings.autoEnableGPS());
  Ui::SettingsDialog::autoEnableRoaming->setChecked(settings.autoEnableRoaming());
  Ui::SettingsDialog::ignoreVerificationWarnings->setChecked(settings.ignoreVerificationWarning());
  Ui::SettingsDialog::ignoreFrequencyLimits->setChecked(settings.ignoreFrequencyLimits());
  Ui::SettingsDialog::showDMRFeatures->setChecked(settings.showDMRFeatures());

  Ui::SettingsDialog::dbLimitEnable->setChecked(settings.limitCallSignDBEntries());
  if (! settings.limitCallSignDBEntries())
    Ui::SettingsDialog::dbLimit->setEnabled(false);
  Ui::SettingsDialog::dbLimit->setValue(settings.maxCallSignDBEntries());
  Ui::SettingsDialog::useUserId->setChecked(settings.selectUsingUserDMRID());
  if (settings.selectUsingUserDMRID())
    Ui::SettingsDialog::prefixes->setEnabled(false);
  QSet<unsigned> prefs = settings.callSignDBPrefixes();
  QStringList prefs_text;
  foreach (unsigned prefix, prefs) {
    prefs_text.append(QString::number(prefix));
  }
  Ui::SettingsDialog::prefixes->setText(prefs_text.join(", "));

  connect(Ui::SettingsDialog::dbLimitEnable, SIGNAL(toggled(bool)), this, SLOT(onDBLimitToggled(bool)));
  connect(Ui::SettingsDialog::useUserId, SIGNAL(toggled(bool)), this, SLOT(onUseUserDMRIdToggled(bool)));

  // qRTX: program preferences only. The radio's own settings are on the Device Settings page.
  setWindowTitle(tr("qRTX Preferences"));
  tabWidget->setTabText(tabWidget->indexOf(programmingTab), tr("General"));
  radioProgrammingBox->setTitle(tr("Codeplug"));
  radioInterfaceBox->setTitle(tr("Connection"));
  label_14->setText(tr("Disable auto-detect"));
  _holdTx = new QCheckBox();
  _holdTx->setChecked(settings.holdTxWhileConnected());
  _holdTx->setToolTip(tr("While qRTX talks to the radio over USB, the radio does not start to "
                         "transmit and shows \"PC: TX locked\". RF from the antenna can reset "
                         "the USB connection. Switch it off only for tests that transmit while "
                         "qRTX reads the radio, e.g. the mic level in Live Values. Needs firmware "
                         "with ORTX-NOTX."));
  formLayout_5->addRow(tr("Block TX while connected"), _holdTx);

  // Sources of the M17 reflector list (used by the reflector directory).
  _reflectorBox = new QGroupBox(tr("M17 Reflector List"));
  auto reflectorForm = new QFormLayout(_reflectorBox);
  _dvrefUrl = new QLineEdit(settings.value("m17Reflectors/dvrefUrl",
                                           M17ReflectorList::defaultDVRefUrl()).toString());
  _dvrefUrl->setToolTip(tr("Reflector directory the list is downloaded from (DVRef API)."));
  _hostFileUrl = new QLineEdit(settings.value("m17Reflectors/hostFileUrl",
                                              M17ReflectorList::defaultHostFileUrl()).toString());
  _hostFileUrl->setToolTip(tr("Fallback if the directory is not reachable (M17Hosts.txt format)."));
  auto resetUrls = new QPushButton(tr("Restore Defaults"));
  connect(resetUrls, &QPushButton::clicked, this, [this]() {
    _dvrefUrl->setText(M17ReflectorList::defaultDVRefUrl());
    _hostFileUrl->setText(M17ReflectorList::defaultHostFileUrl());
  });
  reflectorForm->addRow(tr("Directory"), _dvrefUrl);
  reflectorForm->addRow(tr("Fallback host file"), _hostFileUrl);
  reflectorForm->addRow(QString(), resetUrls);
  verticalLayout_2->insertWidget(verticalLayout_2->indexOf(radioProgrammingBox)+1, _reflectorBox);

  // Folder of the backups (flash, calibration, full device backups).
  _backupBox = new QGroupBox(tr("Backups"));
  auto backupForm = new QFormLayout(_backupBox);
  _backupDir = new QLineEdit(QDir::toNativeSeparators(OpenRTXUV390::backupDirectory()));
  _backupDir->setToolTip(tr("Folder where qRTX saves the backups of the radio. Created when "
                            "needed."));
  auto browseBackup = new QPushButton(tr("Choose..."));
  connect(browseBackup, &QPushButton::clicked, this, [this]() {
    QString dir = QFileDialog::getExistingDirectory(
          this, tr("Backup Folder"), QDir::fromNativeSeparators(_backupDir->text().trimmed()));
    if (! dir.isEmpty())
      _backupDir->setText(QDir::toNativeSeparators(dir));
  });
  auto openBackup = new QPushButton(tr("Open"));
  connect(openBackup, &QPushButton::clicked, this, [this]() {
    QString dir = QDir::fromNativeSeparators(_backupDir->text().trimmed());
    if (dir.isEmpty())
      dir = OpenRTXUV390::defaultBackupDirectory();
    QDir().mkpath(dir);
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
  });
  auto defaultBackup = new QPushButton(tr("Default"));
  connect(defaultBackup, &QPushButton::clicked, this, [this]() {
    _backupDir->setText(QDir::toNativeSeparators(OpenRTXUV390::defaultBackupDirectory()));
  });
  auto backupRow = new QHBoxLayout();
  backupRow->addWidget(_backupDir, 1);
  backupRow->addWidget(browseBackup);
  backupRow->addWidget(openBackup);
  backupRow->addWidget(defaultBackup);
  backupForm->addRow(tr("Folder"), backupRow);
  // Backups of earlier versions stay where they are, qRTX does not move them.
  QDir legacy(OpenRTXUV390::legacyBackupDirectory());
  QStringList oldBackups = legacy.entryList(
        {"flash-*.bin", "calibration-*.bin", "device-*.ortxdev", "devmem-before-write-*.bin"},
        QDir::Files);
  if ((! oldBackups.isEmpty())
      && (QDir::cleanPath(legacy.absolutePath())
          != QDir::cleanPath(QDir(OpenRTXUV390::backupDirectory()).absolutePath()))) {
    auto oldLabel = new QLabel(tr("%1 backups of earlier qRTX versions stay in\n%2")
                               .arg(oldBackups.count())
                               .arg(QDir::toNativeSeparators(legacy.absolutePath())));
    oldLabel->setWordWrap(true);
    oldLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto openOld = new QPushButton(tr("Open"));
    connect(openOld, &QPushButton::clicked, this, [legacy]() {
      QDesktopServices::openUrl(QUrl::fromLocalFile(legacy.absolutePath()));
    });
    auto oldRow = new QHBoxLayout();
    oldRow->addWidget(oldLabel, 1);
    oldRow->addWidget(openOld, 0, Qt::AlignTop);
    backupForm->addRow(tr("Earlier"), oldRow);
  }
  verticalLayout_2->insertWidget(verticalLayout_2->indexOf(_reflectorBox)+1, _backupBox);

  connect(Ui::SettingsDialog::showDMRFeatures, &QCheckBox::toggled,
          this, &SettingsDialog::updateDMRVisibility);
  // Keep the boxes compact, the free space goes below them.
  for (auto box: QList<QGroupBox *>{radioInterfaceBox, radioProgrammingBox, callSignDBBox,
                                    _reflectorBox, _backupBox})
    box->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::Maximum);
  verticalLayout_2->addStretch(1);
  updateDMRVisibility(Ui::SettingsDialog::showDMRFeatures->isChecked());

  resize(620, minimumSizeHint().height());
}


SettingsDialog::~SettingsDialog() {
}


bool
SettingsDialog::systemLocationEnabled() const {
  return queryLocation->isChecked();
}

QString
SettingsDialog::locator() const {
  return locatorEntry->text().simplified();
}

void
SettingsDialog::onSystemLocationToggled(bool enabled) {
  locatorEntry->setEnabled(! enabled);
  if (enabled && _source)
    _source->startUpdates();
  else if (_source)
    _source->stopUpdates();
}

void
SettingsDialog::onIgnoreFrequencyLimitsSet(bool enabled) {
  if (enabled) {
    Ui::SettingsDialog::ignoreFrequencyLimits->setText(tr("Warning!"));
  } else {
    Ui::SettingsDialog::ignoreFrequencyLimits->setText("");
  }
}

void
SettingsDialog::positionUpdated(const QGeoPositionInfo &info) {
  logDebug() << "Application: Current position: " << info.coordinate().toString();
  if (info.isValid() && queryLocation->isChecked()) {
    locatorEntry->setText(deg2loc(info.coordinate()));
  }
}

void
SettingsDialog::updateDMRVisibility(bool dmr) {
  // Everything below only matters for DMR codeplugs and the DMR databases.
  tabWidget->setTabVisible(tabWidget->indexOf(dataSourcesTab), dmr);
  callSignDBBox->setVisible(dmr);
  QList<QWidget *> dmrRows = {label_4, autoEnableGPS, label_5, autoEnableRoaming,
                              label_19, updateDeviceClock};
  for (auto w: dmrRows)
    w->setVisible(dmr);
  tabWidget->tabBar()->setVisible(dmr);
  // A hidden tab still counts for the size of the tab widget, unless its size is ignored.
  dataSourcesTab->setSizePolicy(dmr ? QSizePolicy::Preferred : QSizePolicy::Ignored,
                                dmr ? QSizePolicy::Preferred : QSizePolicy::Ignored);
  if (isVisible())
    resize(width(), minimumSizeHint().height());
}

void
SettingsDialog::onDBLimitToggled(bool enable) {
  Ui::SettingsDialog::dbLimit->setEnabled(enable);
}

void
SettingsDialog::onUseUserDMRIdToggled(bool enable) {
  Ui::SettingsDialog::prefixes->setEnabled(! enable);
}


void
SettingsDialog::accept() {
  Settings settings;
  // Backup folder: the default is not stored, so that it follows the documents folder.
  QString backup = QDir::cleanPath(QDir::fromNativeSeparators(_backupDir->text().trimmed()));
  if (backup.isEmpty() || (backup == "."))
    backup = OpenRTXUV390::defaultBackupDirectory();
  if (! QDir().mkpath(backup)) {
    QMessageBox::warning(this, tr("Backup Folder"),
                         tr("The folder %1 cannot be created. Choose another one.")
                         .arg(QDir::toNativeSeparators(backup)));
    return;
  }
  if (backup == QDir::cleanPath(OpenRTXUV390::defaultBackupDirectory()))
    settings.remove(OpenRTXUV390::backupDirectoryKey());
  else
    settings.setValue(OpenRTXUV390::backupDirectoryKey(), backup);

  settings.setQueryPosition(queryLocation->isChecked());
  settings.setLocator(locatorEntry->text().simplified());
  settings.setRepeaterSearchRadius(Ui::SettingsDialog::searchRadius->value());
  settings.setDisableAutoDetect(disableAutoDetect->isChecked());
  settings.enableRepeaterBookSource(Ui::SettingsDialog::repeaterBookEnable->isChecked());
  if (0 == Ui::SettingsDialog::repeaterBookRegion->currentIndex())
    settings.setRepeaterBookRegion(RepeaterBookSource::World);
  else
    settings.setRepeaterBookRegion(RepeaterBookSource::NorthAmerica);
  settings.setRepeaterBookAPIToken(Ui::SettingsDialog::repeaterBookAPIToken->text().toLatin1());
  
  settings.enableRepeaterMapSource(Ui::SettingsDialog::repeaterMapEnable->isChecked());
  settings.setRepeaterMapAPIToken(
    QByteArray::fromHex(Ui::SettingsDialog::repeatermapAPIToken->text().simplified().toLatin1()));
  settings.enableHearhamSource(Ui::SettingsDialog::hearhamEnable->isChecked());
  settings.enableRadioIdRepeaterSource(Ui::SettingsDialog::radioIdEnable->isChecked());

  settings.setUpdateCodeplug(updateCodeplug->isChecked());
  settings.setUpdateDeviceClock(updateDeviceClock->isChecked());
  settings.setAutoEnableGPS(autoEnableGPS->isChecked());
  settings.setAutoEnableRoaming(autoEnableRoaming->isChecked());
  settings.setIgnoreVerificationWarning(ignoreVerificationWarnings->isChecked());
  settings.setIgnoreFrequencyLimits(ignoreFrequencyLimits->isChecked());
  settings.setShowDMRFeatures(showDMRFeatures->isChecked());
  settings.setLimitCallSignDBEnties(dbLimitEnable->isChecked());
  settings.setMaxCallSignDBEntries(dbLimit->value());
  settings.setSelectUsingUserDMRID(useUserId->isChecked());

  QStringList prefs_text = prefixes->text().split(",");
  QSet<unsigned> prefs;
  foreach (QString pref, prefs_text) {
    bool ok=true; unsigned prefix = pref.toUInt(&ok);
    if (ok)
      prefs.insert(prefix);
  }
  settings.setCallSignDBPrefixes(prefs);
  settings.setHoldTxWhileConnected(_holdTx->isChecked());

  QString dvref = _dvrefUrl->text().trimmed(), hosts = _hostFileUrl->text().trimmed();
  if (dvref.isEmpty() || (dvref == M17ReflectorList::defaultDVRefUrl()))
    settings.remove("m17Reflectors/dvrefUrl");
  else
    settings.setValue("m17Reflectors/dvrefUrl", dvref);
  if (hosts.isEmpty() || (hosts == M17ReflectorList::defaultHostFileUrl()))
    settings.remove("m17Reflectors/hostFileUrl");
  else
    settings.setValue("m17Reflectors/hostFileUrl", hosts);

  QDialog::accept();
}



