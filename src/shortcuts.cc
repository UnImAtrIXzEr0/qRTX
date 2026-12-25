#include "shortcuts.hh"
#include "settings.hh"
#include "logger.hh"
#include "build_info.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QStandardPaths>
#include <QVBoxLayout>

#ifdef Q_OS_WIN
#include <windows.h>
#include <shlobj.h>
#include <objbase.h>
#endif

/** Settings keys. */
static const char *AskedKey     = "shortcuts/asked";
static const char *StartMenuKey = "shortcuts/startMenu";
static const char *DesktopKey   = "shortcuts/desktop";
/** The installed qRTX (what the shortcuts start), its build and commit time. */
static const char *InstallPathKey  = "install/path";
static const char *InstallBuildKey = "install/build";
static const char *InstallTimeKey  = "install/time";

/** Marker in the desktop entries qRTX writes. Older versions wrote X-qRTX-AppImage. */
static const char *Marker    = "X-qRTX-Shortcut=true";
static const char *OldMarker = "X-qRTX-AppImage=true";


/* ********************************************************************************************* *
 * Paths
 * ********************************************************************************************* */
QString
Shortcuts::runningProgram() {
#if defined(Q_OS_LINUX)
  QString appImage = QString::fromLocal8Bit(qgetenv("APPIMAGE"));
  if ((! appImage.isEmpty()) && QFileInfo(appImage).isFile())
    return appImage;
#endif
  return QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
}

bool
Shortcuts::samePath(const QString &a, const QString &b) {
  QFileInfo fa(a), fb(b);
  if (fa.exists() && fb.exists())
    return fa.canonicalFilePath() == fb.canonicalFilePath();
  return QDir::cleanPath(fa.absoluteFilePath()) == QDir::cleanPath(fb.absoluteFilePath());
}

QString
Shortcuts::installedProgram() {
  Settings settings;
  QString path = settings.value(InstallPathKey).toString();
  if ((! path.isEmpty()) && QFileInfo(path).isFile())
    return path;
  // Older qRTX versions did not remember it: the start menu entry they wrote points there.
  path = shortcutTarget(startMenuPath());
  if ((! path.isEmpty()) && QFileInfo(path).isFile())
    return path;
  return runningProgram();
}

void
Shortcuts::setInstalledProgram(const QString &path) {
  Settings settings;
  settings.setValue(InstallPathKey, QDir::toNativeSeparators(path));
  if (samePath(path, runningProgram())) {
    settings.setValue(InstallBuildKey, QString(QRTX_BUILD_STRING));
    settings.setValue(InstallTimeKey, qint64(QRTX_BUILD_TIME));
  }
}

QString
Shortcuts::installedBuild() {
  return Settings().value(InstallBuildKey).toString();
}

qint64
Shortcuts::installedBuildTime() {
  return Settings().value(InstallTimeKey, 0).toLongLong();
}

void
Shortcuts::setInstalledBuildToRunning() {
  Settings settings;
  settings.setValue(InstallBuildKey, QString(QRTX_BUILD_STRING));
  settings.setValue(InstallTimeKey, qint64(QRTX_BUILD_TIME));
}

QString
Shortcuts::desktopDir() {
  // Qt asks the system: XDG user dirs on Linux (e.g. ~/Schreibtisch), the known folder
  // FOLDERID_Desktop on Windows (also when it was moved, e.g. to OneDrive).
  return QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
}

QString
Shortcuts::startMenuPath() {
#if defined(Q_OS_LINUX)
  QString dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
  if (dataHome.isEmpty())
    return QString();
  return dataHome + "/applications/qrtx.desktop";
#elif defined(Q_OS_WIN)
  // Known folder FOLDERID_Programs: ...\AppData\Roaming\Microsoft\Windows\Start Menu\Programs
  QString programs = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
  if (programs.isEmpty())
    return QString();
  return programs + "/qRTX.lnk";
#else
  return QString();
#endif
}

QString
Shortcuts::desktopPath() {
  QString dir = desktopDir();
  if (dir.isEmpty() || (QDir::cleanPath(dir) == QDir::cleanPath(QDir::homePath())))
    return QString(); // no desktop folder, do not litter the home directory
#if defined(Q_OS_LINUX)
  return dir + "/qrtx.desktop";
#elif defined(Q_OS_WIN)
  return dir + "/qRTX.lnk";
#else
  return QString();
#endif
}

bool
Shortcuts::supported() {
#if defined(Q_OS_LINUX)
  // A system-wide installation (distribution package, make install) has its own start menu
  // entry. Only AppImage and unpacked builds need ours.
  if (qgetenv("APPIMAGE").isEmpty()) {
    QString dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    foreach (QString dir, QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation)) {
      if (QDir::cleanPath(dir) == QDir::cleanPath(dataHome))
        continue;
      if (QFileInfo::exists(dir + "/applications/qrtx.desktop"))
        return false;
    }
  }
  return ! startMenuPath().isEmpty();
#elif defined(Q_OS_WIN)
  return ! startMenuPath().isEmpty();
#else
  return false;
#endif
}

bool
Shortcuts::isOurs(const QString &path) {
  if (path.isEmpty() || (! QFileInfo::exists(path)))
    return false;
#if defined(Q_OS_LINUX)
  QFile f(path);
  if (! f.open(QIODevice::ReadOnly))
    return false;
  QByteArray content = f.readAll();
  return content.contains(Marker) || content.contains(OldMarker);
#else
  return true; // qRTX.lnk
#endif
}

bool
Shortcuts::hasStartMenu() {
  return QFileInfo::exists(startMenuPath());
}

bool
Shortcuts::hasDesktop() {
  return QFileInfo::exists(desktopPath());
}


#if defined(Q_OS_WIN)
static QString linkTarget(const QString &linkPath);
#endif

QString
Shortcuts::shortcutTarget(const QString &path) {
  if (! isOurs(path))
    return QString();
#if defined(Q_OS_LINUX)
  QFile f(path);
  if (! f.open(QIODevice::ReadOnly))
    return QString();
  foreach (QByteArray line, f.readAll().split('\n'))
    if (line.startsWith("TryExec="))
      return QString::fromUtf8(line.mid(8)).trimmed();
  return QString();
#elif defined(Q_OS_WIN)
  return linkTarget(path);
#else
  return QString();
#endif
}


/* ********************************************************************************************* *
 * Writing
 * ********************************************************************************************* */
#if defined(Q_OS_LINUX)
static bool
writeIfChanged(const QString &path, const QByteArray &content, QString &error) {
  QFile f(path);
  if (f.open(QIODevice::ReadOnly) && (f.readAll() == content))
    return true;
  f.close();
  QDir().mkpath(QFileInfo(path).absolutePath());
  if (! f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    error = Shortcuts::tr("Cannot write '%1': %2").arg(path, f.errorString());
    return false;
  }
  f.write(content);
  f.close();
  logInfo() << "Wrote shortcut '" << path << "'.";
  return true;
}

/** Quotes the program for the Exec key of a desktop entry. */
static QString
execQuoted(const QString &program) {
  QString p = program;
  p.replace("\\", "\\\\").replace("\"", "\\\"").replace("`", "\\`").replace("$", "\\$");
  // The desktop entry spec unescapes string values once more before the Exec rules apply.
  p.replace("\\", "\\\\");
  p.replace("%", "%%");
  return "\"" + p + "\"";
}
#endif

#if defined(Q_OS_WIN)
/** Program a .lnk starts, empty if it cannot be read. */
static QString
linkTarget(const QString &linkPath) {
  if (! QFileInfo::exists(linkPath))
    return QString();
  HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  QString target;
  IShellLinkW *link = nullptr;
  IPersistFile *file = nullptr;
  std::wstring wLink = QDir::toNativeSeparators(linkPath).toStdWString();
  HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW,
                                reinterpret_cast<void **>(&link));
  if (SUCCEEDED(hr))
    hr = link->QueryInterface(IID_IPersistFile, reinterpret_cast<void **>(&file));
  if (SUCCEEDED(hr) && SUCCEEDED(file->Load(wLink.c_str(), STGM_READ))) {
    wchar_t current[MAX_PATH] = {0};
    if (SUCCEEDED(link->GetPath(current, MAX_PATH, nullptr, 0)))
      target = QString::fromWCharArray(current);
  }
  if (file)
    file->Release();
  if (link)
    link->Release();
  if (SUCCEEDED(init))
    CoUninitialize();
  return target;
}

/** Creates or updates a .lnk with IShellLink. Rewritten only if the target changed. */
static bool
writeLink(const QString &linkPath, const QString &target, QString &error) {
  HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  bool ok = false;
  IShellLinkW *link = nullptr;
  IPersistFile *file = nullptr;
  std::wstring wLink = QDir::toNativeSeparators(linkPath).toStdWString();
  std::wstring wTarget = QDir::toNativeSeparators(target).toStdWString();
  std::wstring wDir = QDir::toNativeSeparators(QFileInfo(target).absolutePath()).toStdWString();
  std::wstring wDesc = QString("Codeplug, firmware and settings for OpenRTX radios").toStdWString();
  HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW,
                                reinterpret_cast<void **>(&link));
  if (SUCCEEDED(hr))
    hr = link->QueryInterface(IID_IPersistFile, reinterpret_cast<void **>(&file));
  if (SUCCEEDED(hr)) {
    // Up to date already?
    if (QFileInfo::exists(linkPath) && SUCCEEDED(file->Load(wLink.c_str(), STGM_READ))) {
      wchar_t current[MAX_PATH] = {0};
      if (SUCCEEDED(link->GetPath(current, MAX_PATH, nullptr, 0))
          && (0 == _wcsicmp(current, wTarget.c_str()))) {
        ok = true;
      }
    }
    if (! ok) {
      link->SetPath(wTarget.c_str());
      link->SetWorkingDirectory(wDir.c_str());
      link->SetDescription(wDesc.c_str());
      link->SetIconLocation(wTarget.c_str(), 0);
      QDir().mkpath(QFileInfo(linkPath).absolutePath());
      hr = file->Save(wLink.c_str(), TRUE);
      ok = SUCCEEDED(hr);
      if (ok)
        logInfo() << "Wrote shortcut '" << linkPath << "'.";
    }
  }
  if (! ok)
    error = Shortcuts::tr("Cannot create the shortcut '%1' (error 0x%2).")
        .arg(QDir::toNativeSeparators(linkPath)).arg(quint32(hr), 8, 16, QChar('0'));
  if (file)
    file->Release();
  if (link)
    link->Release();
  if (SUCCEEDED(init))
    CoUninitialize();
  return ok;
}
#endif

bool
Shortcuts::writeShortcut(const QString &path, bool desktop, QString &error) {
  if (path.isEmpty()) {
    error = desktop ? tr("No desktop folder found.") : tr("No start menu folder found.");
    return false;
  }
  // Never replace a file the user (or a package) put there.
  if (QFileInfo::exists(path) && (! isOurs(path)))
    return true;
#if defined(Q_OS_LINUX)
  QString prog = installedProgram();
  QString icon = "qrtx";
  if (desktop) {
    // Desktop icons do not always follow the icon theme: name the file directly.
    QString dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    QString png = dataHome + "/icons/hicolor/256x256/apps/qrtx.png";
    if (QFileInfo::exists(png))
      icon = png;
  }
  QByteArray entry = QString(
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=qRTX\n"
        "GenericName=Radio Programming Software\n"
        "Comment=Codeplug, firmware and settings for OpenRTX radios\n"
        "Exec=%1 %f\n"
        "TryExec=%2\n"
        "Icon=%3\n"
        "Terminal=false\n"
        "Categories=HamRadio;Utility;\n"
        "Keywords=OpenRTX;M17;codeplug;CPS;firmware;MD-UV380;MD-UV390;RT3S;MD-380;DM-1701;ham radio;\n"
        "StartupWMClass=qrtx\n"
        "%4\n").arg(execQuoted(prog), prog, icon, Marker).toUtf8();
  if (! writeIfChanged(path, entry, error))
    return false;
  if (desktop) {
    // Executable and trusted, otherwise file managers show it as text or ask before starting.
    QFile::setPermissions(path, QFile::permissions(path) | QFile::ExeOwner | QFile::ExeUser
                          | QFile::ExeGroup | QFile::ExeOther);
    QString gio = QStandardPaths::findExecutable("gio");
    if (! gio.isEmpty())
      QProcess::startDetached(gio, {"set", path, "metadata::trusted", "true"});
  }
  return true;
#elif defined(Q_OS_WIN)
  return writeLink(path, installedProgram(), error);
#else
  Q_UNUSED(desktop);
  error = tr("Not supported on this system.");
  return false;
#endif
}

bool
Shortcuts::apply(bool startMenu, bool desktop, QString &error) {
  Settings settings;
  settings.setValue(AskedKey, true);
  settings.setValue(StartMenuKey, startMenu);
  settings.setValue(DesktopKey, desktop);

  QStringList errors;
  QString err;
  if (startMenu) {
    if (! writeShortcut(startMenuPath(), false, err))
      errors.append(err);
  } else if (isOurs(startMenuPath())) {
    QFile::remove(startMenuPath());
  }
  err.clear();
  if (desktop) {
    if (! writeShortcut(desktopPath(), true, err))
      errors.append(err);
  } else if (isOurs(desktopPath())) {
    QFile::remove(desktopPath());
  }
  error = errors.join("\n");
  return errors.isEmpty();
}

void
Shortcuts::refresh() {
  if (! supported())
    return;
  Settings settings;
  // The installed qRTX is the one the shortcuts start. The first copy started becomes it; another
  // copy (e.g. a newer download) does not take the shortcuts over, SelfUpdate offers to copy
  // itself there instead.
  QString installed = installedProgram();
  if (samePath(installed, runningProgram()))
    setInstalledProgram(runningProgram());
  else
    logInfo() << "Running '" << runningProgram() << "', installed qRTX is '" << installed << "'.";
  // Linux AppImage: the start menu entry is also what gives it its task bar icon, so it is
  // kept up to date unless the user said no (as in earlier versions). Windows: only after the user chose it.
#if defined(Q_OS_LINUX)
  bool startMenuDefault = ! qgetenv("APPIMAGE").isEmpty();
#else
  bool startMenuDefault = false;
#endif
  QString err;
  if (settings.value(StartMenuKey, startMenuDefault).toBool()) {
    if (! writeShortcut(startMenuPath(), false, err))
      logWarn() << "Start menu entry: " << err;
  }
  err.clear();
  // Only refresh a desktop icon that is still there: the user may have deleted it.
  if (settings.value(DesktopKey, false).toBool() && hasDesktop()) {
    if (! writeShortcut(desktopPath(), true, err))
      logWarn() << "Desktop icon: " << err;
  }
}


/* ********************************************************************************************* *
 * Dialogs
 * ********************************************************************************************* */
/** Shows the choice. Returns false if cancelled. */
static bool
choose(QWidget *parent, bool firstStart, bool &startMenu, bool &desktop) {
  QDialog dlg(parent);
  dlg.setWindowTitle(Shortcuts::tr("Shortcuts"));
  auto layout = new QVBoxLayout(&dlg);
  auto text = new QLabel(firstStart
                         ? Shortcuts::tr("Create shortcuts to start qRTX?")
                         : Shortcuts::tr("Shortcuts to start qRTX:"));
  text->setWordWrap(true);
  layout->addWidget(text);
#if defined(Q_OS_WIN)
  auto menuBox = new QCheckBox(Shortcuts::tr("Start menu entry"));
#else
  auto menuBox = new QCheckBox(Shortcuts::tr("Application menu entry"));
#endif
  menuBox->setChecked(startMenu);
  QString dir = QDir::toNativeSeparators(Shortcuts::desktopDir());
  auto deskBox = new QCheckBox(Shortcuts::tr("Icon on the desktop (%1)").arg(dir));
  deskBox->setChecked(desktop);
  layout->addWidget(menuBox);
  layout->addWidget(deskBox);
  auto hint = new QLabel(firstStart
                         ? Shortcuts::tr("You can change this later in the menu File > Shortcuts. If you "
                              "move qRTX, the shortcuts follow at the next start.")
                         : Shortcuts::tr("If you move qRTX, the shortcuts follow at the next start."));
  hint->setWordWrap(true);
  hint->setObjectName("cardHint");
  layout->addWidget(hint);
  auto buttons = new QDialogButtonBox();
  QPushButton *ok = buttons->addButton(firstStart ? Shortcuts::tr("Create") : Shortcuts::tr("Apply"),
                                       QDialogButtonBox::AcceptRole);
  buttons->addButton(firstStart ? Shortcuts::tr("Skip") : Shortcuts::tr("Cancel"), QDialogButtonBox::RejectRole);
  ok->setDefault(true);
  QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
  QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
  layout->addWidget(buttons);
  dlg.setMinimumWidth(420);
  if (QDialog::Accepted != dlg.exec())
    return false;
  startMenu = menuBox->isChecked();
  desktop = deskBox->isChecked();
  return true;
}

void
Shortcuts::askAtStart(QWidget *parent) {
  if (! supported())
    return;
  Settings settings;
  if (settings.value(AskedKey, false).toBool())
    return;
  bool startMenu = true, desktop = true;
  QString error;
  if (! choose(parent, true, startMenu, desktop)) {
    // Skip: do not ask again. The Linux start menu entry stays (it was there before).
    settings.setValue(AskedKey, true);
    settings.setValue(DesktopKey, false);
    return;
  }
  // Errors only go to the log: qRTX works without the shortcuts.
  if (! apply(startMenu, desktop, error))
    logWarn() << "Shortcuts: " << error;
}

void
Shortcuts::showDialog(QWidget *parent) {
  if (! supported()) {
    QMessageBox::information(parent, tr("Shortcuts"),
                             tr("qRTX is installed on this system with its own start menu entry."));
    return;
  }
  bool startMenu = hasStartMenu(), desktop = hasDesktop();
  if (! choose(parent, false, startMenu, desktop))
    return;
  QString error;
  if (! apply(startMenu, desktop, error))
    QMessageBox::warning(parent, tr("Shortcuts"), error);
}
