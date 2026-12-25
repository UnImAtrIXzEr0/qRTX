#include "tyt_firmware_flasher.hh"
#include "logger.hh"
#include <QElapsedTimer>

/** Longest time a single DFU download (incl. a sector erase) may take. */
static const qint64 DownloadTimeoutMs = 30000;
#include <QThread>
#include <QtEndian>

#define USB_VID 0x0483
#define USB_PID 0xdf11

#define REQUEST_TYPE_TO_HOST    0xA1
#define REQUEST_TYPE_TO_DEVICE  0x21
#define REQUEST_DNLOAD          1
#define REQUEST_UPLOAD          2
#define REQUEST_GETSTATUS       3

#define STATE_DNBUSY       4
#define STATE_DNLOAD_IDLE  5

static const unsigned TransferSize = 1024;
static const int BootloaderSize = 0xC000;

TyTFirmwareFlasher::TyTFirmwareFlasher(const USBDeviceDescriptor &descr, const ErrorStack &err,
                                       QObject *parent)
  : DFUDevice(descr, err, parent)
{
  // pass...
}

QList<USBDeviceDescriptor>
TyTFirmwareFlasher::detect() {
  return DFUDevice::detect(USB_VID, USB_PID);
}

QList<TyTFirmwareFlasher::Sector>
TyTFirmwareFlasher::firmwareSectors() {
  // STM32F40x: 4 x 16 kB, 1 x 64 kB, 7 x 128 kB. Sectors 0-2 hold the TYT bootloader.
  return {
    {0x0800C000, 0x4000},
    {0x08010000, 0x10000},
    {0x08020000, 0x20000}, {0x08040000, 0x20000}, {0x08060000, 0x20000},
    {0x08080000, 0x20000}, {0x080A0000, 0x20000}, {0x080C0000, 0x20000},
    {0x080E0000, 0x20000}
  };
}

bool
TyTFirmwareFlasher::readBootloader(QByteArray &data, const ErrorStack &err) {
  if (! isOpen()) {
    errMsg(err) << "Radio not open.";
    return false;
  }
  // One upload, block 2, without setting an address: the bootloader reads from the start of
  // the flash (radio_tool usb-dump-bootloader).
  data.resize(BootloaderSize);
  int n = libusb_control_transfer(_dev, REQUEST_TYPE_TO_HOST, REQUEST_UPLOAD, 2, 0,
                                  (unsigned char *)data.data(), BootloaderSize, 10000);
  if (n < 0) {
    errMsg(err) << "Cannot read the bootloader: " << libusb_strerror((libusb_error)n) << ".";
    data.clear();
    return false;
  }
  data.truncate(n);
  get_status();
  if (data.isEmpty() || (0x21 == uint8_t(data.at(0)))) {
    errMsg(err) << "The radio did not send its bootloader. Switch it off, start it in bootloader "
                   "mode again and read before anything else.";
    data.clear();
    return false;
  }
  // The start of the bootloader is its vector table, the stack pointer lies in RAM.
  uint32_t sp = qFromLittleEndian<quint32>(data.constData());
  if ((sp & 0xFFF00000) != 0x20000000) {
    errMsg(err) << "The data read does not look like a bootloader (stack pointer 0x"
                << QString::number(sp, 16) << ").";
    data.clear();
    return false;
  }
  logInfo() << "Read " << data.size() << " bytes of bootloader.";
  return true;
}

QString
TyTFirmwareFlasher::identify(const ErrorStack &err) {
  if (! command(QByteArray::fromHex("a201"), err))
    return QString();
  QByteArray data(1024, 0);
  if (0 != upload(0, (uint8_t *)data.data(), data.size(), err))
    return QString();
  _model = QString::fromLatin1(data.constData(), qstrnlen(data.constData(), data.size())).trimmed();
  return _model;
}

bool
TyTFirmwareFlasher::isSupportedModel(const QString &model) {
  // Bootloader names as listed by dmrconfig (radio.c): "MD-UV380" (TYT MD-UV380), "MD-UV390"
  // (TYT MD-UV390, Retevis RT3S), "DM-1701" (Baofeng DM-1701, untested in qRTX), "DR780" (TYT
  // MD-380, Retevis RT3) and "MD390" (TYT MD-390).
  return TyTFirmware::matchesBootloader(TyTFirmware::Model::UV3x0, model)
      || TyTFirmware::matchesBootloader(TyTFirmware::Model::DM1701, model)
      || TyTFirmware::matchesBootloader(TyTFirmware::Model::MD380, model);
}

TyTFirmwareFlasher::FirmwareKind
TyTFirmwareFlasher::firmwareKind(const TyTFirmware &firmware) {
  // OpenRTX contains its USB identification "OpenRTX <platform> <version> ORTXSEG1 ...". It must
  // name the platform of the container model (the key the bootloader decrypts with).
  QByteArray own = "OpenRTX " + TyTFirmware::openrtxPlatform(firmware.model()).toLatin1() + " ";
  bool openrtx = false;
  for (const TyTFirmware::Region &r: firmware.regions()) {
    if (r.data.contains(own))
      return FirmwareKind::OpenRTXMatching;
    if (r.data.contains("ORTXSEG1") || r.data.contains("OpenRTX "))
      openrtx = true;
  }
  return openrtx ? FirmwareKind::OpenRTXOther : FirmwareKind::Other;
}

bool
TyTFirmwareFlasher::command(const QByteArray &cmd, const ErrorStack &err) {
  if (wait_idle(err)) {
    errMsg(err) << "The radio does not get ready.";
    return false;
  }
  if (! downloadBlock(0, cmd, err))
    return false;
  return 0 == wait_idle(err);
}

bool
TyTFirmwareFlasher::downloadBlock(unsigned value, const QByteArray &data, const ErrorStack &err) {
  int n = libusb_control_transfer(_dev, REQUEST_TYPE_TO_DEVICE, REQUEST_DNLOAD, value, 0,
                                  (unsigned char *)data.constData(), data.size(), 5000);
  if (n < 0) {
    errMsg(err) << "Cannot send data to the radio: " << libusb_strerror((libusb_error)n) << ".";
    return false;
  }
  // The request runs when the status is asked for; the radio may then ask for time. Wait by
  // time, not by the number of polls: erasing a 128 kB sector of the STM32F405 takes up to
  // 2-4 s (datasheet), the radio's poll timeout may be short.
  QElapsedTimer timer; timer.start();
  while (timer.elapsed() < DownloadTimeoutMs) {
    if (get_status(err))
      return false;
    if (0 != _status.status) {
      errMsg(err) << "The radio rejected the data (DFU status " << _status.status
                  << ", state " << _status.state << ").";
      return false;
    }
    if (STATE_DNLOAD_IDLE == _status.state)
      return true;
    if (STATE_DNBUSY != _status.state) {
      errMsg(err) << "Unexpected DFU state " << _status.state << " after a download.";
      return false;
    }
    QThread::msleep(qMax(1u, unsigned(_status.poll_timeout)));
  }
  errMsg(err) << "The radio did not finish a download within " << DownloadTimeoutMs/1000 << " s.";
  return false;
}

bool
TyTFirmwareFlasher::write(const TyTFirmware &firmware, const Progress &progress,
                          const ErrorStack &err)
{
  if (! firmware.check(err))
    return false;
  if (! isSupportedModel(_model)) {
    errMsg(err) << "Refusing to write a firmware: the radio in bootloader mode reports '" << _model
                << "', only MD-UV380/390, RT3S, MD-380/390 and DM-1701 are supported.";
    return false;
  }
  if (! TyTFirmware::matchesBootloader(firmware.model(), _model)) {
    errMsg(err) << "Refusing to write a firmware: it is made for the " << firmware.modelName()
                << ", the radio in bootloader mode reports '" << _model << "'.";
    return false;
  }
  if (FirmwareKind::OpenRTXOther == firmwareKind(firmware)) {
    errMsg(err) << "Refusing to write a firmware: the image is OpenRTX for another radio.";
    return false;
  }

  // Split every region on sector boundaries and check that it is fully covered.
  struct Piece { uint32_t address; QByteArray data; };
  QList<Piece> pieces;
  QList<Sector> sectors = firmwareSectors();
  for (int r=0; r<firmware.regions().size(); r++) {
    const TyTFirmware::Region &region = firmware.regions().at(r);
    QByteArray enc = firmware.encryptedRegion(r);
    uint32_t addr = region.address, end = region.address + region.data.size();
    while (addr < end) {
      const Sector *sec = nullptr;
      foreach (const Sector &s, sectors)
        if ((addr >= s.start) && (addr < (s.start+s.size))) { sec = &s; break; }
      if (nullptr == sec) {
        errMsg(err) << "Address 0x" << QString::number(addr, 16) << " is not in the firmware area.";
        return false;
      }
      uint32_t pieceEnd = qMin(end, sec->start + sec->size);
      pieces.append({addr, enc.mid(addr - region.address, pieceEnd - addr)});
      addr = pieceEnd;
    }
  }

  qint64 total = firmware.size(), done = 0;
  logInfo() << "Write " << total << " bytes of firmware in " << pieces.size() << " sectors.";

  if (! command(QByteArray::fromHex("9131"), err)) {
    errMsg(err) << "The radio did not accept the firmware upgrade command.";
    return false;
  }

  foreach (const Piece &p, pieces) {
    if (progress)
      progress(done, total, tr("Erasing sector at 0x%1").arg(p.address, 8, 16, QChar('0')));
    QByteArray cmd(5, 0); cmd[0] = 0x41;
    qToLittleEndian<quint32>(p.address, cmd.data()+1);
    if (! downloadBlock(0, cmd, err)) {
      errMsg(err) << "Cannot erase the sector at 0x" << QString::number(p.address, 16) << ".";
      return false;
    }
  }

  foreach (const Piece &p, pieces) {
    QByteArray cmd(5, 0); cmd[0] = 0x21;
    qToLittleEndian<quint32>(p.address, cmd.data()+1);
    if (! downloadBlock(0, cmd, err)) {
      errMsg(err) << "Cannot set the address 0x" << QString::number(p.address, 16) << ".";
      return false;
    }
    // Blocks are numbered from 2: the radio writes block n to address + (n-2)*1024.
    for (qint64 off=0, block=2; off<p.data.size(); off+=TransferSize, block++) {
      if (! downloadBlock(block, p.data.mid(off, TransferSize), err)) {
        errMsg(err) << "Cannot write at 0x" << QString::number(p.address + off, 16) << ".";
        return false;
      }
      done += qMin(qint64(TransferSize), p.data.size()-off);
      if (progress)
        progress(done, total, tr("Writing"));
    }
  }

  logInfo() << "Firmware written.";
  return true;
}

bool
TyTFirmwareFlasher::reboot(const ErrorStack &err) {
  if (wait_idle(err))
    return false;
  // The radio may drop off the bus right away, do not treat that as an error.
  QByteArray cmd = QByteArray::fromHex("9105");
  libusb_control_transfer(_dev, REQUEST_TYPE_TO_DEVICE, REQUEST_DNLOAD, 0, 0,
                          (unsigned char *)cmd.data(), cmd.size(), 1000);
  get_status();
  return true;
}
