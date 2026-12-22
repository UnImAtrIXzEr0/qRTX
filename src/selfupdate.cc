#include "selfupdate.hh"
#include "shortcuts.hh"
#include "settings.hh"
#include "logger.hh"
#include "build_info.h"
#include "firmwaredownload.hh"

#include "confirmdialog.hh"
#include <QApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProcess>
#include <QProgressDialog>
#include <QPushButton>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>

#include <cstdio>

/** Settings key: the build time of a copy the user did not want to install ("Not Now"). */
static const char *SkippedKey = "install/skippedTime";
#if defined(Q_OS_WIN)
/** Suffix of files replaced on Windows while in use, deleted at the next start. */
static const char *OldSuffix = ".qrtx-old";
static const char *ReleaseAsset = "qRTX-windows-x64.zip";
#else
static const char *ReleaseAsset = "qRTX-x86_64.AppImage";
#endif

static QString
tr(const char *text) {
  return QCoreApplication::translate("SelfUpdate", text);
}

static QString
buildText(const QString &build, qint64 time) {
  if (build.isEmpty() && (0 == time))
    return tr("unknown version");
  QString date = time ? QLocale().toString(QDateTime::fromSecsSinceEpoch(time).toLocalTime(),
                                           QLocale::ShortFormat)
                      : QString();
  if (build.isEmpty())
    return date;
  if (date.isEmpty())
    return build;
  return QString("%1, %2").arg(build, date);
}

QString
SelfUpdate::repository() {
  return FirmwareDownloadDialog::DefaultRepository;
}


/* ********************************************************************************************* *
 * Replacing the program
 * ********************************************************************************************* */
#if defined(Q_OS_WIN)
/** Copies one file over another that may be in use: a file in use cannot be deleted or
 * overwritten on Windows, but it can be renamed. */
static bool
replaceFile(const QString &source, const QString &target, QString &error) {
  QDir().mkpath(QFileInfo(target).absolutePath());
  if (QFileInfo::exists(target) && (! QFile::remove(target))) {
    QString old = target + OldSuffix;
    QFile::remove(old);
    if (! QFile::rename(target, old)) {
      error = tr("Cannot replace '%1'. Is another qRTX still running?")
          .arg(QDir::toNativeSeparators(target));
      return false;
    }
  }
  if (! QFile::copy(source, target)) {
    error = tr("Cannot write '%1'.").arg(QDir::toNativeSeparators(target));
    return false;
  }
  return true;
}
#endif

bool
SelfUpdate::replaceProgram(const QString &source, const QString &target, QString &error) {
  if (Shortcuts::samePath(source, target)) {
    error = tr("Source and target are the same file.");
    return false;
  }
#if defined(Q_OS_WIN)
  // The program is a folder (qrtx.exe, Qt DLLs, plugins): copy all of it over the installed one.
  QDir srcDir = QFileInfo(source).absoluteDir(), dstDir = QFileInfo(target).absoluteDir();
  if (! QFileInfo::exists(srcDir.filePath("qrtx.exe"))) {
    error = tr("'%1' is not a qRTX folder.").arg(QDir::toNativeSeparators(srcDir.path()));
    return false;
  }
  QDirIterator it(srcDir.path(), QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
  int count = 0;
  while (it.hasNext()) {
    QString file = it.next();
    if (file.endsWith(OldSuffix))
      continue;
    QString rel = srcDir.relativeFilePath(file);
    if (! replaceFile(file, dstDir.filePath(rel), error))
      return false;
    count++;
  }
  // The installed exe keeps its name (the shortcuts point to it).
  if (QFileInfo(target).fileName().compare("qrtx.exe", Qt::CaseInsensitive))
    replaceFile(srcDir.filePath("qrtx.exe"), target, error);
  logInfo() << "Copied " << count << " files of qRTX to '" << dstDir.path() << "'.";
  return true;
#else
  // Linux: one file (AppImage). Written next to the target, then renamed over it: a running
  // AppImage keeps working, the next start uses the new file.
  QString tmp = target + ".qrtx-new";
  QFile::remove(tmp);
  if (! QFile::copy(source, tmp)) {
    error = tr("Cannot write '%1'.").arg(tmp);
    return false;
  }
  QFile::setPermissions(tmp, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner
                        | QFile::ReadGroup | QFile::ExeGroup | QFile::ReadOther | QFile::ExeOther);
  if (0 != std::rename(QFile::encodeName(tmp).constData(), QFile::encodeName(target).constData())) {
    QFile::remove(tmp);
    error = tr("Cannot replace '%1'.").arg(target);
    return false;
  }
  logInfo() << "Replaced '" << target << "' with '" << source << "'.";
  return true;
#endif
}

void
SelfUpdate::cleanUp() {
#if defined(Q_OS_WIN)
  QDir dir = QFileInfo(Shortcuts::runningProgram()).absoluteDir();
  QDirIterator it(dir.path(), {QString("*") + OldSuffix}, QDir::Files | QDir::Hidden,
                  QDirIterator::Subdirectories);
  while (it.hasNext())
    QFile::remove(it.next());
#endif
}

void
SelfUpdate::offerRestart(QWidget *parent, const QString &program) {
  QMessageBox box(QMessageBox::Question, tr("qRTX Updated"),
                  tr("The new version is installed. Restart qRTX now?"),
                  QMessageBox::NoButton, parent);
  QPushButton *restart = box.addButton(tr("Restart"), QMessageBox::AcceptRole);
  box.addButton(tr("Later"), QMessageBox::RejectRole);
  box.setDefaultButton(restart);
  box.exec();
  if (box.clickedButton() != restart)
    return;
  if (QProcess::startDetached(program, {}, QFileInfo(program).absolutePath()))
    QApplication::quit();
  else
    QMessageBox::warning(parent, tr("qRTX Updated"),
                         tr("Cannot start '%1'. Please start qRTX again yourself.")
                         .arg(QDir::toNativeSeparators(program)));
}


/* ********************************************************************************************* *
 * A newer copy was started
 * ********************************************************************************************* */
void
SelfUpdate::offerReplaceInstalled(QWidget *parent) {
  if (! Shortcuts::supported())
    return;
  QString running = Shortcuts::runningProgram(), installed = Shortcuts::installedProgram();
  if (Shortcuts::samePath(running, installed) || (! QFileInfo(installed).isFile()))
    return;
#if defined(Q_OS_LINUX)
  // Only an AppImage is a single file that can replace another one.
  if (qgetenv("APPIMAGE").isEmpty())
    return;
#endif
  qint64 installedTime = Shortcuts::installedBuildTime();
  if (installedTime >= QRTX_BUILD_TIME) {
    logInfo() << "The installed qRTX '" << installed << "' is not older than this copy.";
    return;
  }
  Settings settings;
  if (settings.value(SkippedKey, 0).toLongLong() == qint64(QRTX_BUILD_TIME))
    return;

  QMessageBox box(QMessageBox::Question, tr("Update the Installed qRTX?"),
                  tr("qRTX is installed in %1 (%2). This copy is newer (%3).\n\n"
                     "Replace the installed qRTX with this version? The shortcuts then start the "
                     "new version, and you can delete this copy.")
                  .arg(QDir::toNativeSeparators(QFileInfo(installed).absolutePath()),
                       buildText(Shortcuts::installedBuild(), installedTime),
                       buildText(QRTX_BUILD_STRING, QRTX_BUILD_TIME)),
                  QMessageBox::NoButton, parent);
  QPushButton *replace = box.addButton(tr("Replace"), QMessageBox::AcceptRole);
  QPushButton *useThis = box.addButton(tr("Use This Copy Instead"), QMessageBox::ActionRole);
  box.addButton(tr("Not Now"), QMessageBox::RejectRole);
  box.setDefaultButton(replace);
  box.setInformativeText(tr("\"Use This Copy Instead\" leaves the old one where it is and points "
                            "the shortcuts to this copy."));
  box.exec();

  if (box.clickedButton() == useThis) {
    Shortcuts::setInstalledProgram(running);
    Shortcuts::refresh();
    return;
  }
  if (box.clickedButton() != replace) {
    settings.setValue(SkippedKey, qint64(QRTX_BUILD_TIME));
    return;
  }
  QString error;
  if (! replaceProgram(running, installed, error)) {
    QMessageBox::critical(parent, tr("Update Failed"),
                          tr("The installed qRTX was not replaced.\n\n%1").arg(error));
    return;
  }
  Shortcuts::setInstalledBuildToRunning();
  Shortcuts::refresh();
  offerRestart(parent, installed);
}


/* ********************************************************************************************* *
 * Help > Check for Updates
 * ********************************************************************************************* */
static bool
fetch(QNetworkAccessManager &network, const QUrl &url, QByteArray &data, QString &error,
      bool api, QWidget *progressParent=nullptr) {
  QNetworkRequest request(url);
  request.setHeader(QNetworkRequest::UserAgentHeader,
                    QString("qRTX/%1").arg(QApplication::applicationVersion()));
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);
  if (api)
    request.setRawHeader("Accept", "application/vnd.github+json");
  request.setTransferTimeout(60000);

  QNetworkReply *reply = network.get(request);
  QEventLoop loop;
  QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
  QProgressDialog *progress = nullptr;
  if (progressParent) {
    progress = new QProgressDialog(tr("Downloading %1...").arg(url.fileName()), tr("Cancel"),
                                   0, 100, progressParent);
    progress->setWindowModality(Qt::WindowModal);
    progress->setMinimumDuration(0);
    QObject::connect(reply, &QNetworkReply::downloadProgress, progress,
                     [progress](qint64 done, qint64 total) {
      if (total > 0)
        progress->setValue(int(100*done/total));
    });
    QObject::connect(progress, &QProgressDialog::canceled, reply, &QNetworkReply::abort);
  } else {
    QApplication::setOverrideCursor(Qt::WaitCursor);
  }
  loop.exec();
  const bool cancelled = progress && progress->wasCanceled();
  if (progress)
    progress->deleteLater();
  else
    QApplication::restoreOverrideCursor();

  int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  data = reply->readAll();
  bool ok = (QNetworkReply::NoError == reply->error());
  if (! ok) {
    if (403 == status && api)
      error = tr("GitHub refused the request (rate limit?). Please try again later.");
    else
      error = reply->errorString();
    // Cancelled by the user: no error to report.
    if (cancelled)
      error.clear();
  }
  reply->deleteLater();
  return ok;
}

static QUrl
assetUrl(const QJsonObject &release, const QString &name) {
  foreach (const QJsonValue &v, release.value("assets").toArray()) {
    QJsonObject asset = v.toObject();
    if (name == asset.value("name").toString())
      return QUrl(asset.value("browser_download_url").toString());
  }
  return QUrl();
}

void
SelfUpdate::checkForUpdates(QWidget *parent) {
  QNetworkAccessManager network;
  QByteArray data; QString error;
  QString api = qEnvironmentVariable("QRTX_RELEASES_API", "https://api.github.com");
  if (! fetch(network, QUrl(QString("%1/repos/%2/releases?per_page=50").arg(api, repository())),
              data, error, true)) {
    QMessageBox::critical(parent, tr("Check for Updates"),
                          tr("Cannot load the releases of %1: %2").arg(repository(), error));
    return;
  }

  // Newest qRTX release with a package for this system. Test builds ("qrtx-test-...") are made
  // automatically; versions ("v1.0.0-beta.1", shared with the firmware) are tested releases that
  // hold the firmware and qRTX. A versioned qRTX (beta or stable) is only offered versions, so
  // beta users never get an untested test build. A test build is offered both; that includes
  // builds after a version tag ("1.0.0-beta.1+3"), which are test builds too.
  const bool versioned = (! QString(QRTX_VERSION).isEmpty()) && (! QString(QRTX_VERSION).contains('+'));
  QJsonObject newest; QDateTime newestDate;
  foreach (const QJsonValue &v, QJsonDocument::fromJson(data).array()) {
    QJsonObject rel = v.toObject();
    QString relTag = rel.value("tag_name").toString();
    bool isVersion = QRegularExpression("^v[1-9][0-9]*\\.").match(relTag).hasMatch();
    if (rel.value("draft").toBool() || ! (isVersion || ((! versioned) && relTag.startsWith("qrtx-"))))
      continue;
    if (assetUrl(rel, ReleaseAsset).isEmpty() || assetUrl(rel, "SHA256SUMS").isEmpty())
      continue;
    QDateTime date = QDateTime::fromString(rel.value("published_at").toString(), Qt::ISODate);
    if (newest.isEmpty() || (date > newestDate)) {
      newest = rel;
      newestDate = date;
    }
  }
  QString current = buildText(QRTX_BUILD_STRING, QRTX_BUILD_TIME);
  if (versioned)
    current = QString("%1 (%2)").arg(QRTX_VERSION, current);
  if (newest.isEmpty()) {
    QMessageBox::information(parent, tr("Check for Updates"),
                             tr("No qRTX release for this system found in %1.").arg(repository()));
    return;
  }
  QString tag = newest.value("tag_name").toString();
  QString commit = QString(QRTX_BUILD_COMMIT);
  QString tagSha = tag.section('-', -1);
  bool same = (! commit.isEmpty()) && (tagSha.size() >= 7) && commit.startsWith(tagSha);
  // A version release holds the files of the tested build, published later than its commit:
  // compare the version, not the date.
  if (tag.startsWith("v") && (! QString(QRTX_VERSION).isEmpty()))
    same = same || (tag.mid(1) == QString(QRTX_VERSION));
  if (same || (newestDate.toSecsSinceEpoch() <= qint64(QRTX_BUILD_TIME))) {
    QMessageBox::information(parent, tr("Check for Updates"),
                             tr("qRTX is up to date (%1).\n\nNewest release: %2").arg(current, tag));
    return;
  }

  QString page = newest.value("html_url").toString();
  QMessageBox box(QMessageBox::Question, tr("Check for Updates"),
                  tr("A newer qRTX is available: %1 (%2).\nThis qRTX: %3.\n\n"
                     "Download and install it? Codeplugs, settings and the firmware library stay.")
                  .arg(tag, QLocale().toString(newestDate.toLocalTime(), QLocale::ShortFormat),
                       current),
                  QMessageBox::NoButton, parent);
  QPushButton *install = box.addButton(tr("Install"), QMessageBox::AcceptRole);
  QPushButton *show = box.addButton(tr("Show on GitHub"), QMessageBox::ActionRole);
  box.addButton(tr("Cancel"), QMessageBox::RejectRole);
  box.setDefaultButton(install);
  if (newest.value("prerelease").toBool())
    box.setInformativeText(tag.startsWith("v") ? tr("This is a beta version.")
                                               : tr("This is a test build, made automatically."));
  box.exec();
  if (box.clickedButton() == show) {
    QDesktopServices::openUrl(QUrl(page));
    return;
  }
  if (box.clickedButton() != install)
    return;

#if defined(Q_OS_LINUX)
  if (qgetenv("APPIMAGE").isEmpty()) {
    if (confirmAction(parent, tr("Check for Updates"),
                      tr("This qRTX is not an AppImage and cannot replace itself. Please "
                         "download the new version from the release page."),
                      tr("Open Release Page"), QMessageBox::Information))
      QDesktopServices::openUrl(QUrl(page));
    return;
  }
#endif

  QByteArray package, sums;
  if (! fetch(network, assetUrl(newest, ReleaseAsset), package, error, false, parent)) {
    // Empty: cancelled by the user.
    if (! error.isEmpty())
      QMessageBox::critical(parent, tr("Download Failed"), error);
    return;
  }
  if (! fetch(network, assetUrl(newest, "SHA256SUMS"), sums, error, false)) {
    QMessageBox::critical(parent, tr("Download Failed"), error);
    return;
  }
  QString expected;
  foreach (const QString &line, QString::fromUtf8(sums).split('\n', Qt::SkipEmptyParts)) {
    QStringList parts = line.simplified().split(' ');
    if ((2 == parts.size()) && (QString(ReleaseAsset) == parts.at(1).mid(parts.at(1).startsWith('*') ? 1 : 0)))
      expected = parts.at(0).toLower();
  }
  QString actual = QCryptographicHash::hash(package, QCryptographicHash::Sha256).toHex();
  if (expected.isEmpty() || (expected != actual)) {
    QMessageBox::critical(parent, tr("Download Failed"),
                          tr("The checksum of %1 does not match SHA256SUMS of release %2. Nothing "
                             "was installed.").arg(ReleaseAsset, tag));
    return;
  }

  QTemporaryDir tmp;
  if (! tmp.isValid()) {
    QMessageBox::critical(parent, tr("Update Failed"), tr("Cannot create a temporary folder."));
    return;
  }
  QFile file(tmp.filePath(ReleaseAsset));
  if ((! file.open(QIODevice::WriteOnly)) || (package.size() != file.write(package))) {
    QMessageBox::critical(parent, tr("Update Failed"), tr("Cannot write the download."));
    return;
  }
  file.close();
  QString source = file.fileName();
#if defined(Q_OS_WIN)
  // Windows 10 and 11 come with tar (bsdtar), which unpacks zip files.
  QString tar = QStandardPaths::findExecutable("tar");
  QProcess unzip;
  if (! tar.isEmpty())
    unzip.start(tar, {"-xf", source, "-C", tmp.path()});
  if (tar.isEmpty() || (! unzip.waitForFinished(120000)) || (0 != unzip.exitCode())) {
    QMessageBox::critical(parent, tr("Update Failed"),
                          tr("Cannot unpack %1 (tar of Windows not found or failed).")
                          .arg(ReleaseAsset));
    return;
  }
  source = tmp.filePath("qRTX/qrtx.exe");
#else
  QFile::setPermissions(source, QFile::permissions(source) | QFile::ExeOwner);
#endif

  QString target = Shortcuts::installedProgram();
  if (! replaceProgram(source, target, error)) {
    QMessageBox::critical(parent, tr("Update Failed"),
                          tr("qRTX was not updated.\n\n%1").arg(error));
    return;
  }
  // The installed build is now the downloaded one: it records itself at its first start.
  Settings settings;
  settings.setValue("install/build", tag);
  settings.setValue("install/time", newestDate.toSecsSinceEpoch());
  offerRestart(parent, target);
}
