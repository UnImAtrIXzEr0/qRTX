#include "updatenotice.hh"
#include "build_info.h"
#include "firmwaredownload.hh"
#include "logger.hh"
#include "openrtx_xmodem.hh"
#include "settings.hh"

#include <QApplication>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPushButton>
#include <QRegularExpression>
#include <QVBoxLayout>

static const char *CheckedKey = "updates/checked";
static const char *ReleasesKey = "updates/releases";
static const qint64 CheckIntervalSecs = 24*3600;


/* ********************************************************************************************* *
 * Implementation of UpdateCheck
 * ********************************************************************************************* */
bool
UpdateCheck::Release::isVersion() const {
  static const QRegularExpression version("^v[1-9][0-9]*\\.");
  return version.match(tag).hasMatch();
}

bool
UpdateCheck::Release::isCommit(const QString &commit) const {
  const QString sha = tag.section('-', -1);
  if (isVersion() || (qMin(sha.size(), commit.size()) < 7))
    return false;
  return commit.startsWith(sha) || sha.startsWith(commit);
}

QString
UpdateCheck::qrtxAsset() {
#if defined(Q_OS_WIN)
  return "qRTX-windows-x64.zip";
#else
  return "qRTX-x86_64.AppImage";
#endif
}

QList<UpdateCheck::Release>
UpdateCheck::parse(const QByteArray &json) {
  QList<Release> releases;
  foreach (const QJsonValue &v, QJsonDocument::fromJson(json).array()) {
    QJsonObject obj = v.toObject();
    Release release;
    release.tag = obj.value("tag_name").toString();
    release.date = QDateTime::fromString(obj.value("published_at").toString(), Qt::ISODate);
    foreach (const QJsonValue &a, obj.value("assets").toArray())
      release.assets.append(a.toObject().value("name").toString());
    if (release.isValid() && release.date.isValid() && (! obj.value("draft").toBool()))
      releases.append(release);
  }
  return releases;
}

QByteArray
UpdateCheck::compact(const QByteArray &json) {
  QJsonArray list;
  foreach (const Release &release, parse(json)) {
    QJsonArray assets;
    foreach (const QString &name, release.assets)
      assets.append(QJsonObject{{"name", name}});
    list.append(QJsonObject{{"tag_name", release.tag},
                            {"published_at", release.date.toString(Qt::ISODate)},
                            {"assets", assets}});
  }
  return QJsonDocument(list).toJson(QJsonDocument::Compact);
}

int
UpdateCheck::compareVersions(const QString &a, const QString &b, bool *ok) {
  static const QRegularExpression pattern(
        "^([0-9]+)\\.([0-9]+)\\.([0-9]+)(?:-([0-9A-Za-z.-]+))?(?:\\+.*)?$");
  const QRegularExpressionMatch ma = pattern.match(a), mb = pattern.match(b);
  if (ok)
    *ok = ma.hasMatch() && mb.hasMatch();
  if (! (ma.hasMatch() && mb.hasMatch()))
    return 0;
  for (int i=1; i<=3; i++) {
    const int diff = ma.captured(i).toInt() - mb.captured(i).toInt();
    if (diff)
      return diff;
  }
  // 1.0.0-beta.2 comes before 1.0.0
  const QStringList pa = ma.captured(4).split('.', Qt::SkipEmptyParts),
      pb = mb.captured(4).split('.', Qt::SkipEmptyParts);
  if (pa.isEmpty() || pb.isEmpty())
    return int(pa.isEmpty()) - int(pb.isEmpty());
  for (int i=0; i<qMin(pa.size(), pb.size()); i++) {
    bool na, nb;
    const int ia = pa.at(i).toInt(&na), ib = pb.at(i).toInt(&nb);
    // Numbers come before words
    const int diff = (na && nb) ? (ia - ib)
                                : ((na != nb) ? (na ? -1 : 1) : pa.at(i).compare(pb.at(i)));
    if (diff)
      return diff;
  }
  return int(pa.size() - pb.size());
}

UpdateCheck::Release
UpdateCheck::newest(const QList<Release> &releases, const QString &asset,
                    const QString &testPrefix, bool testBuilds) {
  Release newest;
  foreach (const Release &release, releases) {
    if (! (release.isVersion() || (testBuilds && release.tag.startsWith(testPrefix))))
      continue;
    // Without checksums nothing gets installed
    if ((! release.assets.contains(asset)) || (! release.assets.contains("SHA256SUMS")))
      continue;
    bool newer = (! newest.isValid()) || (release.date > newest.date);
    if (newest.isValid() && release.isVersion() && newest.isVersion())
      newer = compareVersions(release.tag.mid(1), newest.tag.mid(1)) > 0;
    if (newer)
      newest = release;
  }
  return newest;
}

UpdateCheck::Release
UpdateCheck::newestQrtx(const QList<Release> &releases, bool testBuilds) {
  return newest(releases, qrtxAsset(), "qrtx-test-", testBuilds);
}

UpdateCheck::Release
UpdateCheck::newestFirmware(const QList<Release> &releases, const QString &asset,
                            bool testBuilds) {
  return newest(releases, asset, "test-", testBuilds);
}

bool
UpdateCheck::isNewerQrtx(const Release &release, const QString &version, const QString &commit,
                         qint64 buildTime) {
  if ((! release.isValid()) || release.isCommit(commit))
    return false;
  // A version release holds the files of the tested build, published later than its commit:
  // compare the version, not the date.
  if (release.isVersion()) {
    bool ok;
    const int diff = compareVersions(release.tag.mid(1), version, &ok);
    if (ok)
      return diff > 0;
  }
  return release.date.toSecsSinceEpoch() > buildTime;
}

bool
UpdateCheck::isNewerFirmware(const Release &release, const QString &running,
                             const QList<Release> &releases) {
  if (! release.isValid())
    return false;
  QString word = running;
  if (word.endsWith("-dirty"))
    word.chop(6);
  const QString version = word.contains('+') ? word.section('+', 0, 0) : QString();
  const QString meta = word.section('+', -1), commit = meta.section('.', -1);
  if (release.isCommit(commit))
    return false;
  if (release.isVersion()) {
    bool ok;
    const int diff = compareVersions(release.tag.mid(1), version, &ok);
    if (ok)
      return diff > 0;
  }
  // The radio does not tell the time of its build: take that of the release it came from.
  foreach (const Release &own, releases) {
    // Exactly the version: no commits after the tag
    const bool tagged = (! version.isEmpty()) && (! meta.contains('.'))
        && (own.tag == "v" + version);
    if (tagged || own.isCommit(commit))
      return release.date > own.date;
  }
  return false;
}


/* ********************************************************************************************* *
 * Implementation of UpdateNotice
 * ********************************************************************************************* */
UpdateNotice::UpdateNotice(QWidget *parent)
  : QWidget(parent), _network(new QNetworkAccessManager(this))
{
  auto layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  setUpLine(_qrtx, "qrtxUpdate", tr("Install..."), "updates/skipQrtx");
  setUpLine(_firmware, "firmwareUpdate", tr("Firmware Library..."), "updates/skipFirmware");
  connect(_qrtx.action, &QPushButton::clicked, this, &UpdateNotice::installQrtx);
  connect(_firmware.action, &QPushButton::clicked, this, &UpdateNotice::showFirmware);
  setVisible(false);
}

void
UpdateNotice::setUpLine(Line &line, const QString &name, const QString &action,
                        const QString &skipKey) {
  auto frame = new QFrame();
  frame->setObjectName(name);
  frame->setStyleSheet(QString("#%1 { background: #e3eefb; border-bottom: 1px solid #b9d0ea; }"
                               "#%1 QLabel { color: #1d2b3a; }").arg(name));
  line.frame = frame;
  line.skipKey = skipKey;
  line.text = new QLabel();
  line.text->setWordWrap(true);
  line.text->setTextFormat(Qt::PlainText);
  line.action = new QPushButton(action);
  auto skip = new QPushButton(tr("Skip This Version"));
  skip->setObjectName(name + "Skip");
  skip->setToolTip(tr("Do not show this version again. The next one is shown."));
  auto later = new QPushButton(tr("Later"));
  later->setObjectName(name + "Later");
  later->setToolTip(tr("Show this again at the next start of qRTX."));

  auto row = new QHBoxLayout(frame);
  row->setContentsMargins(16, 8, 16, 8);
  row->addWidget(line.text, 1);
  row->addWidget(line.action);
  row->addWidget(skip);
  row->addWidget(later);
  layout()->addWidget(frame);
  frame->setVisible(false);

  Line *l = &line;
  connect(skip, &QPushButton::clicked, this, [this, l]() {
    Settings().setValue(l->skipKey, l->tag);
    update();
  });
  connect(later, &QPushButton::clicked, this, [this, l]() {
    l->later = l->tag;
    update();
  });
}

void
UpdateNotice::start() {
  _started = true;
  Settings settings;
  if (! settings.checkUpdates()) {
    update();
    return;
  }
  _releases = UpdateCheck::parse(settings.value(ReleasesKey).toByteArray());
  update();
  const qint64 age = settings.value(CheckedKey).toDateTime().secsTo(QDateTime::currentDateTimeUtc());
  if ((! settings.contains(CheckedKey)) || (age < 0) || (age >= CheckIntervalSecs))
    load();
}

void
UpdateNotice::settingsChanged() {
  if (_started)
    start();
}

void
UpdateNotice::setRadio(const QString &ident) {
  if (ident == _ident)
    return;
  _ident = ident;
  update();
}

void
UpdateNotice::load() {
  if (_loading)
    return;
  _loading = true;
  // QRTX_RELEASES_API replaces the GitHub API base URL (for tests with a local server).
  const QString api = qEnvironmentVariable("QRTX_RELEASES_API", "https://api.github.com");
  QNetworkRequest request(QUrl(QString("%1/repos/%2/releases?per_page=50")
                               .arg(api, FirmwareDownloadDialog::DefaultRepository)));
  request.setHeader(QNetworkRequest::UserAgentHeader,
                    QString("qRTX/%1").arg(QApplication::applicationVersion()));
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);
  request.setRawHeader("Accept", "application/vnd.github+json");
  request.setTransferTimeout(30000);
  QNetworkReply *reply = _network->get(request);
  connect(reply, &QNetworkReply::finished, this, [this, reply]() {
    reply->deleteLater();
    _loading = false;
    if (QNetworkReply::NoError != reply->error()) {
      logInfo() << "Update check: cannot load the releases: " << reply->errorString();
      return;
    }
    const QByteArray data = reply->readAll();
    const QList<UpdateCheck::Release> releases = UpdateCheck::parse(data);
    if (releases.isEmpty()) {
      logInfo() << "Update check: no releases in the answer.";
      return;
    }
    _releases = releases;
    Settings settings;
    settings.setValue(ReleasesKey, UpdateCheck::compact(data));
    settings.setValue(CheckedKey, QDateTime::currentDateTimeUtc());
    update();
  });
}

void
UpdateNotice::showLine(Line &line, const UpdateCheck::Release &release, const QString &text) {
  line.tag = release.tag;
  const bool show = release.isValid() && (line.later != release.tag)
      && (Settings().value(line.skipKey).toString() != release.tag);
  line.text->setText(release.isVersion()
                     ? text : text + " " + tr("Warning: this is an automatic test build, not "
                                              "tested on a radio."));
  line.frame->setVisible(show);
}

void
UpdateNotice::update() {
  Settings settings;
  const bool enabled = _started && settings.checkUpdates();
  const bool testBuilds = settings.offerTestBuilds();

  UpdateCheck::Release qrtx, firmware;
  if (enabled) {
    qrtx = UpdateCheck::newestQrtx(_releases, testBuilds);
    if (! UpdateCheck::isNewerQrtx(qrtx, QRTX_VERSION, QRTX_BUILD_COMMIT, QRTX_BUILD_TIME))
      qrtx = UpdateCheck::Release();
  }
  const QString platform = OpenRTXXModemInterface::platformOf(_ident);
  const QString running = _ident.section(' ', 2, 2, QString::SectionSkipEmpty);
  if (enabled && (! platform.isEmpty())) {
    firmware = UpdateCheck::newestFirmware(_releases, FirmwareDownloadDialog::assetName(platform),
                                           testBuilds);
    if (! UpdateCheck::isNewerFirmware(firmware, running, _releases))
      firmware = UpdateCheck::Release();
  }

  showLine(_qrtx, qrtx, tr("A newer qRTX is available: %1.").arg(qrtx.tag));
  showLine(_firmware, firmware, tr("A newer firmware for the connected radio is available: %1. "
                                   "The radio runs %2.").arg(firmware.tag, running));
  setVisible((! _qrtx.frame->isHidden()) || (! _firmware.frame->isHidden()));
}
