#include "openrtx_uv390.hh"
#include "openrtx_rtxc.hh"
#include "openrtx_devmem.hh"
#include "openrtx_msgtemplates.hh"
#include <QtEndian>
#include "uv390_limits.hh"
#include "config.hh"
#include "logger.hh"
#include <QDir>
#include <QFile>
#include <QDateTime>
#include <QStandardPaths>
#include <QSettings>
#include <QThread>
#include <memory>

RadioLimits *OpenRTXUV390::_limits = nullptr;


OpenRTXUV390::OpenRTXUV390(OpenRTXXModemInterface *device, QObject *parent)
  : Radio(parent), _name("MD-UV3x0 / RT3S (OpenRTX)"), _dev(device), _codeplug(), _codeplugFlags(),
    _config(nullptr), _fullBackup(false)
{
  if (_dev)
    _dev->setParent(nullptr);
}

OpenRTXUV390::~OpenRTXUV390() {
  if (_dev) {
    if (_dev->isOpen())
      _dev->close();
    _dev->deleteLater();
    _dev = nullptr;
  }
}

const QString &
OpenRTXUV390::name() const {
  return _name;
}

void
OpenRTXUV390::setPlatform(const QString &platform) {
  _platform = platform;
  _codeplug.setMD3x0("MD-3x0" == platform);
  if ("DM-1701" == platform)
    _name = "DM-1701 (OpenRTX, untested)";
  else if ("MD-3x0" == platform)
    _name = "MD-380/390, RT3 (OpenRTX, partly tested)";
  else
    _name = "MD-UV3x0 / RT3S (OpenRTX)";
}

const RadioLimits &
OpenRTXUV390::limits() const {
  if (nullptr == _limits)
    _limits = new UV390Limits(true);
  return *_limits;
}

const Codeplug &
OpenRTXUV390::codeplug() const {
  return _codeplug;
}

Codeplug &
OpenRTXUV390::codeplug() {
  return _codeplug;
}

RadioInfo
OpenRTXUV390::defaultRadioInfo() {
  return RadioInfo(
        RadioInfo::OpenRTXUV390, "openrtx-uv390", "MD-UV3x0 / RT3S (OpenRTX)", "OpenRTX",
        {OpenRTXXModemInterface::interfaceInfo()},
        QList<RadioInfo>{
          RadioInfo(RadioInfo::OpenRTXUV390, "MD-UV380", "OpenRTX",
                    {OpenRTXXModemInterface::interfaceInfo()}),
          RadioInfo(RadioInfo::OpenRTXUV390, "MD-UV390", "OpenRTX",
                    {OpenRTXXModemInterface::interfaceInfo()}),
          RadioInfo(RadioInfo::OpenRTXUV390, "RT3S", "OpenRTX",
                    {OpenRTXXModemInterface::interfaceInfo()}),
          RadioInfo(RadioInfo::OpenRTXUV390, "MD-380", "OpenRTX",
                    {OpenRTXXModemInterface::interfaceInfo()}),
          RadioInfo(RadioInfo::OpenRTXUV390, "MD-390", "OpenRTX",
                    {OpenRTXXModemInterface::interfaceInfo()}),
          RadioInfo(RadioInfo::OpenRTXUV390, "DM-1701", "OpenRTX",
                    {OpenRTXXModemInterface::interfaceInfo()})
        });
}

const char *
OpenRTXUV390::backupDirectoryKey() {
  return "backup/directory";
}

QString
OpenRTXUV390::defaultBackupDirectory() {
  return QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
      .filePath("qRTX/Backups");
}

QString
OpenRTXUV390::backupDirectory() {
  QString dir = QSettings().value(backupDirectoryKey()).toString().trimmed();
  if (dir.isEmpty())
    return defaultBackupDirectory();
  return QDir::cleanPath(dir);
}

QString
OpenRTXUV390::legacyBackupDirectory() {
  return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
      .filePath("openrtx-uv390-backups");
}

/* Working copies (latest read, channels on the radio at the last read) stay in the application
 * data folder: they are compared with on the next write and must not get lost when the user picks
 * another backup folder. Each kind of radio has its own: the channels saved on an MD-380 are not
 * those of an RT3S. The MD-UV3x0 keeps the place of earlier versions. */
QString
OpenRTXUV390::workDirectory() const {
  if (_platform.isEmpty() || ("MD-UV3x0" == _platform))
    return legacyBackupDirectory();
  return QDir(legacyBackupDirectory()).filePath(_platform);
}


void
OpenRTXUV390::setFullBackup(bool enable) {
  _fullBackup = enable;
}

QString
OpenRTXUV390::saveDeviceBackup(const QByteArray &secRegs, const QByteArray &flash) {
  QDir dir(backupDirectory());
  if (! dir.mkpath("."))
    return QString();

  QByteArray header(64, 0);
  memcpy(header.data(), "ORTXDEV1", 8);
  qToLittleEndian<quint32>(1, header.data()+8);
  qToLittleEndian<quint32>(secRegs.size(), header.data()+12);
  qToLittleEndian<quint32>(flash.size(), header.data()+16);

  QString filename = dir.filePath(
        QString("device-%1.ortxdev").arg(QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss")));
  QFile file(filename);
  if (! file.open(QIODevice::WriteOnly))
    return QString();
  bool ok = (header.size() == file.write(header))
      && (secRegs.size() == file.write(secRegs))
      && (flash.size() == file.write(flash));
  file.close();
  if (! ok) {
    QFile::remove(filename);
    return QString();
  }
  return filename;
}

bool
OpenRTXUV390::canCancelDownload() const {
  return true;
}

bool
OpenRTXUV390::startDownload(const TransferFlags &flags, const ErrorStack &err) {
  if (StatusIdle != _task)
    return false;

  _task = StatusDownload;
  _errorStack = err;

  if (flags.blocking()) {
    run();
    return (StatusIdle == _task);
  }

  if (_dev && _dev->isOpen())
    _dev->moveToThread(this);
  start();
  return true;
}

bool
OpenRTXUV390::startUpload(Config *config, const Codeplug::Flags &flags, const ErrorStack &err) {
  if (StatusIdle != _task)
    return false;

  if (_config)
    delete _config;
  if (! (_config = config))
    return false;
  _config->setParent(this);

  _task = StatusUpload;
  _errorStack = err;
  _codeplugFlags = flags;

  if (flags.blocking()) {
    run();
    return (StatusIdle == _task);
  }

  if (_dev && _dev->isOpen())
    _dev->moveToThread(this);
  start();
  return true;
}

bool
OpenRTXUV390::startUploadCallsignDB(UserDatabase *db, const CallsignDB::Flags &selection,
                                    const ErrorStack &err)
{
  Q_UNUSED(db); Q_UNUSED(selection);
  errMsg(err) << "OpenRTX does not use a call-sign DB.";
  return false;
}

bool
OpenRTXUV390::startUploadSatelliteConfig(SatelliteDatabase *db, const TransferFlags &flags,
                                         const ErrorStack &err)
{
  Q_UNUSED(db); Q_UNUSED(flags);
  errMsg(err) << "OpenRTX does not support a satellite config.";
  return false;
}


void
OpenRTXUV390::closeDevice() {
  // reconnect() leaves no device behind if the radio did not come back or the user cancelled.
  if (_dev)
    _dev->close();
}

void
OpenRTXUV390::run() {
  // The radio restarts several times: keep the polls of this program off the port until the end.
  OpenRTXXModemInterface::Transfer transfer;
  if (StatusDownload == _task) {
    if ((nullptr == _dev) || (! _dev->isOpen())) {
      _task = StatusError;
      emit downloadError(this);
      return;
    }
    if (! download()) {
      closeDevice();
      _task = StatusError;
      emit downloadError(this);
      return;
    }
    closeDevice();
    _task = StatusIdle;
    emit downloadFinished(this, &codeplug());
  } else if (StatusUpload == _task) {
    if ((nullptr == _dev) || (! _dev->isOpen())) {
      _task = StatusError;
      emit uploadError(this);
      return;
    }
    if (! upload()) {
      closeDevice();
      _task = StatusError;
      emit uploadError(this);
      return;
    }
    closeDevice();
    _task = StatusIdle;
    emit uploadComplete(this);
  }
}


bool
OpenRTXUV390::saveFlashBackup(const QByteArray &image, const QByteArray &secRegs) {
  bool saved = false;
  QDir dir(backupDirectory());
  if (! dir.mkpath("."))
    logWarn() << "Cannot create the backup folder " << dir.absolutePath() << ".";
  if (dir.exists()) {
    QString filename = dir.filePath(
          QString("flash-%1.bin").arg(QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss")));
    QFile file(filename);
    if (file.open(QIODevice::WriteOnly) && (image.size() == file.write(image))) {
      saved = true;
      logInfo() << "Saved flash backup to " << filename << ".";
      file.close();
      QDir work(workDirectory());
      if (work.mkpath(".")) {
        QFile::remove(work.filePath("latest.bin"));
        QFile::copy(filename, work.filePath("latest.bin"));
      }
    } else {
      logWarn() << "Cannot save flash backup to " << filename << ".";
    }
    // Calibration data and hardware info, never edited, only kept for a later restore.
    if (! secRegs.isEmpty()) {
      QString calName = filename;
      calName.replace("flash-", "calibration-");
      QFile cal(calName);
      if (cal.open(QIODevice::WriteOnly) && (secRegs.size() == cal.write(secRegs))) {
        logInfo() << "Saved calibration backup to " << calName << ".";
        cal.close();
        if (! QFile::exists(dir.filePath("calibration-first.bin")))
          QFile::copy(calName, dir.filePath("calibration-first.bin"));
      } else {
        logWarn() << "Cannot save calibration backup to " << calName << ".";
      }
    }
  }
  return saved;
}


const OpenRTXUV390::DeviceSettings &
OpenRTXUV390::deviceSettings() const {
  return _deviceSettings;
}

void
OpenRTXUV390::readDeviceSettings() {
  ErrorStack err;
  QMap<QString, QString> values;
  if (_dev->readSettings(values, err)) {
    _deviceSettings.values = values;
    _dev->readDefaults(_deviceSettings.defaults);
    _dev->readDescriptions(_deviceSettings.descriptions);
  } else if (_dev->hasCapability("SET")) {
    _deviceSettings.error = err.format(" ");
    logWarn() << "Cannot read the device settings: " << _deviceSettings.error;
  } else {
    // Not an error: older firmware. If the radio does not answer at all, reading the flash says so.
    logInfo() << "The radio did not send device settings.";
  }
}

bool
OpenRTXUV390::download() {
  emit downloadStarted();

  QByteArray image, secRegs;
  bool full = _fullBackup;
  _fullBackup = false;
  emit transferStatus(full ? tr("Reading the complete flash memory and the calibration...")
                           : tr("Reading the codeplug from the radio..."));
  // Before the transfer: the radio restarts after it.
  _deviceSettings = DeviceSettings();
  if (! full)
    readDeviceSettings();
  _dev->setReadCancelled([this]() { return downloadCancelled(); });
  if (! _dev->readFlash(image, full ? FlashSize : ReadSize,
                        [this](int p) { emit downloadProgress(p); },
                        120000, _errorStack, &secRegs)) {
    errMsg(_errorStack) << "Cannot read flash of the radio.";
    return false;
  }
  if (downloadCancelled())
    return false;

  saveFlashBackup(image.left(ReadSize), secRegs);

  if (full) {
    QString name = saveDeviceBackup(secRegs, image);
    if (name.isEmpty()) {
      errMsg(_errorStack) << "Cannot save the full device backup in " << backupDirectory() << ".";
      return false;
    }
    setProperty("deviceBackupFile", name);
    logInfo() << "Saved full device backup to " << name << (secRegs.isEmpty()
                 ? " (firmware cannot read the calibration, flash only)." : ".");
  }

  // Channels saved on the radio (device memory): part of a full read, otherwise read on their
  // own. Without them the codeplug is still complete, the device memory is then left alone.
  // The message templates follow them in the same area of the flash.
  _codeplug.setDeviceMemory(QByteArray());
  _codeplug.setMessageTemplates(QByteArray());
  if (image.size() >= qint64(OpenRTXMessageTemplates::Address + OpenRTXMessageTemplates::AreaSize)) {
    QByteArray area = image.mid(OpenRTXDeviceMemory::Address, OpenRTXDeviceMemory::AreaSize);
    saveDeviceMemorySnapshot(area);
    _codeplug.setDeviceMemory(area);
    _codeplug.setMessageTemplates(image.mid(OpenRTXMessageTemplates::Address,
                                            OpenRTXMessageTemplates::AreaSize));
  } else if (_dev->hasCapability("RANGE")) {
    QByteArray area, templates; ErrorStack devmemErr;
    if (reconnect(tr("The radio restarts. Waiting for it to read the saved channels..."),
                  devmemErr)
        && readDeviceMemory(area, templates, devmemErr)) {
      _codeplug.setDeviceMemory(area);
      _codeplug.setMessageTemplates(templates);
    } else if (downloadCancelled()) {
      return false;
    } else {
      logWarn() << "Cannot read the channels saved on the radio (device memory), they are "
                   "not shown and will not be changed: " << devmemErr.format(" ");
    }
  } else {
    logInfo() << "The firmware cannot read a part of the flash (no RANGE), the channels saved "
                 "on the radio are not read.";
  }

  // Copy codeplug regions
  for (int n=0; n<_codeplug.image(0).numElements(); n++) {
    DFUFile::Element &el = _codeplug.image(0).element(n);
    if ((el.address() + el.data().size()) > image.size()) {
      errMsg(_errorStack) << "Flash image too small for codeplug element at "
                          << Qt::hex << el.address() << "h.";
      return false;
    }
    memcpy(el.data().data(), image.constData()+el.address(), el.data().size());
  }

  return true;
}

bool
OpenRTXUV390::loadLatestBackup() {
  QFile file(QDir(workDirectory()).filePath("latest.bin"));
  if (! file.open(QIODevice::ReadOnly))
    return false;
  QByteArray image = file.readAll();
  file.close();

  for (int n=0; n<_codeplug.image(0).numElements(); n++) {
    DFUFile::Element &el = _codeplug.image(0).element(n);
    if ((el.address() + el.data().size()) > image.size())
      return false;
  }
  for (int n=0; n<_codeplug.image(0).numElements(); n++) {
    DFUFile::Element &el = _codeplug.image(0).element(n);
    memcpy(el.data().data(), image.constData()+el.address(), el.data().size());
  }
  return true;
}

bool
OpenRTXUV390::upload() {
  emit uploadStarted();

  // Firmware with an RTXC reader gets the native OpenRTX codeplug in the former TyT channel
  // area. Older firmware keeps reading the TyT codeplug.
  // The format follows the one identification that was checked: a later reply that got lost must
  // not turn an RTXC write into a TyT write.
  if (! _dev->verifyRadio(_errorStack))
    return false;
  bool rtxc = _dev->hasCapability("RTXC");
  _codeplug.setRTXC(rtxc);

  // The TyT codeplug of the MD-380/390 has another layout than the one encoded here.
  if ((! rtxc) && ("MD-3x0" == _platform)) {
    errMsg(_errorStack) << "The firmware on this MD-380/390 cannot read a codeplug written by "
                           "qRTX yet. Update the firmware first (it needs 'RTXC'). Nothing was "
                           "written.";
    return false;
  }

  // A radio qRTX was never tested with: save what is on it now, before every write.
  if (OpenRTXXModemInterface::isUntestedPlatform(_platform)) {
    emit transferStatus(tr("Saving the memory of the radio before writing..."));
    QByteArray image, secRegs;
    if ((! _dev->readFlash(image, ReadSize, nullptr, 120000, _errorStack, &secRegs))
        || (! saveFlashBackup(image, secRegs))) {
      errMsg(_errorStack) << "The memory of the radio could not be saved in " << backupDirectory()
                          << ". Nothing was written.";
      return false;
    }
    if (! reconnect(tr("The radio restarts. Waiting for it to write the codeplug..."),
                    _errorStack))
      return false;
  }

  if (rtxc) {
    // Replacing the TyT codeplug needs a backup of it first (any read creates one).
    if (! QFile::exists(QDir(workDirectory()).filePath("latest.bin"))) {
      errMsg(_errorStack) << "Read the codeplug from the radio first: writing an OpenRTX "
                             "codeplug replaces the TyT channels, a backup is needed.";
      return false;
    }
    logInfo() << "Firmware reads OpenRTX codeplugs (RTXC), write it to "
              << Qt::hex << OpenRTXRTXC::FlashAddress << "h.";
  } else if (_codeplugFlags.updateCodeplug()) {
    // Keep settings unknown to qdmr: start from the latest read, if requested.
    if (loadLatestBackup())
      logInfo() << "Update codeplug from latest flash backup in " << workDirectory() << ".";
    else
      logInfo() << "No flash backup found, write a new codeplug.";
  }

  logDebug() << "Encode codeplug.";
  if (! _codeplug.encode(_config, _codeplugFlags, _errorStack)) {
    errMsg(_errorStack) << "Cannot encode codeplug.";
    return false;
  }

  QList<OpenRTXXModemInterface::Segment> segments;
  for (int n=0; n<_codeplug.image(0).numElements(); n++) {
    const DFUFile::Element &el = _codeplug.image(0).element(n);
    // RTXC: only the channel area changes, the rest stays as it is.
    if (rtxc && (OpenRTXRTXC::FlashAddress != el.address()))
      continue;
    segments.append({el.address(), el.data()});
  }

  // Channels saved on the radio, only if the configuration has the bank "Device Memory"
  if (_codeplug.writesDeviceMemory()) {
    if (! (rtxc && _dev->hasCapability("RANGE"))) {
      errMsg(_errorStack) << "The firmware on the radio cannot write the memory bank '"
                          << OpenRTXDeviceMemory::bankName() << "' (no 'RANGE' capability). "
                             "Update the firmware or delete that bank.";
      return false;
    }
    const QByteArray &area = _codeplug.encodedDeviceMemory();
    bool same = false;
    if (! checkDeviceMemoryUnchanged(area, same))
      return false;
    // Only written if it differs from what is on the radio.
    if (same)
      logInfo() << "Channels saved on the radio unchanged, not written.";
    else
      segments.append({OpenRTXDeviceMemory::Address, area});
  }

  // Message templates, only if they changed since the last read
  if (rtxc && _dev->hasCapability("RANGE") && _codeplug.writesMessageTemplates())
    segments.append({OpenRTXMessageTemplates::Address, _codeplug.encodedMessageTemplates()});

  emit transferStatus(tr("Writing the codeplug to the radio..."));
  // Writing takes the first 60% of the progress, reading back the rest.
  if (! _dev->writeFlash(segments, [this](int p) { emit uploadProgress(p*60/100); }, 120000,
                         _errorStack)) {
    errMsg(_errorStack) << "Cannot write codeplug to the radio.";
    return false;
  }
  _dev->close();

  if (! verifyUpload(segments))
    return false;
  if (_codeplug.writesDeviceMemory())
    saveDeviceMemorySnapshot(_codeplug.encodedDeviceMemory());
  return true;
}


void
OpenRTXUV390::saveDeviceMemorySnapshot(const QByteArray &area) {
  QDir dir(workDirectory());
  if (! dir.mkpath("."))
    return;
  QFile file(dir.filePath("devmem-latest.bin"));
  if ((! file.open(QIODevice::WriteOnly)) || (area.size() != file.write(area)))
    logWarn() << "Cannot save the device memory copy in " << workDirectory() << ".";
}


bool
OpenRTXUV390::reconnect(const QString &status, const ErrorStack &err) {
  if (_dev) {
    if (_dev->isOpen())
      _dev->close();
    _dev->deleteLater();
    _dev = nullptr;
  }
  emit transferStatus(status);
  // A cancelled download does not wait for the radio. Uploads cannot be cancelled.
  auto cancelled = [this]() { return downloadCancelled(); };
  // Give the radio time to leave the bus before looking for it again.
  QThread::msleep(1500);
  _dev = OpenRTXXModemInterface::connectRadio(45000, cancelled, err);
  if (nullptr == _dev) {
    errMsg(err) << "No connection to the radio after its restart.";
    return false;
  }
  _dev->setReadCancelled(cancelled);
  return true;
}


bool
OpenRTXUV390::readDeviceMemory(QByteArray &area, QByteArray &templates, const ErrorStack &err) {
  emit transferStatus(tr("Reading the channels and message templates saved on the radio..."));
  // One read for both: every transfer restarts the radio.
  const unsigned int size = OpenRTXMessageTemplates::Address + OpenRTXMessageTemplates::AreaSize
      - OpenRTXDeviceMemory::Address;
  QByteArray all;
  if (! _dev->readRange(all, OpenRTXDeviceMemory::Address, size, nullptr, err))
    return false;
  area = all.left(OpenRTXDeviceMemory::AreaSize);
  templates = all.mid(OpenRTXMessageTemplates::Address - OpenRTXDeviceMemory::Address,
                      OpenRTXMessageTemplates::AreaSize);
  saveDeviceMemorySnapshot(area);
  return true;
}


bool
OpenRTXUV390::checkDeviceMemoryUnchanged(const QByteArray &newArea, bool &same) {
  same = false;
  emit transferStatus(tr("Checking the channels saved on the radio..."));
  QByteArray current;
  if (! _dev->readRange(current, OpenRTXDeviceMemory::Address, OpenRTXDeviceMemory::AreaSize,
                        nullptr, _errorStack)) {
    errMsg(_errorStack) << "Cannot read the channels saved on the radio to check them.";
    return false;
  }

  QByteArray known;
  QFile file(QDir(workDirectory()).filePath("devmem-latest.bin"));
  if (file.open(QIODevice::ReadOnly))
    known = file.readAll();

  logInfo() << "Channels saved on the radio before writing: "
            << OpenRTXDeviceMemory::usedSlots(current) << ", last read: "
            << (known.isEmpty() ? QString("none") : QString::number(OpenRTXDeviceMemory::usedSlots(known)))
            << ", to write: " << OpenRTXDeviceMemory::usedSlots(newArea) << ".";

  // Keep a dated copy of what the radio holds before it is replaced.
  if ((current != newArea) && (! OpenRTXDeviceMemory::isEmpty(current))) {
    QDir().mkpath(backupDirectory());
    QString name = QDir(backupDirectory()).filePath(
          QString("devmem-before-write-%1.bin")
          .arg(QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss")));
    QFile copy(name);
    if (copy.open(QIODevice::WriteOnly) && (current.size() == copy.write(current)))
      logInfo() << "Saved the channels on the radio to " << name << ".";
    else
      logWarn() << "Cannot save the channels on the radio to " << name << ".";
  }

  if (current == newArea) {
    same = true;
  } else if ((current != known) && (! OpenRTXDeviceMemory::isEmpty(current))) {
    errMsg(_errorStack) << "The channels saved on the radio (memory bank '"
                        << OpenRTXDeviceMemory::bankName() << "') changed since they were "
                           "last read, e.g. by Save Channel on the radio. Nothing was written. "
                           "Read from the radio first, then write again, so that they are not "
                           "lost.";
    return false;
  }

  // The range read restarted the radio: connect again for the write.
  return reconnect(tr("The radio restarts. Waiting for it to write the codeplug..."),
                   _errorStack);
}

bool
OpenRTXUV390::verifyUpload(const QList<OpenRTXXModemInterface::Segment> &segments) {
  // The radio confirms each block it received, not that the flash holds it. It restarts after
  // the transfer: wait for it, read the codeplug area back and compare.
  // The device memory lies at the end of the flash: it is read back on its own.
  QList<OpenRTXXModemInterface::Segment> low, high;
  for (const OpenRTXXModemInterface::Segment &seg: segments)
    ((qint64(seg.first) + seg.second.size()) <= ReadSize ? low : high).append(seg);

  qint64 end = 0;
  for (const OpenRTXXModemInterface::Segment &seg: low)
    end = qMax(end, qint64(seg.first) + seg.second.size());

  // Give the radio time to leave the bus before looking for it again.
  emit transferStatus(tr("The radio restarts. Waiting for it to come back..."));
  QThread::msleep(1500);
  std::unique_ptr<OpenRTXXModemInterface> dev(
        OpenRTXXModemInterface::connectRadio(45000, nullptr, _errorStack));
  if (! dev) {
    errMsg(_errorStack) << "The codeplug was sent, but qRTX could not connect to the radio again "
                           "to check it. "
                           "Read the codeplug from the radio to see what it holds.";
    return false;
  }
  emit transferStatus(tr("Reading the codeplug back to check it..."));
  QByteArray image;
  if (! dev->readFlash(image, end, [this](int p) { emit uploadProgress(60 + p*40/100); },
                       30000, _errorStack)) {
    errMsg(_errorStack) << "The codeplug was sent, but could not be read back to check it. "
                           "Read the codeplug from the radio to see what it holds.";
    return false;
  }
  dev->close();

  for (const OpenRTXXModemInterface::Segment &seg: low) {
    if (image.mid(seg.first, seg.second.size()) != seg.second) {
      errMsg(_errorStack) << "The radio does not hold the codeplug that was written (difference "
                             "in the area at 0x" << QString::number(seg.first, 16)
                          << "). Write it again; if that fails too, the flash memory of the radio "
                             "may be faulty.";
      return false;
    }
  }
  logInfo() << "Read the codeplug back from the radio, it matches.";

  for (const OpenRTXXModemInterface::Segment &seg: high) {
    if (! reconnect(tr("The radio restarts. Waiting for it to check the saved channels..."),
                    _errorStack)) {
      errMsg(_errorStack) << "The channels saved on the radio were sent, but could not be "
                             "checked. Read from the radio to see what it holds.";
      return false;
    }
    QByteArray back;
    if (! _dev->readRange(back, seg.first, seg.second.size(), nullptr, _errorStack)) {
      errMsg(_errorStack) << "The channels saved on the radio were sent, but could not be "
                             "read back to check them.";
      return false;
    }
    _dev->close();
    if (back != seg.second) {
      errMsg(_errorStack) << "The radio does not hold the saved channels that were written "
                             "(area at 0x" << QString::number(seg.first, 16) << "). Write "
                             "again.";
      return false;
    }
    logInfo() << "Read the saved channels back from the radio, they match.";
  }
  return true;
}
