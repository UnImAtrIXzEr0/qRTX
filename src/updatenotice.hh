#ifndef UPDATENOTICE_HH
#define UPDATENOTICE_HH

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>
#include <QWidget>

class QLabel;
class QNetworkAccessManager;
class QPushButton;

/** Reads the list of the releases repository and decides what is newer. No network, no GUI.
 *
 * Versions ("v1.0.0-beta.2") are betas and stable releases, they hold qRTX and the firmware.
 * Everything else ("qrtx-test-<date>-<sha8>", "test-<date>-<sha8>") is an automatic test build
 * and only considered if the user asked for test builds in the preferences. */
class UpdateCheck
{
public:
  struct Release {
    QString tag;
    QDateTime date;
    QStringList assets;

    bool isValid() const { return ! tag.isEmpty(); }
    /** A beta or stable release, not a test build. */
    bool isVersion() const;
    /** Does the tag end with this commit (at least 7 characters)? */
    bool isCommit(const QString &commit) const;
  };

  /** File name of the qRTX package for this system. */
  static QString qrtxAsset();
  /** Parses the answer of the GitHub API, without drafts. Empty for anything else. */
  static QList<Release> parse(const QByteArray &json);
  /** The part of the answer that parse() needs, to keep it in the settings. */
  static QByteArray compact(const QByteArray &json);

  /** Order of two versions after semver.org (without "v", the part after "+" does not count):
   * less than, equal to or greater than 0. @c ok is false if one is not a version. */
  static int compareVersions(const QString &a, const QString &b, bool *ok=nullptr);

  /** Newest release with the qRTX package of this system, invalid if there is none. */
  static Release newestQrtx(const QList<Release> &releases, bool testBuilds);
  /** Newest release with the firmware file @c asset, invalid if there is none. */
  static Release newestFirmware(const QList<Release> &releases, const QString &asset,
                                bool testBuilds);

  /** Is @c release newer than the qRTX with this version (may be empty), commit and commit time? */
  static bool isNewerQrtx(const Release &release, const QString &version, const QString &commit,
                          qint64 buildTime);
  /** Is @c release newer than the firmware @c running, the third word of its identification:
   * "1.0.0-beta.2+6c24638", "1.0.0-beta.2+57.4d10f25" or only the commit? False if that cannot
   * be told, e.g. for a firmware somebody built. */
  static bool isNewerFirmware(const Release &release, const QString &running,
                              const QList<Release> &releases);

protected:
  static Release newest(const QList<Release> &releases, const QString &asset,
                        const QString &testPrefix, bool testBuilds);
};


/** Lines at the top of the main window: a newer qRTX or a newer firmware for the connected radio
 * is available. Hidden while there is nothing to tell.
 *
 * The release list is loaded at the start of qRTX, at most once a day and in the background.
 * Without a network or on any error nothing is shown. GitHub gets a plain request for the public
 * list, with the qRTX version as user agent. */
class UpdateNotice: public QWidget
{
  Q_OBJECT

public:
  explicit UpdateNotice(QWidget *parent=nullptr);

  /** Looks for updates, unless switched off in the preferences. */
  void start();
  /** Applies changed preferences, does nothing before start(). */
  void settingsChanged();
  /** Identification of the connected radio, empty without one. */
  void setRadio(const QString &ident);

signals:
  /** The user wants to install the newer qRTX. */
  void installQrtx();
  /** The user wants to see the newer firmware. */
  void showFirmware();

protected:
  struct Line {
    QWidget *frame;
    QLabel *text;
    QPushButton *action;
    /** Settings key of the version to skip. */
    QString skipKey;
    /** The release shown and the one put off until the next start. */
    QString tag, later;
  };

  void setUpLine(Line &line, const QString &name, const QString &action, const QString &skipKey);
  void showLine(Line &line, const UpdateCheck::Release &release, const QString &text);
  void load();
  void update();

protected:
  QNetworkAccessManager *_network;
  Line _qrtx, _firmware;
  QList<UpdateCheck::Release> _releases;
  QString _ident;
  bool _started = false, _loading = false;
};

#endif // UPDATENOTICE_HH
