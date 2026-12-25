#ifndef FIRMWAREDOWNLOAD_HH
#define FIRMWAREDOWNLOAD_HH

#include <QDialog>
#include <QJsonArray>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>

class QComboBox;
class QLineEdit;
class QLabel;
class QPushButton;
class QCheckBox;

/** Lists the firmware releases of the public releases repository on GitHub and downloads one.
 *
 * Every release there carries openrtx_<radio>.bin (TYT container), SHA256SUMS and
 * build-info.json. The dialog downloads the image for the selected radio (MD-UV3x0, MD-3x0 or DM-1701),
 * checks it against SHA256SUMS and
 * hands it to the caller, which adds it to the firmware library. No GitHub login is needed. */
class FirmwareDownloadDialog: public QDialog
{
  Q_OBJECT

public:
  /** Default releases repository ("owner/name"). */
  static const QString DefaultRepository;
  /** File name of the firmware asset for an OpenRTX platform ("MD-UV3x0", "MD-3x0", "DM-1701"). */
  static QString assetName(const QString &platform);

  /** @c platform preselects the radio (e.g. the one connected), empty for the last choice. */
  explicit FirmwareDownloadDialog(const QString &platform=QString(), QWidget *parent=nullptr);

  /** The downloaded, verified firmware file (valid after accept()). */
  const QByteArray &firmware() const;
  /** Display name for the library entry. */
  const QString &name() const;
  /** Origin for the library entry (release URL and source commit). */
  const QString &origin() const;

public slots:
  /** Cancel, Esc and closing the window also stop a running download. */
  void reject() override;

protected slots:
  void refresh();
  void onReleaseChanged();
  void download();

protected:
  /** Fetches a URL, waiting with a busy cursor. Returns false and sets error on failure.
   * Meanwhile only Cancel can be used. */
  bool fetch(const QUrl &url, QByteArray &data, QString &error, bool api);
  /** The selected release object or an empty object. */
  QJsonObject selectedRelease() const;
  /** Asset name for the radio selected in the dialog. */
  QString selectedAsset() const;
  /** URL of the named asset of a release or an empty URL. */
  static QUrl assetUrl(const QJsonObject &release, const QString &name);

protected:
  QNetworkAccessManager _network;
  QJsonArray _releases;
  QLineEdit *_repository;
  QCheckBox *_showTest;
  QComboBox *_radio;
  QComboBox *_release;
  QLabel *_details;
  QPushButton *_refreshButton;
  QPushButton *_downloadButton;
  /** The running request, if any. */
  QPointer<QNetworkReply> _reply;
  /** The user cancelled: whatever is still running must not accept the dialog. */
  bool _rejected = false;
  QByteArray _firmware;
  QString _name, _origin;
};

#endif // FIRMWAREDOWNLOAD_HH
