#include "usbaccess.hh"
#include "settings.hh"
#include "logger.hh"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QClipboard>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QTimer>
#include <QWidget>

#ifdef Q_OS_WIN
#include <windows.h>
#include <shellapi.h>
#endif

/** Name of the driver installer shipped next to qrtx.exe (libwdi's wdi-simple). */
static const char *WindowsDriverTool = "qrtx-usb-driver.exe";
/** Settings key: do not ask after the start again. */
static const char *DontAskKey = "usbAccess/dontAskAtStart";

#ifdef Q_OS_WIN
/** Windows keeps every USB device it has seen under Enum\USB\VID_xxxx&PID_xxxx\<instance>,
 * with the driver in the value "Service". Readable without administrator rights. */
static QStringList
windowsServices(const QString &vidPid) {
  QSettings reg("HKEY_LOCAL_MACHINE\\SYSTEM\\CurrentControlSet\\Enum\\USB\\" + vidPid,
                QSettings::NativeFormat);
  QStringList services;
  foreach (QString instance, reg.childGroups()) {
    QString service = reg.value(instance + "/Service").toString();
    services.append(service.isEmpty() ? QString("none") : service);
  }
  return services;
}
#endif


QByteArray
UsbAccess::udevRules() {
  QFile file(":/qrtx/dist/70-qrtx.rules");
  if (! file.open(QIODevice::ReadOnly))
    return QByteArray();
  return file.readAll();
}

QString
UsbAccess::udevRulesPath() {
  return "/etc/udev/rules.d/70-qrtx.rules";
}

UsbAccess::State
UsbAccess::state() {
#if defined(Q_OS_LINUX)
  QFile file(udevRulesPath());
  if (! file.open(QIODevice::ReadOnly)) {
    // Earlier qRTX builds shipped the rules as 99-qrtx.rules, too late for "uaccess".
    if (QFileInfo::exists("/etc/udev/rules.d/99-qrtx.rules"))
      return State::Outdated;
    // Rules installed by a package (e.g. a distribution package of qRTX).
    QFile pkg("/usr/lib/udev/rules.d/70-qrtx.rules");
    if (! pkg.open(QIODevice::ReadOnly))
      return State::Missing;
    return (pkg.readAll().trimmed() == udevRules().trimmed()) ? State::Ready : State::Outdated;
  }
  return (file.readAll().trimmed() == udevRules().trimmed()) ? State::Ready : State::Outdated;
#elif defined(Q_OS_WIN)
  QStringList services = windowsServices("VID_0483&PID_DF11");
  if (services.isEmpty())
    return State::Unknown;
  foreach (QString s, services) {
    if (0 != s.compare("WinUSB", Qt::CaseInsensitive))
      return State::Missing;
  }
  return State::Ready;
#else
  return State::NotNeeded;
#endif
}

QStringList
UsbAccess::details() {
  QStringList lines;
#if defined(Q_OS_LINUX)
  switch (state()) {
  case State::Ready:
    lines << QCoreApplication::translate("UsbAccess", "udev rules installed (%1).").arg(udevRulesPath());
    break;
  case State::Outdated:
    lines << QCoreApplication::translate("UsbAccess", "udev rules installed, but older than the ones "
                                         "of this qRTX version (%1).").arg(udevRulesPath());
    break;
  default:
    lines << QCoreApplication::translate("UsbAccess", "udev rules not installed: reading, writing and "
                                         "firmware updates fail with \"permission denied\".");
  }
  lines << QCoreApplication::translate("UsbAccess", "The rules cover the radio running OpenRTX (serial "
                                       "port, USB 0483:5740, kept away from ModemManager) and the "
                                       "bootloader for firmware updates (USB 0483:df11).");
#elif defined(Q_OS_WIN)
  QStringList dfu = windowsServices("VID_0483&PID_DF11");
  if (dfu.isEmpty())
    lines << QCoreApplication::translate("UsbAccess", "Bootloader (firmware update, USB 0483:df11): "
                                         "not connected to this computer yet. The driver can be "
                                         "installed in advance.");
  else if (State::Ready == state())
    lines << QCoreApplication::translate("UsbAccess", "Bootloader (firmware update, USB 0483:df11): "
                                         "WinUSB driver installed.");
  else
    lines << QCoreApplication::translate("UsbAccess", "Bootloader (firmware update, USB 0483:df11): "
                                         "driver \"%1\" instead of WinUSB, qRTX cannot use it.")
             .arg(dfu.join(", "));
  QStringList ser = windowsServices("VID_0483&PID_5740");
  if (ser.isEmpty())
    lines << QCoreApplication::translate("UsbAccess", "Radio running OpenRTX (serial port, USB "
                                         "0483:5740): not connected yet. It needs no extra driver.");
  else
    lines << QCoreApplication::translate("UsbAccess", "Radio running OpenRTX (serial port, USB "
                                         "0483:5740): driver \"%1\" (usbser comes with Windows).")
             .arg(ser.join(", "));
#else
  lines << QCoreApplication::translate("UsbAccess", "Nothing to set up on this system.");
#endif
  return lines;
}

void
UsbAccess::showDialog(QWidget *parent) {
  State st = state();
  QString text;
#if defined(Q_OS_LINUX)
  text = QCoreApplication::translate("UsbAccess",
           "<p>Linux allows access to the radio only with udev rules. qRTX installs them for you: "
           "the system asks for your password, then the rules are copied to %1 and udev is "
           "reloaded.</p>").arg(udevRulesPath());
#elif defined(Q_OS_WIN)
  text = QCoreApplication::translate("UsbAccess",
           "<p>The radio running OpenRTX uses the serial port driver that comes with Windows. "
           "For firmware updates the bootloader needs the WinUSB driver. qRTX installs it for "
           "you: Windows asks for administrator rights.</p>"
           "<p>The TyT firmware updater uses another driver. After the installation it no longer "
           "finds the radio in bootloader mode (Device Manager &gt; Update driver brings its driver "
           "back).</p>");
#else
  text = QCoreApplication::translate("UsbAccess", "<p>This system needs no set-up.</p>");
#endif
  text += "<ul>";
  foreach (QString line, details())
    text += "<li>" + line.toHtmlEscaped() + "</li>";
  text += "</ul>";

  QMessageBox box(QMessageBox::Information,
                  QCoreApplication::translate("UsbAccess", "USB Access to the Radio"), text,
                  QMessageBox::Close, parent);
  box.setTextFormat(Qt::RichText);
  QPushButton *installButton = nullptr;
  if (State::NotNeeded != st) {
    QString label = (State::Ready == st)
        ? QCoreApplication::translate("UsbAccess", "Install Again")
        : QCoreApplication::translate("UsbAccess", "Install");
    installButton = box.addButton(label, QMessageBox::AcceptRole);
    if (State::Ready != st)
      box.setDefaultButton(installButton);
  }
#ifdef Q_OS_LINUX
  QPushButton *copyButton = box.addButton(
        QCoreApplication::translate("UsbAccess", "Copy Commands"), QMessageBox::ActionRole);
#endif
  box.exec();

#ifdef Q_OS_LINUX
  if (box.clickedButton() == copyButton) {
    // For computers without pkexec or a polkit agent: the rules as a terminal command.
    QString cmd = "sudo tee " + udevRulesPath() + " > /dev/null << 'EOF'\n"
        + QString::fromUtf8(udevRules()).trimmed() + "\nEOF\n"
        "sudo rm -f /etc/udev/rules.d/99-qrtx.rules\n"
        "sudo udevadm control --reload-rules && sudo udevadm trigger\n";
    QGuiApplication::clipboard()->setText(cmd);
    return;
  }
#endif
  if ((nullptr == installButton) || (box.clickedButton() != installButton))
    return;

  QString error;
  if (! install(parent, error)) {
    if (! error.isEmpty())
      QMessageBox::critical(parent, QCoreApplication::translate("UsbAccess", "Set-up Failed"), error);
    return;
  }
  QMessageBox::information(
        parent, QCoreApplication::translate("UsbAccess", "USB Access Set Up"),
        QCoreApplication::translate("UsbAccess", "Done. If the radio is connected, unplug it and plug "
                                    "it in again."));
}

void
UsbAccess::checkAtStart(QWidget *parent) {
#ifdef Q_OS_LINUX
  State st = state();
  if ((State::Missing != st) && (State::Outdated != st))
    return;
  Settings settings;
  if (settings.value(DontAskKey, false).toBool())
    return;
  QMessageBox box(QMessageBox::Question,
                  QCoreApplication::translate("UsbAccess", "USB Access to the Radio"),
                  (State::Missing == st)
                  ? QCoreApplication::translate("UsbAccess",
                      "qRTX needs udev rules to access the radio over USB. Install them now? "
                      "The system asks for your password.")
                  : QCoreApplication::translate("UsbAccess",
                      "The udev rules on this computer are older than the ones of this qRTX "
                      "version. Update them now? The system asks for your password."),
                  QMessageBox::NoButton, parent);
  QPushButton *yes = box.addButton(QCoreApplication::translate("UsbAccess", "Install"),
                                   QMessageBox::AcceptRole);
  box.addButton(QCoreApplication::translate("UsbAccess", "Later"), QMessageBox::RejectRole);
  QPushButton *never = box.addButton(QCoreApplication::translate("UsbAccess", "Don't Ask Again"),
                                     QMessageBox::DestructiveRole);
  box.setInformativeText(QCoreApplication::translate("UsbAccess",
                           "You can do it later in the menu Radio > Set Up USB Access."));
  box.setDefaultButton(yes);
  box.exec();
  if (box.clickedButton() == never) {
    settings.setValue(DontAskKey, true);
    return;
  }
  if (box.clickedButton() != yes)
    return;
  QString error;
  if (! install(parent, error)) {
    if (! error.isEmpty())
      QMessageBox::critical(parent, QCoreApplication::translate("UsbAccess", "Set-up Failed"), error);
    return;
  }
  QMessageBox::information(
        parent, QCoreApplication::translate("UsbAccess", "USB Access Set Up"),
        QCoreApplication::translate("UsbAccess", "Done. If the radio is connected, unplug it and plug "
                                    "it in again."));
#else
  Q_UNUSED(parent);
#endif
}

bool
UsbAccess::offerAfterBootloaderOpenFailure(QWidget *parent) {
  State st = state();
  if ((State::Ready == st) || (State::NotNeeded == st))
    return false;
  if (QMessageBox::Yes != QMessageBox::question(
        parent, QCoreApplication::translate("UsbAccess", "USB Access to the Radio"),
#ifdef Q_OS_WIN
        QCoreApplication::translate("UsbAccess",
          "The radio in bootloader mode needs the WinUSB driver. Install it now? Windows asks for "
          "administrator rights."),
#else
        QCoreApplication::translate("UsbAccess",
          "qRTX needs udev rules to access the radio. Install them now? The system asks for your "
          "password."),
#endif
        QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes))
    return false;
  QString error;
  if (! install(parent, error)) {
    if (! error.isEmpty())
      QMessageBox::critical(parent, QCoreApplication::translate("UsbAccess", "Set-up Failed"), error);
    return false;
  }
  return true;
}

bool
UsbAccess::install(QWidget *parent, QString &error) {
#if defined(Q_OS_LINUX)
  return installLinux(parent, error);
#elif defined(Q_OS_WIN)
  return installWindows(parent, error);
#else
  Q_UNUSED(parent); Q_UNUSED(error);
  return true;
#endif
}


bool
UsbAccess::installLinux(QWidget *parent, QString &error) {
  Q_UNUSED(parent);
  QString pkexec = QStandardPaths::findExecutable("pkexec");
  if (pkexec.isEmpty()) {
    error = QCoreApplication::translate("UsbAccess",
              "pkexec is not available on this computer. Use \"Copy Commands\" in the menu "
              "Radio > Set Up USB Access and paste them into a terminal.");
    return false;
  }

  QByteArray rules = udevRules();
  if (rules.isEmpty()) {
    error = QCoreApplication::translate("UsbAccess", "The udev rules are missing in this qRTX build.");
    return false;
  }
  QTemporaryFile tmp(QDir::temp().filePath("qrtx-udev-XXXXXX.rules"));
  if ((! tmp.open()) || (rules.size() != tmp.write(rules)) || (! tmp.flush())) {
    error = QCoreApplication::translate("UsbAccess", "Cannot write a temporary file: %1")
        .arg(tmp.errorString());
    return false;
  }
  tmp.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);

  // One pkexec call, so the password is asked once. The rules file is passed as argument $1.
  QString script =
      "set -e\n"
      "install -m 0644 \"$1\" " + udevRulesPath() + "\n"
      "rm -f /etc/udev/rules.d/99-qrtx.rules\n"
      "udevadm control --reload-rules\n"
      "udevadm trigger --subsystem-match=usb --subsystem-match=tty\n";
  QProcess proc;
  proc.setProcessChannelMode(QProcess::MergedChannels);
  QEventLoop loop;
  QObject::connect(&proc, &QProcess::finished, &loop, &QEventLoop::quit);
  QObject::connect(&proc, &QProcess::errorOccurred, &loop, &QEventLoop::quit);
  proc.start(pkexec, {"/bin/sh", "-c", script, "qrtx-udev", tmp.fileName()});
  // Keep the GUI responsive while the system asks for the password.
  loop.exec();
  if (QProcess::NotRunning != proc.state())
    proc.waitForFinished(-1);

  QString output = QString::fromLocal8Bit(proc.readAll()).trimmed();
  if ((QProcess::NormalExit != proc.exitStatus()) || (QProcess::FailedToStart == proc.error())) {
    error = QCoreApplication::translate("UsbAccess", "Cannot start pkexec: %1").arg(proc.errorString());
    return false;
  }
  int code = proc.exitCode();
  if (126 == code) {
    // Dialog dismissed or not authorised: no error message, the user decided.
    logInfo() << "udev rules: password dialog cancelled.";
    error.clear();
    return false;
  }
  if (127 == code) {
    error = QCoreApplication::translate("UsbAccess",
              "The system did not ask for a password (no authentication agent running?). Use "
              "\"Copy Commands\" in the menu Radio > Set Up USB Access and paste them into a "
              "terminal.");
    return false;
  }
  if (0 != code) {
    error = QCoreApplication::translate("UsbAccess", "Installing the udev rules failed (exit code %1).\n\n%2")
        .arg(code).arg(output);
    return false;
  }
  logInfo() << "udev rules installed to " << udevRulesPath() << ".";
  Settings().remove(DontAskKey);
  return true;
}


bool
UsbAccess::installWindows(QWidget *parent, QString &error) {
#ifdef Q_OS_WIN
  QString tool = QDir(QCoreApplication::applicationDirPath()).filePath(WindowsDriverTool);
  if (! QFileInfo::exists(tool)) {
    error = QCoreApplication::translate("UsbAccess", "%1 is missing next to qrtx.exe. Unpack the "
                                        "complete qRTX zip file.").arg(WindowsDriverTool);
    return false;
  }
  QString dest = QDir::toNativeSeparators(QDir::temp().filePath("qrtx-usb-driver"));
  QStringList args = {
    "--name", "\"TYT bootloader (STM32 DFU, qRTX)\"", "--manufacturer", "\"qRTX\"",
    "--vid", "0x0483", "--pid", "0xDF11", "--type", "0", "--inf", "qrtx_dfu.inf",
    "--dest", "\"" + dest + "\"", "--timeout", "120000"
  };
  if (parent)
    args << QString("--progressbar=%1").arg(qulonglong(parent->window()->winId()));
  QString params = args.join(" ");
  std::wstring file = QDir::toNativeSeparators(tool).toStdWString();
  std::wstring par = params.toStdWString();

  SHELLEXECUTEINFOW info;
  ZeroMemory(&info, sizeof(info));
  info.cbSize = sizeof(info);
  info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
  info.hwnd = parent ? (HWND)parent->window()->winId() : nullptr;
  info.lpVerb = L"runas";           // UAC prompt
  info.lpFile = file.c_str();
  info.lpParameters = par.c_str();
  info.nShow = SW_HIDE;             // console of the tool hidden, its progress bar is shown
  if (! ShellExecuteExW(&info)) {
    DWORD err = GetLastError();
    if (ERROR_CANCELLED == err) {
      logInfo() << "WinUSB driver: administrator rights declined.";
      error.clear();
      return false;
    }
    error = QCoreApplication::translate("UsbAccess", "Cannot start %1 (Windows error %2).")
        .arg(WindowsDriverTool).arg(err);
    return false;
  }
  if (nullptr == info.hProcess) {
    error = QCoreApplication::translate("UsbAccess", "Cannot follow %1.").arg(WindowsDriverTool);
    return false;
  }

  // Wait without blocking the GUI. A driver installation can take a minute.
  QEventLoop loop;
  QTimer poll;
  QObject::connect(&poll, &QTimer::timeout, &loop, [&]() {
    if (WAIT_OBJECT_0 == WaitForSingleObject(info.hProcess, 0))
      loop.quit();
  });
  poll.start(200);
  loop.exec();
  DWORD code = 1;
  GetExitCodeProcess(info.hProcess, &code);
  CloseHandle(info.hProcess);
  int result = int(code);
  if (-14 == result) {
    // WDI_ERROR_USER_CANCEL
    error.clear();
    return false;
  }
  if (0 != result) {
    // libwdi error codes (enum wdi_error in libwdi.h).
    QString reason;
    switch (result) {
    case -3: case -15: reason = QCoreApplication::translate("UsbAccess", "no administrator rights"); break;
    case -6: case -9: reason = QCoreApplication::translate("UsbAccess", "another driver installation is running, try again in a minute"); break;
    case -7: reason = QCoreApplication::translate("UsbAccess", "timeout"); break;
    case -19: reason = QCoreApplication::translate("UsbAccess", "Windows refused the driver signature"); break;
    default: reason = QCoreApplication::translate("UsbAccess", "libwdi error %1").arg(result);
    }
    error = QCoreApplication::translate("UsbAccess", "Installing the WinUSB driver failed: %1.\n\n"
                                        "Alternative: install WinUSB for \"STM32 BOOTLOADER\" "
                                        "(USB 0483:df11) with Zadig.").arg(reason);
    return false;
  }
  logInfo() << "WinUSB driver installed for USB 0483:df11.";
  return true;
#else
  Q_UNUSED(parent); Q_UNUSED(error);
  return false;
#endif
}
