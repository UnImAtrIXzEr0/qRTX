#include "openrtx_uv390.hh"
#include "openrtx_rtxc.hh"
#include <QtEndian>
#include "uv390_limits.hh"
#include "config.hh"
#include "logger.hh"
#include <QDir>
#include <QFile>
#include <QDateTime>
#include <QStandardPaths>
#include <QThread>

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
                    {OpenRTXXModemInterface::interfaceInfo()})
        });
}

QString
OpenRTXUV390::backupDirectory() {
  return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
      .filePath("openrtx-uv390-backups");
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
OpenRTXUV390::run() {
  if (StatusDownload == _task) {
    if ((nullptr == _dev) || (! _dev->isOpen())) {
      _task = StatusError;
      emit downloadError(this);
      return;
    }
    if (! download()) {
      _dev->close();
      _task = StatusError;
      emit downloadError(this);
      return;
    }
    _dev->close();
    _task = StatusIdle;
    emit downloadFinished(this, &codeplug());
  } else if (StatusUpload == _task) {
    if ((nullptr == _dev) || (! _dev->isOpen())) {
      _task = StatusError;
      emit uploadError(this);
      return;
    }
    if (! upload()) {
      _dev->close();
      _task = StatusError;
      emit uploadError(this);
      return;
    }
    _dev->close();
    _task = StatusIdle;
    emit uploadComplete(this);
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
  if (! _dev->readFlash(image, full ? FlashSize : ReadSize,
                        [this](int p) { emit downloadProgress(p); },
                        120000, _errorStack, &secRegs)) {
    errMsg(_errorStack) << "Cannot read flash of the radio.";
    return false;
  }

  // Keep a backup of the flash content
  QDir dir(backupDirectory());
  if (dir.mkpath(".")) {
    QString filename = dir.filePath(
          QString("flash-%1.bin").arg(QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss")));
    QFile file(filename);
    // Only the codeplug part, a full device backup is saved separately below.
    QByteArray part = image.left(ReadSize);
    if (file.open(QIODevice::WriteOnly) && (part.size() == file.write(part))) {
      logInfo() << "Saved flash backup to " << filename << ".";
      file.close();
      QFile::remove(dir.filePath("latest.bin"));
      QFile::copy(filename, dir.filePath("latest.bin"));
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

  if (full) {
    QString name = saveDeviceBackup(secRegs, image);
    if (name.isEmpty()) {
      errMsg(_errorStack) << "Cannot save the full device backup in " << backupDirectory() << ".";
      return false;
    }
    logInfo() << "Saved full device backup to " << name << (secRegs.isEmpty()
                 ? " (firmware cannot read the calibration, flash only)." : ".");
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
  QFile file(QDir(backupDirectory()).filePath("latest.bin"));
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

  if (rtxc) {
    // Replacing the TyT codeplug needs a backup of it first (any read creates one).
    if (! QFile::exists(QDir(backupDirectory()).filePath("latest.bin"))) {
      errMsg(_errorStack) << "Read the codeplug from the radio first: writing an OpenRTX "
                             "codeplug replaces the TyT channels, a backup is needed.";
      return false;
    }
    logInfo() << "Firmware reads OpenRTX codeplugs (RTXC), write it to "
              << Qt::hex << OpenRTXRTXC::FlashAddress << "h.";
  } else if (_codeplugFlags.updateCodeplug()) {
    // Keep settings unknown to qdmr: start from the latest read, if requested.
    if (loadLatestBackup())
      logInfo() << "Update codeplug from latest flash backup in " << backupDirectory() << ".";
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

  emit transferStatus(tr("Writing the codeplug to the radio..."));
  // Writing takes the first 60% of the progress, reading back the rest.
  if (! _dev->writeFlash(segments, [this](int p) { emit uploadProgress(p*60/100); }, 120000,
                         _errorStack)) {
    errMsg(_errorStack) << "Cannot write codeplug to the radio.";
    return false;
  }
  _dev->close();

  return verifyUpload(segments);
}

bool
OpenRTXUV390::verifyUpload(const QList<OpenRTXXModemInterface::Segment> &segments) {
  // The radio confirms each block it received, not that the flash holds it. It restarts after
  // the transfer: wait for it, read the codeplug area back and compare.
  qint64 end = 0;
  for (const OpenRTXXModemInterface::Segment &seg: segments)
    end = qMax(end, qint64(seg.first) + seg.second.size());

  // Give the radio time to leave the bus before looking for it again.
  emit transferStatus(tr("The radio restarts. Waiting for it to come back..."));
  QThread::msleep(1500);
  USBDeviceDescriptor port; QString ident;
  if (! OpenRTXXModemInterface::waitForRadio(port, ident)) {
    errMsg(_errorStack) << "The codeplug was sent, but the radio did not come back to check it. "
                           "Read the codeplug from the radio to see what it holds.";
    return false;
  }
  emit transferStatus(tr("Reading the codeplug back to check it..."));
  OpenRTXXModemInterface dev(port, _errorStack);
  QByteArray image;
  if ((! dev.isOpen())
      || (! dev.readFlash(image, end, [this](int p) { emit uploadProgress(60 + p*40/100); },
                          30000, _errorStack))) {
    errMsg(_errorStack) << "The codeplug was sent, but could not be read back to check it. "
                           "Read the codeplug from the radio to see what it holds.";
    return false;
  }
  dev.close();

  for (const OpenRTXXModemInterface::Segment &seg: segments) {
    if (image.mid(seg.first, seg.second.size()) != seg.second) {
      errMsg(_errorStack) << "The radio does not hold the codeplug that was written (difference "
                             "in the area at 0x" << QString::number(seg.first, 16)
                          << "). Write it again; if that fails too, the flash memory of the radio "
                             "may be faulty.";
      return false;
    }
  }
  logInfo() << "Read the codeplug back from the radio, it matches.";
  return true;
}
