#include "openrtx_xmodem.hh"
#include "usbserial.hh"
#include "logger.hh"
#include <QSerialPortInfo>
#include <QElapsedTimer>
#include <QtEndian>
#include <QDateTime>
#include <QThread>
#include <QRegularExpression>
#include <atomic>
#include <algorithm>
#include <QHash>
#include <QSet>
#include <QMutex>
#include <QFileInfo>
#include <QLockFile>
#include <QCoreApplication>
#include <memory>

#define USB_VID 0x0483
#define USB_PID 0x5740

#define SOH 0x01
#define STX 0x02
#define EOT 0x04
#define ACK 0x06
#define NAK 0x15
#define CAN 0x18
#define CRC 0x43

#define SECTOR_SIZE 4096
#define BLOCK_SIZE  1024
#define MAX_SEGMENTS 64
/** Time to wait for the rest of a packet or a reply. */
#define PACKET_TIMEOUT 5000
/** Time to wait for the radio to write a block (may include a sector erase). */
#define WRITE_TIMEOUT 15000
#define MAX_RETRIES 10


OpenRTXXModemInterface::OpenRTXXModemInterface(const USBDeviceDescriptor &descriptor,
                                               const ErrorStack &err, QObject *parent,
                                               int busyTimeout)
  : QSerialPort(parent)
{
  if (USBDeviceInfo::Class::Serial != descriptor.interfaceClass()) {
    errMsg(err) << "Cannot open serial port for a non-serial descriptor: "
                << descriptor.description();
    return;
  }
  openPort(descriptor.device().toString(), err, busyTimeout);
}

OpenRTXXModemInterface::OpenRTXXModemInterface(const QString &portName, const ErrorStack &err,
                                               QObject *parent, int busyTimeout)
  : QSerialPort(parent)
{
  openPort(portName, err, busyTimeout);
}

static std::atomic<int> openConnections(0);
static std::atomic<qint64> lastClose(0);
/** Running codeplug transfers, see OpenRTXXModemInterface::Transfer. */
static std::atomic<int> transfers(0);

/** Longest time a connection waits for a background poll: one command of it, with retries. */
#define BACKGROUND_TIMEOUT 8000

static QMutex backgroundLock;
/** Connections waiting for a background poll to end. */
static std::atomic<int> backgroundWaiting(0);
/** True in the thread that holds the lock. */
static thread_local bool inBackground = false;

OpenRTXXModemInterface::BackgroundAccess::BackgroundAccess() {
  backgroundLock.lock();
  inBackground = true;
}

OpenRTXXModemInterface::BackgroundAccess::~BackgroundAccess() {
  inBackground = false;
  backgroundLock.unlock();
}

bool
OpenRTXXModemInterface::BackgroundAccess::giveWay(int own) const {
  return (backgroundWaiting > 0) || (transfers > 0) || (openConnections > own);
}

OpenRTXXModemInterface::Transfer::Transfer() {
  transfers++;
}

OpenRTXXModemInterface::Transfer::~Transfer() {
  transfers--;
}

OpenRTXXModemInterface::~OpenRTXXModemInterface() {
  close();
}

void
OpenRTXXModemInterface::close() {
  if (_counted) {
    _counted = false;
    openConnections--;
    lastClose = QDateTime::currentMSecsSinceEpoch();
  }
  _verified = false;
  _ident.clear();
  QSerialPort::close();
}

bool
OpenRTXXModemInterface::recentlyBusy(int ms) {
  return (transfers > 0) || (openConnections > 0)
      || ((QDateTime::currentMSecsSinceEpoch() - lastClose) < ms);
}

bool
OpenRTXXModemInterface::isSupportedPlatform(const QString &platform) {
  return ("MD-UV3x0" == platform) || ("MD-3x0" == platform) || ("DM-1701" == platform);
}

bool
OpenRTXXModemInterface::isUntestedPlatform(const QString &platform) {
  return ("DM-1701" == platform) || ("MD-3x0" == platform);
}

QString
OpenRTXXModemInterface::platformDisplayName(const QString &platform) {
  if ("MD-UV3x0" == platform)
    return tr("MD-UV380/390, RT3S");
  if ("MD-3x0" == platform)
    return tr("MD-380/390, RT3 (partly tested)");
  if ("DM-1701" == platform)
    return tr("DM-1701 (untested)");
  return platform;
}

QString
OpenRTXXModemInterface::platformOf(const QString &ident) {
  QStringList t = ident.split(' ', Qt::SkipEmptyParts);
  if ((t.size() < 2) || ("OpenRTX" != t.at(0)))
    return QString();
  return t.at(1);
}

OpenRTXXModemInterface::Compatibility
OpenRTXXModemInterface::compatibility(const QString &ident) {
  QStringList t = ident.split(' ', Qt::SkipEmptyParts);
  if (t.isEmpty())
    return Compatibility::NoAnswer;
  if ((t.size() < 2) || ("OpenRTX" != t.at(0)) || (! isSupportedPlatform(t.at(1))))
    return Compatibility::OtherDevice;
  if ((! t.contains("ORTXSEG1")) || (! t.contains("WL")))
    return Compatibility::FirmwareTooOld;
  return Compatibility::Supported;
}

QString
OpenRTXXModemInterface::compatibilityText(Compatibility c, const QString &ident) {
  switch (c) {
  case Compatibility::Supported:
    return tr("Compatible radio: %1").arg(ident);
  case Compatibility::NoAnswer:
    return tr("The device does not identify itself. qRTX only works with an MD-UV380/390, RT3S, "
              "MD-380/390, RT3 (partly tested) or DM-1701 (untested) running OpenRTX (DB2OE edition). "
              "Radios with the original firmware, older OpenRTX builds and other devices are not accessed.");
  case Compatibility::OtherDevice:
    return tr("Unsupported device '%1'. qRTX only works with an MD-UV380/390, RT3S, "
              "MD-380/390, RT3 (partly tested) or DM-1701 (untested) running OpenRTX (DB2OE edition); "
              "nothing was read or written.").arg(ident);
  case Compatibility::FirmwareTooOld:
    return tr("The OpenRTX firmware on the radio is too old ('%1'): it does not protect "
              "calibration and settings against writes. Update the firmware first; nothing was "
              "written.").arg(ident);
  }
  return QString();
}

bool
OpenRTXXModemInterface::verifyRadio(const ErrorStack &err) {
  if (_verified)
    return true;
  if (! isOpen()) {
    errMsg(err) << "Radio not open.";
    return false;
  }
  QString ident = identify();
  Compatibility c = compatibility(ident);
  if (Compatibility::Supported != c) {
    logWarn() << "Refusing to access the radio: " << (ident.isEmpty() ? "no answer" : ident) << ".";
    errMsg(err) << compatibilityText(c, ident);
    return false;
  }
  _verified = true;
  _ident = ident;
  return true;
}

const QString &
OpenRTXXModemInterface::ident() const {
  return _ident;
}

bool
OpenRTXXModemInterface::hasCapability(const QString &cap) const {
  return _ident.split(' ', Qt::SkipEmptyParts).contains(cap);
}

bool
OpenRTXXModemInterface::readBattery(BatteryCheck::Reading &reading, const ErrorStack &err) {
  reading = BatteryCheck::Reading();
  if (! verifyRadio(err))
    return false;
  if (! hasCapability("BATT"))
    return true;
  clear();
  if (! writeAll("ORTX-BATT\r\n", err))
    return false;
  QByteArray line;
  QElapsedTimer timer; timer.start();
  while (timer.elapsed() < 1000) {
    if (! readLine(line, 1000 - timer.elapsed()))
      break;
    if (BatteryCheck::parse(line, reading)) {
      logDebug() << "Battery: " << QString::fromLatin1(line) << ".";
      return true;
    }
  }
  errMsg(err) << "The radio did not report its battery.";
  return false;
}

bool
OpenRTXXModemInterface::readStatus(RadioStatus::Values &values, const ErrorStack &err) {
  values.clear();
  if (! verifyRadio(err))
    return false;
  if (! hasCapability("STAT")) {
    errMsg(err) << "The firmware of the radio cannot report live values (no ORTX-STAT).";
    return false;
  }
  clear();
  if (! writeAll("ORTX-STAT\r\n", err))
    return false;
  QByteArray line;
  QElapsedTimer timer; timer.start();
  while (timer.elapsed() < 1000) {
    if (! readLine(line, 1000 - timer.elapsed()))
      break;
    if (RadioStatus::parse(line, values))
      return true;
  }
  errMsg(err) << "The radio did not report its live values.";
  return false;
}

bool
OpenRTXXModemInterface::smsCommand(const QString &arg, QByteArray &reply,
                                   const ErrorStack &err, int timeout) {
  reply.clear();
  if (! verifyRadio(err))
    return false;
  if (! hasCapability("SMS")) {
    errMsg(err) << "The firmware of the radio cannot send messages from qRTX (no ORTX-SMS).";
    return false;
  }
  QByteArray cmd = "ORTX-SMS " + arg.toLatin1();
  // Never send an upper case 'C' after the command word: the backup menu reads it as XMODEM CRC
  // request. Commands, hex text and callsigns are lower case.
  if (cmd.mid(9).contains('C') || (cmd.size() > 95)) {
    errMsg(err) << "Invalid ORTX-SMS command.";
    return false;
  }
  clear();
  if (! writeAll(cmd + "\r\n", err))
    return false;
  QByteArray line;
  QElapsedTimer timer; timer.start();
  while (timer.elapsed() < timeout) {
    if (! readLine(line, timeout - timer.elapsed()))
      break;
    if (line.startsWith("OK ") || line.startsWith("ERR")) {
      reply = line;
      logDebug() << "ORTX-SMS " << arg.left(20) << ": " << QString::fromLatin1(line) << ".";
      return true;
    }
  }
  errMsg(err) << "The radio did not answer the message command.";
  return false;
}

bool
OpenRTXXModemInterface::sendSms(const QString &dest, const QByteArray &utf8, bool &accepted,
                                const ErrorStack &err) {
  accepted = false;
  QString call;
  if (! OpenRTXSms::validDestination(dest, &call)) {
    errMsg(err) << "Invalid destination '" << dest << "'.";
    return false;
  }
  if (utf8.isEmpty() || (utf8.size() > OpenRTXSms::MaxTextBytes)) {
    errMsg(err) << OpenRTXSms::errorText(utf8.isEmpty() ? "ERR EMPTY" : "ERR LEN");
    return false;
  }
  QByteArray reply;
  QStringList cmds = QStringList("clear") + OpenRTXSms::addCommands(utf8).replaceInStrings(
        QRegularExpression("^ORTX-SMS "), "");
  cmds.append("send " + call);
  for (const QString &cmd: cmds) {
    if (! smsCommand(cmd, reply, err))
      return false;
    if (! reply.startsWith("OK")) {
      errMsg(err) << OpenRTXSms::errorText(reply);
      return false;
    }
  }
  accepted = true;
  return true;
}

bool
OpenRTXXModemInterface::readSmsState(OpenRTXSms::State &state, const ErrorStack &err) {
  QByteArray reply;
  if (! smsCommand("state", reply, err))
    return false;
  if (! OpenRTXSms::parseState(reply, state)) {
    errMsg(err) << OpenRTXSms::errorText(reply);
    return false;
  }
  return true;
}

bool
OpenRTXXModemInterface::smsQuery(const QString &arg, QByteArray &reply, const ErrorStack &err) {
  for (int attempt=0; attempt<3; attempt++) {
    // The radio waits up to 1 s for its UI before it answers BUSY.
    if (! smsCommand(arg, reply, err, 2500))
      return false;
    if (! reply.startsWith("ERR BUSY"))
      break;
    QThread::msleep(300);
  }
  if (! reply.startsWith("OK")) {
    errMsg(err) << OpenRTXSms::errorText(reply);
    return false;
  }
  return true;
}

bool
OpenRTXXModemInterface::readSmsList(int &count, int &unread, QList<quint32> &seqs,
                                    const ErrorStack &err) {
  QByteArray reply;
  if (! smsQuery("list", reply, err))
    return false;
  if (! OpenRTXSms::parseList(reply, count, unread, seqs)) {
    errMsg(err) << OpenRTXSms::errorText(reply);
    return false;
  }
  return true;
}

bool
OpenRTXXModemInterface::readSmsInfo(quint32 seq, OpenRTXSms::Info &info, const ErrorStack &err) {
  QByteArray reply;
  if (! smsQuery(QString("info %1").arg(seq), reply, err))
    return false;
  if ((! OpenRTXSms::parseInfo(reply, info)) || (info.sequence != seq)) {
    errMsg(err) << OpenRTXSms::errorText(reply);
    return false;
  }
  return true;
}

bool
OpenRTXXModemInterface::readSmsText(OpenRTXSms::Info &info, const ErrorStack &err) {
  info.text.clear();
  while (info.text.size() < info.length) {
    QByteArray reply, data; quint32 seq = 0; int offset = 0;
    if (! smsQuery(QString("read %1 %2").arg(info.sequence).arg(info.text.size()), reply, err))
      return false;
    if ((! OpenRTXSms::parseRead(reply, seq, offset, data)) || (seq != info.sequence)
        || (offset != info.text.size())) {
      errMsg(err) << OpenRTXSms::errorText(reply);
      return false;
    }
    if (data.isEmpty())
      break;
    info.text.append(data);
  }
  return true;
}

bool
OpenRTXXModemInterface::deleteSms(quint32 seq, const ErrorStack &err) {
  if (! verifyRadio(err))
    return false;
  if (! hasCapability("SMSDEL")) {
    errMsg(err) << "The firmware of the radio cannot delete messages from qRTX.";
    return false;
  }
  QByteArray reply;
  if (smsQuery(QString("delete %1").arg(seq), reply, err))
    return true;
  return reply.startsWith("ERR NOTFOUND");
}

bool
OpenRTXXModemInterface::requestBootloader(const std::function<bool()> &cancelled,
                                          const ErrorStack &err) {
  if (! verifyRadio(err))
    return false;
  if (! hasCapability("BOOT")) {
    errMsg(err) << "The firmware on the radio cannot switch to bootloader mode by itself. Start "
                   "bootloader mode with PTT and the button above it.";
    return false;
  }
  clear();
  if (! writeAll("ORTX-BOOTLOADER\r\n", err))
    return false;

  // The radio answers "OK ASK" at once, the final answer comes when the user has pressed a key on
  // the radio, or after its own 30 s timeout.
  QByteArray line;
  QElapsedTimer timer; timer.start();
  while (timer.elapsed() < 40000) {
    if (cancelled && cancelled()) {
      errMsg(err) << "Cancelled. Press ESC on the radio to leave its question.";
      return false;
    }
    if (! readLine(line, 500))
      continue;
    if ("OK ASK" == line) {
      logDebug() << "Radio asks the user to confirm bootloader mode.";
    } else if ("OK BOOTLOADER" == line) {
      logInfo() << "Radio confirmed, switching to bootloader mode.";
      return true;
    } else if ("ERR CANCELLED" == line) {
      errMsg(err) << "Cancelled on the radio.";
      return false;
    } else if ("ERR TIMEOUT" == line) {
      errMsg(err) << "No answer on the radio within 30 seconds.";
      return false;
    } else if ("ERR LAYOUT" == line) {
      errMsg(err) << "This firmware build cannot switch to bootloader mode safely. Start bootloader "
                     "mode with PTT and the button above it.";
      return false;
    } else if (line.startsWith("BUSY")) {
      errMsg(err) << "The radio is busy (transmitting or transferring data).";
      return false;
    }
  }
  errMsg(err) << "No answer from the radio.";
  return false;
}

bool
OpenRTXXModemInterface::waitForRadio(USBDeviceDescriptor &port, QString &ident, int timeout,
                                     const std::function<bool()> &cancelled) {
  std::unique_ptr<OpenRTXXModemInterface> dev(
        connectRadio(timeout, cancelled, ErrorStack(), &port));
  if (! dev)
    return false;
  ident = dev->ident();
  return true;
}

OpenRTXXModemInterface *
OpenRTXXModemInterface::connectRadio(int timeout, const std::function<bool()> &cancelled,
                                     const ErrorStack &err, USBDeviceDescriptor *port) {
  QElapsedTimer timer; timer.start();
  // Why the port could not be opened the last time, for the error message.
  ErrorStack openErr;
  while (timer.elapsed() < timeout) {
    if (cancelled && cancelled())
      return nullptr;
    foreach (const USBDeviceDescriptor &candidate, detect()) {
      ErrorStack portErr;
      std::unique_ptr<OpenRTXXModemInterface> dev(
            new OpenRTXXModemInterface(candidate, portErr, nullptr, 0));
      openErr = portErr;
      if (dev->isOpen() && dev->verifyRadio()) {
        if (port)
          *port = candidate;
        return dev.release();
      }
    }
    QThread::msleep(500);
  }
  if (! openErr.isEmpty())
    errMsg(err) << openErr.format(" ");
  return nullptr;
}

bool
OpenRTXXModemInterface::isWritableArea(uint32_t address, uint32_t len) {
  // Same areas as the firmware whitelist (core/backup.c): TyT codeplug part 1, TyT channel area
  // (holds the OpenRTX codeplug), former DMR database area up to the device memory, device
  // memory (channels and stations saved on the radio, its own region).
  static const uint32_t areas[][2] = {
    { 0x002000, 0x040000 }, { 0x110000, 0x1A0000 }, { 0x200000, 0xFA0000 },
    { 0xFA0000, 0xFB0000 } };
  if (0 == len)
    return false;
  for (auto &a: areas)
    if ((address >= a[0]) && (address < a[1]) && (len <= (a[1] - address)))
      return true;
  return false;
}

USBDeviceInfo
OpenRTXXModemInterface::interfaceInfo() {
  // Safe to probe: identification is a single ASCII line ("ORTX?"), see identify().
  return USBDeviceInfo(USBDeviceInfo::Class::Serial, USB_VID, USB_PID, true);
}

/** What the last identification on each port gave: true = OpenRTX answered, false = no OpenRTX
 * answer. Ports missing here were never asked. Used to put the radio first when another device
 * with the same USB ID is connected. */
static QHash<QString, bool> &probeResults() {
  static QHash<QString, bool> results;
  return results;
}
static QMutex probeResultsLock;

static void
rememberProbe(const QString &port, bool isOpenRTX) {
  QMutexLocker lock(&probeResultsLock);
  probeResults().insert(port, isOpenRTX);
}

QList<USBDeviceDescriptor>
OpenRTXXModemInterface::detect(bool saveOnly) {
  Q_UNUSED(saveOnly);
  QList<USBDeviceDescriptor> ports = USBSerial::detect(USB_VID, USB_PID, true);
  QMutexLocker lock(&probeResultsLock);
  // Forget unplugged ports, a different device may get the same name next time.
  QSet<QString> present;
  foreach (const USBDeviceDescriptor &p, ports)
    present.insert(p.device().toString());
  for (auto it=probeResults().begin(); it!=probeResults().end();) {
    if (present.contains(it.key()))
      it++;
    else
      it = probeResults().erase(it);
  }
  auto rank = [](const USBDeviceDescriptor &p) {
    auto it = probeResults().constFind(p.device().toString());
    if (probeResults().constEnd() == it)
      return 1;
    return it.value() ? 0 : 2;
  };
  std::stable_sort(ports.begin(), ports.end(), [&rank](const USBDeviceDescriptor &a,
                   const USBDeviceDescriptor &b) { return rank(a) < rank(b); });
  return ports;
}

bool
OpenRTXXModemInterface::findRadio(USBDeviceDescriptor &port, QString &ident, int timeout,
                                  int busyTimeout) {
  ident.clear();
  QList<USBDeviceDescriptor> ports = detect();
  port = ports.isEmpty() ? USBDeviceDescriptor() : ports.first();
  foreach (const USBDeviceDescriptor &candidate, ports) {
    OpenRTXXModemInterface dev(candidate, ErrorStack(), nullptr, busyTimeout);
    if (! dev.isOpen())
      continue;
    QString id = dev.identify(timeout);
    dev.close();
    if (! id.isEmpty()) {
      port = candidate;
      ident = id;
      return true;
    }
  }
  if (ports.count() > 1)
    logWarn() << "None of the " << ports.count() << " ports with USB ID 0483:5740 answered as OpenRTX.";
  return false;
}

/** Names the program that holds the lock file of a serial port (Linux), empty if unknown. */
static QString
portUser(const QString &portName) {
#ifdef Q_OS_LINUX
  // Qt programs, qRTX too, lock a serial port with a file like /var/lock/LCK..ttyACM0.
  foreach (const QString &dir, QStringList({"/var/lock", "/run/lock"})) {
    qint64 pid = 0; QString host, app;
    QLockFile lock(QString("%1/LCK..%2").arg(dir, QString(portName).replace('/', '_')));
    if (lock.getLockInfo(&pid, &host, &app) && (pid > 0) && (pid != QCoreApplication::applicationPid()))
      return QString("%1, process %2").arg(app.isEmpty() ? QString("unknown program") : app).arg(pid);
  }
#else
  Q_UNUSED(portName);
#endif
  return QString();
}

bool
OpenRTXXModemInterface::portInUse() const {
  // The same error code stands for a port in use and for missing access rights.
  if (QSerialPort::PermissionError != error())
    return false;
#ifdef Q_OS_UNIX
  QFileInfo file(portName().startsWith('/') ? portName() : ("/dev/" + portName()));
  return file.isReadable() && file.isWritable();
#else
  return true;
#endif
}

bool
OpenRTXXModemInterface::openPort(const QString &portName, const ErrorStack &err, int busyTimeout) {
  if (! inBackground) {
    backgroundWaiting++;
    if (backgroundLock.tryLock(BACKGROUND_TIMEOUT))
      backgroundLock.unlock();
    backgroundWaiting--;
  }
  logDebug() << "Open serial port " << portName << ".";
  QSerialPortInfo info(portName);
  if (info.isNull())
    setPortName(portName);
  else
    setPort(info);

  // Another program may use the port for a moment, e.g. a second qRTX that asks the radio who it
  // is. That is over soon. Polls do not wait, they come again anyway.
  if (inBackground)
    busyTimeout = 0;
  QElapsedTimer timer; timer.start();
  bool opened = open(QIODevice::ReadWrite);
  while ((! opened) && portInUse() && (timer.elapsed() < busyTimeout)) {
    QThread::msleep(100);
    opened = open(QIODevice::ReadWrite);
  }

  if (! opened) {
    const bool inUse = portInUse();
    errMsg(err) << "Cannot open serial port " << portName << ": " << errorString() << ".";
    if (inUse) {
      QString user = portUser(this->portName());
      errMsg(err) << "Another program is using the radio"
                  << (user.isEmpty() ? QString() : QString(" (%1)").arg(user))
                  << ". Close it, e.g. a second qRTX window, and try again.";
      return false;
    }
#ifdef Q_OS_LINUX
    if (QSerialPort::PermissionError == error())
      errMsg(err) << "No access to the radio: install the udev rules with the menu Radio > Set Up "
                     "USB Access, then unplug the radio and plug it in again.";
    else if (QSerialPort::DeviceNotFoundError != error())
      errMsg(err) << "If the port is busy, ModemManager may be probing it. The udev rules of "
                     "qRTX (menu Radio > Set Up USB Access) keep it away.";
#endif
    return false;
  }

  setBaudRate(QSerialPort::Baud115200);
  setDataBits(QSerialPort::Data8);
  setParity(QSerialPort::NoParity);
  setStopBits(QSerialPort::OneStop);
  setFlowControl(QSerialPort::NoFlowControl);
  // Linux raises DTR and RTS when a port is opened, Windows does not. Raise them everywhere, so
  // the radio sees the same port state on every system.
  setDataTerminalReady(true);
  setRequestToSend(true);
  clear();
  if (! _counted) {
    _counted = true;
    openConnections++;
  }
  return true;
}


uint16_t
OpenRTXXModemInterface::crc16(const char *data, qint64 len) {
  uint16_t crc = 0;
  for (qint64 i=0; i<len; i++) {
    crc ^= uint16_t(uint8_t(data[i])) << 8;
    for (int b=0; b<8; b++)
      crc = (crc & 0x8000) ? ((crc << 1) ^ 0x1021) : (crc << 1);
  }
  return crc;
}


bool
OpenRTXXModemInterface::readExact(char *data, qint64 len, int timeout, const ErrorStack &err) {
  qint64 received = 0;
  while (received < len) {
    if ((0 == bytesAvailable()) && (! waitForReadyRead(timeout))) {
      errMsg(err) << "Timeout: received " << received << " of " << len << " bytes from the radio.";
      return false;
    }
    qint64 ret = read(data+received, len-received);
    if (0 > ret) {
      errMsg(err) << "Cannot read from serial port: " << errorString() << ".";
      return false;
    }
    received += ret;
  }
  return true;
}

int
OpenRTXXModemInterface::readByte(int timeout) {
  char c;
  if ((0 == bytesAvailable()) && (! waitForReadyRead(timeout)))
    return -1;
  if (1 != read(&c, 1))
    return -1;
  return uint8_t(c);
}

bool
OpenRTXXModemInterface::writeAll(const QByteArray &data, const ErrorStack &err) {
  if (data.size() != write(data)) {
    errMsg(err) << "Cannot write to serial port: " << errorString() << ".";
    return false;
  }
  while (bytesToWrite() > 0) {
    if (! waitForBytesWritten(PACKET_TIMEOUT)) {
      errMsg(err) << "Cannot write to serial port: Timeout.";
      return false;
    }
  }
  return true;
}

bool
OpenRTXXModemInterface::readLine(QByteArray &line, int timeout) {
  line.clear();
  QElapsedTimer timer; timer.start();
  while (timer.elapsed() < timeout) {
    int c = readByte(qMax(1, int(timeout - timer.elapsed())));
    if (0 > c)
      return false;
    if ('\n' == c)
      return true;
    if (('\r' != c) && (line.size() < MaxLineLength))
      line.append(char(c));
  }
  return false;
}

QString
OpenRTXXModemInterface::identify(int timeout) {
  clear();
  if (! writeAll("ORTX?\r\n", ErrorStack()))
    return QString();
  QByteArray line;
  QElapsedTimer timer; timer.start();
  while (timer.elapsed() < timeout) {
    if (! readLine(line, timeout - timer.elapsed()))
      break;
    if (line.startsWith("OpenRTX ")) {
      logDebug() << "Radio on " << portName() << " identified as '" << QString::fromLatin1(line) << "'.";
      rememberProbe(portName(), true);
      return QString::fromLatin1(line);
    }
    logDebug() << "Ignored reply on " << portName() << ": '" << QString::fromLatin1(line) << "'.";
  }
  logWarn() << "No identification from the radio on " << portName() << " within " << timeout
            << " ms (" << bytesAvailable() << " bytes pending, port error: " << errorString() << ").";
  rememberProbe(portName(), false);
  return QString();
}

bool
OpenRTXXModemInterface::readSettings(QMap<QString, QString> &settings, const ErrorStack &err) {
  settings.clear();
  if (! verifyRadio(err))
    return false;
  if (readKeyValues("ORTX-GET", settings, err))
    return true;
  errMsg(err) << "The radio did not send its settings (firmware without the SET command?).";
  return false;
}

bool
OpenRTXXModemInterface::readDefaults(QMap<QString, QString> &defaults, const ErrorStack &err) {
  defaults.clear();
  if (! verifyRadio(err))
    return false;
  if (! hasCapability("DEF"))
    return true;
  if (readKeyValues("ORTX-DEFAULTS", defaults, err))
    return true;
  defaults.clear();
  errMsg(err) << "The radio did not send the defaults of its settings.";
  return false;
}

bool
OpenRTXXModemInterface::readDescriptions(QMap<QString, QString> &descriptions, const ErrorStack &err) {
  descriptions.clear();
  if (! verifyRadio(err))
    return false;
  if (! hasCapability("TABLE"))
    return true;
  if (readKeyValues("ORTX-SETTINGS", descriptions, err))
    return true;
  descriptions.clear();
  errMsg(err) << "The radio did not send the list of its settings.";
  return false;
}

bool
OpenRTXXModemInterface::readKeyValues(const QByteArray &command, QMap<QString, QString> &values,
                                      const ErrorStack &err) {
  clear();
  if (! writeAll(command + "\r\n", err))
    return false;
  QByteArray line;
  QElapsedTimer timer; timer.start();
  while (timer.elapsed() < 2000) {
    if (! readLine(line, 2000 - timer.elapsed()))
      break;
    if ("END" == line)
      return true;
    int eq = line.indexOf('=');
    if (eq > 0)
      values.insert(QString::fromLatin1(line.left(eq)), QString::fromLatin1(line.mid(eq+1)));
  }
  return false;
}

bool
OpenRTXXModemInterface::writeSetting(const QString &key, const QString &value,
                                     const ErrorStack &err) {
  if (! verifyRadio(err))
    return false;
  clear();
  // DTMF digits and the callsign in lower case, the radio turns them back: a 'C' would start a
  // transfer in the backup menu of the radio.
  const bool lower = key.startsWith("dtmf") || ("callsign" == key);
  const QString text = lower ? value.toLower() : value;
  QByteArray cmd = "ORTX-SET " + key.toLatin1() + "=" + text.toLatin1() + "\r\n";
  if (! writeAll(cmd, err))
    return false;
  QByteArray line;
  QElapsedTimer timer; timer.start();
  while (timer.elapsed() < 1000) {
    if (! readLine(line, 1000 - timer.elapsed()))
      break;
    if ("OK" == line)
      return true;
    if (line.startsWith("ERR")) {
      errMsg(err) << "The radio refused " << key << "=" << value << " (" << QString::fromLatin1(line)
                  << ").";
      return false;
    }
  }
  errMsg(err) << "No answer from the radio to setting " << key << ".";
  return false;
}

int
OpenRTXXModemInterface::requestTransfer(const QByteArray &command, const ErrorStack &err) {
  clear();
  if (! writeAll(command + "\r\n", err))
    return -1;
  QByteArray line;
  QElapsedTimer timer; timer.start();
  while (timer.elapsed() < 1000) {
    if (! readLine(line, 1000 - timer.elapsed()))
      break;
    if (line.startsWith("OK "))
      return 1;
    if (line.startsWith("BUSY")) {
      errMsg(err) << "The radio refused to start the transfer, it is busy (transmitting?).";
      return -1;
    }
  }
  return 0;
}

void
OpenRTXXModemInterface::drain(int timeout) {
  while (waitForReadyRead(timeout))
    readAll();
  readAll();
}

void
OpenRTXXModemInterface::setReadCancelled(const std::function<bool()> &cancelled) {
  _readCancelled = cancelled;
}

bool
OpenRTXXModemInterface::abortReceive(const ErrorStack &err) {
  if ((! _readCancelled) || (! _readCancelled()))
    return false;
  // Same end as a partial read: the radio stops sending and restarts.
  writeAll(QByteArray(2, char(CAN)), err);
  drain(500);
  logInfo() << "Reading from the radio cancelled by the user.";
  errMsg(err) << "Cancelled.";
  return true;
}


bool
OpenRTXXModemInterface::receive(QByteArray &image, qint64 size, bool exact,
                                const Progress &progress, int startTimeout,
                                const ErrorStack &err)
{
  // Request the transfer (CRC mode) every second until the radio starts sending.
  QElapsedTimer timer; timer.start();
  int header = -1;
  while ((SOH != header) && (STX != header)) {
    if (timer.elapsed() > startTimeout) {
      errMsg(err) << "The radio did not start sending. Start 'Menu > Backup & Restore > Backup' "
                     "on the radio and press PTT.";
      return false;
    }
    if (abortReceive(err))
      return false;
    if (! writeAll(QByteArray(1, char(CRC)), err))
      return false;
    QElapsedTimer wait; wait.start();
    while ((wait.elapsed() < 1000) && (SOH != header) && (STX != header))
      header = readByte(1000 - wait.elapsed());
  }

  uint8_t expected = 1;
  QByteArray block(BLOCK_SIZE, 0);
  while (true) {
    if (EOT == header) {
      writeAll(QByteArray(1, char(ACK)), err);
      break;
    } else if (CAN == header) {
      errMsg(err) << "The radio cancelled the transfer.";
      return false;
    } else if ((SOH != header) && (STX != header)) {
      // Not a packet start: skip
      header = readByte(PACKET_TIMEOUT);
      if (0 > header) {
        errMsg(err) << "Timeout while waiting for the next block from the radio.";
        return false;
      }
      continue;
    }

    qint64 blockSize = (STX == header) ? 1024 : 128;
    char seq[2], crc[2];
    if (! readExact(seq, 2, PACKET_TIMEOUT, err))
      return false;
    if (! readExact(block.data(), blockSize, PACKET_TIMEOUT, err))
      return false;
    if (! readExact(crc, 2, PACKET_TIMEOUT, err))
      return false;
    if (abortReceive(err))
      return false;

    uint16_t crcValue = (uint16_t(uint8_t(crc[0])) << 8) | uint8_t(crc[1]);
    bool valid = (uint8_t(seq[0]) == uint8_t(~uint8_t(seq[1])))
        && (crcValue == crc16(block.constData(), blockSize));

    if (valid && (uint8_t(seq[0]) == expected)) {
      image.append(block.constData(), blockSize);
      expected++;
      if (progress)
        progress(int(qMin(image.size(), size)*100/size));
      if (image.size() >= size) {
        // Got everything needed: cancel the rest of the transfer.
        writeAll(QByteArray(2, char(CAN)), err);
        drain(500);
        break;
      }
      if (! writeAll(QByteArray(1, char(ACK)), err))
        return false;
    } else if (valid && (uint8_t(seq[0]) == uint8_t(expected-1))) {
      // Repeated block, our ACK got lost
      if (! writeAll(QByteArray(1, char(ACK)), err))
        return false;
    } else {
      if (! writeAll(QByteArray(1, char(NAK)), err))
        return false;
    }

    header = readByte(PACKET_TIMEOUT);
    if (0 > header) {
      errMsg(err) << "Timeout while waiting for the next block from the radio.";
      return false;
    }
  }

  if (exact && (image.size() < size)) {
    errMsg(err) << "The radio sent only " << image.size() << " of " << size << " bytes.";
    return false;
  }
  if (image.size() > size)
    image.truncate(size);
  return true;
}


bool
OpenRTXXModemInterface::readFlash(QByteArray &image, qint64 size, const Progress &progress,
                                  int startTimeout, const ErrorStack &err, QByteArray *secRegs)
{
  image.clear();
  if (secRegs)
    secRegs->clear();
  if (! verifyRadio(err))
    return false;
  clear();

  // Firmware listing "FULL" sends the security registers in front of the flash.
  bool full = secRegs && hasCapability("FULL");
  qint64 imageSize = size;
  if (full)
    size += SecRegBlockSize;
  image.reserve(size);

  int started = requestTransfer(full ? "ORTX-READ-FULL" : "ORTX-READ", err);
  if (0 > started)
    return false;
  if (0 == started)
    logInfo() << "Waiting for the radio: start 'Menu > Backup & Restore > Backup' and press PTT.";
  else
    logInfo() << "Radio started the flash backup.";

  if (! receive(image, size, true, progress, startTimeout, err))
    return false;
  image.truncate(size);
  if (full) {
    secRegs->append(image.constData(), SecRegSize);
    image.remove(0, SecRegBlockSize);
    logInfo() << "Read calibration and hardware info registers (" << SecRegSize << " bytes).";
  }
  Q_ASSERT(image.size() == imageSize); Q_UNUSED(imageSize)
  return true;
}


bool
OpenRTXXModemInterface::readRange(QByteArray &data, uint32_t address, uint32_t len,
                                  const Progress &progress, const ErrorStack &err)
{
  data.clear();
  if (! verifyRadio(err))
    return false;
  if (! hasCapability("RANGE")) {
    errMsg(err) << "The firmware on the radio cannot read a part of its flash (no 'RANGE' "
                   "capability). Update the firmware.";
    return false;
  }
  const uint32_t flashSize = 0x1000000; // 16 MB external flash
  if ((0 == len) || (address >= flashSize) || (len > (flashSize - address))) {
    errMsg(err) << "Invalid flash range 0x" << QString::number(address, 16) << ", "
                << len << " bytes.";
    return false;
  }
  clear();

  // Decimal arguments: the commands contain no 'C' (XMODEM CRC request).
  QByteArray cmd = QString("ORTX-READ-RANGE %1 %2").arg(address).arg(len).toLatin1();
  if (1 != requestTransfer(cmd, err)) {
    errMsg(err) << "The radio did not start reading the flash at 0x"
                << QString::number(address, 16) << ".";
    return false;
  }
  if (! receive(data, len, true, progress, 10000, err))
    return false;
  data.truncate(len);
  return true;
}


bool
OpenRTXXModemInterface::readFirmware(QByteArray &image, uint32_t &address, QString &ident,
                                     const Progress &progress, const ErrorStack &err)
{
  image.clear();
  ident.clear();
  if (! verifyRadio(err))
    return false;
  clear();

  if (! hasCapability("FW")) {
    errMsg(err) << "The firmware on the radio cannot send its own image (no 'FW' capability). "
                   "Update to a firmware with ORTX-READ-FW first.";
    return false;
  }

  if (1 != requestTransfer("ORTX-READ-FW", err)) {
    errMsg(err) << "The radio did not start the firmware backup.";
    return false;
  }
  logInfo() << "Radio started the firmware backup.";

  QByteArray data;
  if (! receive(data, FirmwareHeaderSize + FirmwareMaxSize, false, progress, 10000, err))
    return false;

  if ((data.size() < FirmwareHeaderSize) || (! data.startsWith("ORTXFW01"))) {
    errMsg(err) << "The radio sent no valid firmware backup header.";
    return false;
  }
  const uchar *hdr = reinterpret_cast<const uchar *>(data.constData());
  address = qFromLittleEndian<quint32>(hdr + 8);
  quint32 length = qFromLittleEndian<quint32>(hdr + 12);
  ident = QString::fromLatin1(data.constData() + 16, qstrnlen(data.constData() + 16, FirmwareHeaderSize - 16));
  if ((0 == length) || (length > FirmwareMaxSize) || (data.size() < (FirmwareHeaderSize + length))) {
    errMsg(err) << "The firmware backup is incomplete: got " << (data.size() - FirmwareHeaderSize)
                << " of " << length << " bytes.";
    return false;
  }

  image = data.mid(FirmwareHeaderSize, length);
  logInfo() << "Read " << image.size() << " bytes of MCU flash from 0x"
            << QString::number(address, 16) << " (" << ident << ").";
  return true;
}


bool
OpenRTXXModemInterface::writeFlash(const QList<Segment> &segments, const Progress &progress,
                                   int startTimeout, const ErrorStack &err)
{
  if (segments.isEmpty() || (segments.size() > MAX_SEGMENTS)) {
    errMsg(err) << "Cannot write " << segments.size() << " flash segments (1-" << MAX_SEGMENTS
                << " supported).";
    return false;
  }
  for (const Segment &seg: segments) {
    if (! isWritableArea(seg.first, seg.second.size())) {
      errMsg(err) << "Refusing to write " << seg.second.size() << " bytes at 0x"
                  << QString::number(seg.first, 16) << ": outside the codeplug areas.";
      return false;
    }
  }
  if (! verifyRadio(err))
    return false;

  // Assemble header block and payload
  QByteArray header(BLOCK_SIZE, 0);
  memcpy(header.data(), "ORTXSEG1", 8);
  qToLittleEndian<uint32_t>(segments.size(), header.data()+8);
  QByteArray payload;
  for (int i=0; i<segments.size(); i++) {
    const Segment &seg = segments.at(i);
    if ((0 != (seg.first % SECTOR_SIZE)) || (0 != (seg.second.size() % SECTOR_SIZE))) {
      errMsg(err) << "Flash segment at " << Qt::hex << seg.first << "h of size "
                  << seg.second.size() << "h is not aligned to 4kB sectors.";
      return false;
    }
    qToLittleEndian<uint32_t>(seg.first, header.data()+12+8*i);
    qToLittleEndian<uint32_t>(seg.second.size(), header.data()+16+8*i);
    payload.append(seg.second);
  }
  QByteArray stream = header + payload;
  qint64 numBlocks = stream.size()/BLOCK_SIZE;

  int started = requestTransfer("ORTX-WRITE", err);
  if (0 > started)
    return false;
  if (0 == started)
    logInfo() << "Waiting for the radio: start 'Menu > Backup & Restore > Restore' and press PTT.";
  else
    logInfo() << "Radio started the flash restore.";

  // Wait for the radio to request the transfer
  QElapsedTimer timer; timer.start();
  int c = -1;
  while (CRC != c) {
    if (timer.elapsed() > startTimeout) {
      errMsg(err) << "The radio did not request the data. Start 'Menu > Backup & Restore > "
                     "Restore' on the radio and press PTT.";
      return false;
    }
    c = readByte(1000);
  }

  for (qint64 b=0; b<numBlocks; b++) {
    uint8_t seq = uint8_t(b+1);
    QByteArray packet;
    packet.append(char(STX));
    packet.append(char(seq));
    packet.append(char(~seq));
    packet.append(stream.mid(b*BLOCK_SIZE, BLOCK_SIZE));
    uint16_t crc = crc16(stream.constData()+b*BLOCK_SIZE, BLOCK_SIZE);
    packet.append(char(crc >> 8));
    packet.append(char(crc & 0xff));

    bool acked = false;
    for (int retry=0; (retry<MAX_RETRIES) && (! acked); retry++) {
      if (! writeAll(packet, err))
        return false;
      // Wait for the reply, ignore repeated transfer requests
      int reply = -1;
      do {
        reply = readByte(WRITE_TIMEOUT);
      } while (CRC == reply);
      if (ACK == reply) {
        acked = true;
      } else if (CAN == reply) {
        errMsg(err) << "The radio cancelled the transfer.";
        return false;
      } else if (0 > reply) {
        errMsg(err) << "Timeout while waiting for the radio to confirm block " << b << ".";
        return false;
      }
    }
    if (! acked) {
      errMsg(err) << "The radio rejected block " << b << " " << MAX_RETRIES << " times.";
      return false;
    }
    if (progress)
      progress(int((b+1)*100/numBlocks));
  }

  // End of transmission
  for (int retry=0; retry<MAX_RETRIES; retry++) {
    if (! writeAll(QByteArray(1, char(EOT)), err))
      return false;
    if (ACK == readByte(PACKET_TIMEOUT))
      return true;
  }

  errMsg(err) << "The radio did not confirm the end of the transfer.";
  return false;
}
