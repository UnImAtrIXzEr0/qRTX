#include "firmwaredownload.hh"
#include "confirmdialog.hh"
#include "settings.hh"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QComboBox>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QEventLoop>
#include <QTimer>
#include <QSettings>
#include <QCryptographicHash>
#include <QMessageBox>
#include <QApplication>
#include <QLocale>
#include <QRegularExpression>

const QString FirmwareDownloadDialog::DefaultRepository = "UnImAtrIXzEr0/openrtx-releases";
static const char *RepositoryKey = "firmware/releasesRepository";
static const char *RadioKey = "firmware/downloadPlatform";
static const int TimeoutMs = 30000;

QString
FirmwareDownloadDialog::assetName(const QString &platform) {
  // Asset names of the release job in OpenRTX (.github/workflows/main.yml): openrtx_<target>.bin.
  if ("DM-1701" == platform)
    return "openrtx_dm1701.bin";
  if ("MD-3x0" == platform)
    return "openrtx_md3x0.bin";
  return "openrtx_mduv3x0.bin";
}

FirmwareDownloadDialog::FirmwareDownloadDialog(const QString &platform, QWidget *parent)
  : QDialog(parent), _network(this)
{
  setWindowTitle(tr("Download Firmware"));
  resize(560, 300);

  QSettings settings;
  auto layout = new QVBoxLayout(this);
  auto intro = new QLabel(tr(
      "Downloads OpenRTX firmware for the MD-UV3x0 / RT3S, the MD-380/390 (partly tested) or the DM-1701 "
      "(untested) from the releases repository on GitHub and adds it to the firmware library. Nothing is written to "
      "the radio here."));
  intro->setWordWrap(true);
  layout->addWidget(intro);

  auto form = new QFormLayout();
  auto repoRow = new QHBoxLayout();
  _repository = new QLineEdit(settings.value(RepositoryKey, DefaultRepository).toString());
  _repository->setPlaceholderText(DefaultRepository);
  _repository->setToolTip(tr("GitHub repository holding the releases, as owner/name."));
  _refreshButton = new QPushButton(tr("Refresh"));
  repoRow->addWidget(_repository, 1);
  repoRow->addWidget(_refreshButton);
  form->addRow(tr("Repository:"), repoRow);

  _showTest = new QCheckBox(tr("Show test builds"));
  _showTest->setChecked(Settings().offerTestBuilds());
  _showTest->setToolTip(tr("Test builds are made automatically from the integration branch. "
                           "They are not tested on a radio."));
  form->addRow(QString(), _showTest);

  _radio = new QComboBox();
  _radio->addItem(tr("MD-UV380/390, RT3S"), "MD-UV3x0");
  _radio->addItem(tr("MD-380/390, RT3 (partly tested)"), "MD-3x0");
  _radio->addItem(tr("DM-1701 (untested)"), "DM-1701");
  int radioIdx = _radio->findData(platform.isEmpty() ? settings.value(RadioKey, "MD-UV3x0").toString()
                                                     : platform);
  _radio->setCurrentIndex(qMax(0, radioIdx));
  _radio->setToolTip(tr("The radio the firmware is made for. qRTX only writes it to that radio."));
  form->addRow(tr("Radio:"), _radio);

  _release = new QComboBox();
  form->addRow(tr("Release:"), _release);
  layout->addLayout(form);

  _details = new QLabel();
  _details->setWordWrap(true);
  _details->setTextFormat(Qt::RichText);
  _details->setOpenExternalLinks(true);
  _details->setAlignment(Qt::AlignTop | Qt::AlignLeft);
  layout->addWidget(_details, 1);

  auto box = new QDialogButtonBox(QDialogButtonBox::Cancel);
  _downloadButton = box->addButton(tr("Download"), QDialogButtonBox::AcceptRole);
  _downloadButton->setEnabled(false);
  layout->addWidget(box);

  connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
  connect(_downloadButton, &QPushButton::clicked, this, &FirmwareDownloadDialog::download);
  connect(_refreshButton, &QPushButton::clicked, this, &FirmwareDownloadDialog::refresh);
  connect(_repository, &QLineEdit::returnPressed, this, &FirmwareDownloadDialog::refresh);
  // Only for this window, the preferences say what it starts with.
  connect(_showTest, &QCheckBox::clicked, this, [this](bool checked) {
    if (checked && (! confirmTestBuilds(this))) {
      _showTest->setChecked(false);
      return;
    }
    refresh();
  });
  connect(_radio, &QComboBox::currentIndexChanged, this, &FirmwareDownloadDialog::refresh);
  connect(_release, &QComboBox::currentIndexChanged, this, &FirmwareDownloadDialog::onReleaseChanged);

  QTimer::singleShot(0, this, &FirmwareDownloadDialog::refresh);
}

const QByteArray &
FirmwareDownloadDialog::firmware() const {
  return _firmware;
}

const QString &
FirmwareDownloadDialog::name() const {
  return _name;
}

const QString &
FirmwareDownloadDialog::origin() const {
  return _origin;
}

bool
FirmwareDownloadDialog::fetch(const QUrl &url, QByteArray &data, QString &error, bool api) {
  QNetworkRequest request(url);
  request.setHeader(QNetworkRequest::UserAgentHeader,
                    QString("qRTX/%1").arg(QApplication::applicationVersion()));
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);
  if (api)
    request.setRawHeader("Accept", "application/vnd.github+json");
  request.setTransferTimeout(TimeoutMs);

  if (_rejected)
    return false;
  // Everything but Cancel is disabled, so that no second request starts meanwhile.
  QList<QWidget *> disabled;
  foreach (QWidget *w, QList<QWidget *>({_repository, _refreshButton, _showTest, _radio, _release,
                                         _downloadButton}))
    if (w->isEnabled()) {
      w->setEnabled(false);
      disabled.append(w);
    }
  setCursor(Qt::BusyCursor);
  QNetworkReply *reply = _network.get(request);
  _reply = reply;
  QEventLoop loop;
  connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
  loop.exec();
  unsetCursor();
  foreach (QWidget *w, disabled)
    w->setEnabled(true);

  int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  data = reply->readAll();
  bool ok = (QNetworkReply::NoError == reply->error());
  if (! ok) {
    if (404 == status)
      error = tr("Not found: %1").arg(url.toString());
    else if (403 == status && api)
      error = tr("GitHub refused the request (rate limit of 60 requests per hour without login?). "
                 "Please try again later.");
    else
      error = reply->errorString();
  }
  reply->deleteLater();
  return ok && (! _rejected);
}

void
FirmwareDownloadDialog::reject() {
  _rejected = true;
  if (_reply)
    _reply->abort();
  QDialog::reject();
}

void
FirmwareDownloadDialog::refresh() {
  QString repo = _repository->text().trimmed();
  if (repo.isEmpty())
    repo = DefaultRepository;
  if (! QRegularExpression("^[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+$").match(repo).hasMatch()) {
    _details->setText(tr("Enter the repository as owner/name."));
    return;
  }
  QSettings settings;
  settings.setValue(RepositoryKey, repo);
  settings.setValue(RadioKey, _radio->currentData().toString());
  const QString asset = selectedAsset();

  _release->blockSignals(true);
  _release->clear();
  _release->blockSignals(false);
  _releases = QJsonArray();
  _downloadButton->setEnabled(false);
  _details->setText(tr("Loading the release list..."));

  QByteArray data; QString error;
  // QRTX_RELEASES_API replaces the GitHub API base URL (for tests with a local server).
  QString api = qEnvironmentVariable("QRTX_RELEASES_API", "https://api.github.com");
  if (! fetch(QUrl(QString("%1/repos/%2/releases?per_page=50").arg(api, repo)),
              data, error, true)) {
    if (_rejected)
      return;
    _details->setText(tr("Cannot load the releases of %1: %2").arg(repo.toHtmlEscaped(),
                                                                    error.toHtmlEscaped()));
    return;
  }

  QJsonArray all = QJsonDocument::fromJson(data).array();
  _release->blockSignals(true);
  foreach (const QJsonValue &v, all) {
    QJsonObject rel = v.toObject();
    if (rel.value("draft").toBool())
      continue;
    // A version (v1.0.0-beta.1) is a tested beta even as a pre-release: always listed. Automatic
    // test builds only with "show test builds".
    bool beta = rel.value("tag_name").toString().startsWith("v");
    if (rel.value("prerelease").toBool() && (! beta) && (! _showTest->isChecked()))
      continue;
    if (assetUrl(rel, asset).isEmpty())
      continue;
    QString title = rel.value("name").toString();
    if (title.isEmpty())
      title = rel.value("tag_name").toString();
    if (rel.value("prerelease").toBool())
      title += beta ? tr(" (beta)") : tr(" (test)");
    _release->addItem(title, _releases.size());
    _releases.append(rel);
  }
  _release->blockSignals(false);

  if (_releases.isEmpty()) {
    _details->setText(tr("%1 has no release with firmware for the %2.")
                      .arg(repo.toHtmlEscaped(), _radio->currentText().toHtmlEscaped()));
    return;
  }
  _release->setCurrentIndex(0);
  onReleaseChanged();
}

QJsonObject
FirmwareDownloadDialog::selectedRelease() const {
  if (_release->currentIndex() < 0)
    return QJsonObject();
  return _releases.at(_release->currentData().toInt()).toObject();
}

QString
FirmwareDownloadDialog::selectedAsset() const {
  return assetName(_radio->currentData().toString());
}

QUrl
FirmwareDownloadDialog::assetUrl(const QJsonObject &release, const QString &name) {
  foreach (const QJsonValue &v, release.value("assets").toArray()) {
    QJsonObject asset = v.toObject();
    if (name == asset.value("name").toString())
      return QUrl(asset.value("browser_download_url").toString());
  }
  return QUrl();
}

void
FirmwareDownloadDialog::onReleaseChanged() {
  QJsonObject rel = selectedRelease();
  if (rel.isEmpty()) {
    _downloadButton->setEnabled(false);
    return;
  }
  QDateTime date = QDateTime::fromString(rel.value("published_at").toString(), Qt::ISODate);
  QString text = QString("<b>%1</b><br>").arg(rel.value("tag_name").toString().toHtmlEscaped());
  text += tr("Published: %1").arg(QLocale().toString(date.toLocalTime(), QLocale::ShortFormat));
  if (rel.value("prerelease").toBool() && rel.value("tag_name").toString().startsWith("v"))
    text += "<br>" + tr("Beta version: tested on a radio, not yet a stable release. Keep a backup "
                        "of your current firmware.");
  else if (rel.value("prerelease").toBool())
    text += "<br>" + tr("Test build: made automatically, not tested on a radio. Keep a backup of "
                        "your current firmware.");
  QString body = rel.value("body").toString().trimmed();
  if (! body.isEmpty())
    text += "<p>" + body.left(600).toHtmlEscaped().replace("\n", "<br>") + "</p>";
  text += QString("<p><a href=\"%1\">%2</a></p>")
      .arg(rel.value("html_url").toString().toHtmlEscaped(), tr("Show on GitHub"));
  _details->setText(text);
  _downloadButton->setEnabled(true);
}

void
FirmwareDownloadDialog::download() {
  QJsonObject rel = selectedRelease();
  if (rel.isEmpty())
    return;
  QString tag = rel.value("tag_name").toString();
  const QString asset = selectedAsset();

  QByteArray image, sums, info; QString error;
  if (! fetch(assetUrl(rel, asset), image, error, false)) {
    if (_rejected)
      return;
    QMessageBox::critical(this, tr("Download Failed"), error);
    return;
  }

  // The checksum file is required: an image that cannot be checked is not stored.
  QUrl sumsUrl = assetUrl(rel, "SHA256SUMS");
  if (sumsUrl.isEmpty() || (! fetch(sumsUrl, sums, error, false))) {
    if (_rejected)
      return;
    QMessageBox::critical(this, tr("Download Failed"),
                          tr("Release %1 has no usable SHA256SUMS, the download cannot be checked.").arg(tag));
    return;
  }
  QString expected;
  foreach (const QString &line, QString::fromUtf8(sums).split('\n', Qt::SkipEmptyParts)) {
    QStringList parts = line.simplified().split(' ');
    if ((2 == parts.size()) && (asset == parts.at(1).mid(parts.at(1).startsWith('*') ? 1 : 0)))
      expected = parts.at(0).toLower();
  }
  QString actual = QCryptographicHash::hash(image, QCryptographicHash::Sha256).toHex();
  if (expected.isEmpty() || (expected != actual)) {
    QMessageBox::critical(this, tr("Download Failed"),
                          tr("The checksum of %1 does not match SHA256SUMS of release %2. "
                             "The file was not stored.").arg(asset, tag));
    return;
  }

  _origin = rel.value("html_url").toString();
  QUrl infoUrl = assetUrl(rel, "build-info.json");
  if ((! infoUrl.isEmpty()) && fetch(infoUrl, info, error, false)) {
    QJsonObject obj = QJsonDocument::fromJson(info).object();
    QString commit = obj.value("commit").toString();
    if (! commit.isEmpty())
      _origin += QString(" (%1@%2)").arg(obj.value("source").toString(), commit.left(12));
  }
  if (_rejected)
    return;

  _firmware = image;
  if ("DM-1701" == _radio->currentData().toString())
    _name = QString("OpenRTX %1 (DM-1701)").arg(tag);
  else if ("MD-3x0" == _radio->currentData().toString())
    _name = QString("OpenRTX %1 (MD-380/390)").arg(tag);
  else
    _name = QString("OpenRTX %1").arg(tag);
  accept();
}
