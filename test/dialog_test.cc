#include "dialog_test.hh"
#include "confirmdialog.hh"
#include "devicesettingsview.hh"
#include "settings.hh"
#include "batterygate.hh"
#include "jobrunner.hh"
#include "firmwaredialog.hh"
#include "firmwaredownload.hh"
#include "firmwarelibrary.hh"
#include "flageditdialog.hh"
#include "squelchedit.hh"
#include "channel.hh"
#include "m17chatview.hh"
#include "openrtx_chat.hh"
#include "frequencytrimdialog.hh"
#include "radiotransferdialog.hh"
#include "openrtx_uv390.hh"
#include "updatenotice.hh"
#include "build_info.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpSocket>
#include "usbserial.hh"
#include <QTest>
#include <QApplication>
#include <QAbstractButton>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QLabel>
#include <QLayout>
#include <QListWidget>
#include <QLocale>
#include <QMetaEnum>
#include <QMessageBox>
#include <QMutex>
#include <QPointer>
#include <QProgressDialog>
#include <QPushButton>
#include <QSettings>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QTreeWidget>
#include <atomic>
#include <functional>
#if defined(Q_OS_LINUX)
#include <pty.h>
#include <termios.h>
#include <unistd.h>
#include <poll.h>
#endif

enum class How { Close, Escape, Cancel, Accept };
Q_DECLARE_METATYPE(How)

static void
rejectRows() {
  QTest::addColumn<How>("how");
  QTest::newRow("window closed") << How::Close;
  QTest::newRow("Esc") << How::Escape;
  QTest::newRow("Cancel") << How::Cancel;
}

/* Leaves the dialog the way a user does. close() is what the window's X does. */
static void
leave(QWidget *dialog, How how) {
  switch (how) {
  case How::Close: dialog->close(); return;
  case How::Escape: QTest::keyClick(dialog, Qt::Key_Escape); return;
  case How::Cancel:
  case How::Accept:
    foreach (QAbstractButton *b, dialog->findChildren<QAbstractButton *>()) {
      bool cancel = b->text().remove('&') == "Cancel";
      if (qobject_cast<QPushButton *>(b) && (cancel == (How::Cancel == how))) {
        b->click();
        return;
      }
    }
    QFAIL("Button not found.");
  }
}

static void
leaveModal(How how, int delay=50) {
  QTimer::singleShot(delay, qApp, [how]() {
    QVERIFY(QApplication::activeModalWidget());
    leave(QApplication::activeModalWidget(), how);
  });
}

void
DialogTest::initTestCase() {
  // The settings go to the temporary XDG_CONFIG_HOME set in main().
  QApplication::setOrganizationName("qrtx-test");
  QApplication::setApplicationName("dialog-test");
}

void
DialogTest::testLanguage() {
  Settings settings;
  settings.remove("language");
  QCOMPARE(settings.language(), QString("en"));
  QCOMPARE(settings.uiLanguage(), QString("en"));
  settings.setLanguage("de");
  QCOMPARE(settings.uiLanguage(), QString("de"));
  settings.setLanguage("system");
  bool german = QLocale::system().uiLanguages().value(0).startsWith("de");
  QCOMPARE(settings.uiLanguage(), QString(german ? "de" : "en"));
  settings.setValue("language", "xx");
  QCOMPARE(settings.uiLanguage(), QString("en"));
  settings.remove("language");
}

void
DialogTest::testConfirm_data() {
  rejectRows();
  QTest::newRow("Start") << How::Accept;
}

void
DialogTest::testConfirm() {
  QFETCH(How, how);
  leaveModal(how);
  QCOMPARE(confirmAction(nullptr, "Full Device Backup", "Text", "Start Backup"),
           How::Accept == how);
}

void
DialogTest::testBatteryGate_data() {
  rejectRows();
}

void
DialogTest::testBatteryGate() {
  QFETCH(How, how);
  BatteryCheck::Reading low;
  QVERIFY(BatteryCheck::parse("BATT mv=7000 pct=10", low));
  foreach (const BatteryCheck::Reading &reading,
           QList<BatteryCheck::Reading>({low, BatteryCheck::Reading()})) {
    QTimer::singleShot(50, qApp, [how]() {
      QWidget *box = QApplication::activeModalWidget();
      QVERIFY(box);
      // Even with the confirmation ticked
      box->findChild<QCheckBox *>()->setChecked(true);
      leave(box, how);
    });
    QVERIFY(! BatteryGate::confirm(nullptr, reading, "The backup"));
  }
}

void
DialogTest::testJobCancel_data() {
  rejectRows();
}

void
DialogTest::testJobCancel() {
  QFETCH(How, how);
  std::atomic<bool> cancelled(false), stayed(false);
  leaveModal(how, 200);
  QTimer::singleShot(400, qApp, [&stayed]() {
    // The job needs a moment to stop: the window must still be there.
    auto dialog = qobject_cast<QProgressDialog *>(QApplication::activeModalWidget());
    stayed = dialog && dialog->isVisible() && dialog->labelText().startsWith("Cancelling");
  });
  bool ok = runJob(nullptr, "Reading", [&cancelled](const JobProgress &progress) {
    for (int i=0; (i<500) && (! cancelled); i++) {
      progress(i/5, "Step");
      QThread::msleep(10);
    }
    QThread::msleep(500);
    return ! cancelled;
  }, &cancelled);
  QVERIFY(! ok);
  QVERIFY(cancelled);
  QVERIFY(stayed);
}

void
DialogTest::testJobNotCancellable() {
  bool visible = false, button = true;
  QTimer::singleShot(200, qApp, [&visible, &button]() {
    QWidget *dialog = QApplication::activeModalWidget();
    QVERIFY(dialog);
    button = nullptr != dialog->findChild<QPushButton *>();
    leave(dialog, How::Escape);
    leave(dialog, How::Close);
    visible = dialog->isVisible();
  });
  QVERIFY(runJob(nullptr, "Writing", [](const JobProgress &) {
    QThread::msleep(500);
    return true;
  }));
  QVERIFY(visible);
  QVERIFY(! button);
}

void
DialogTest::testDownloadCancel_data() {
  rejectRows();
}

void
DialogTest::testDownloadCancel() {
  QFETCH(How, how);
  // Accepts the connection, but never answers.
  QTcpServer server;
  QVERIFY(server.listen(QHostAddress::LocalHost));
  qputenv("QRTX_RELEASES_API", QString("http://127.0.0.1:%1").arg(server.serverPort()).toUtf8());
  qputenv("no_proxy", "127.0.0.1");
  FirmwareDownloadDialog dialog;
  bool requested = false;
  QTimer::singleShot(500, &dialog, [&]() {
    requested = server.hasPendingConnections();
    leave(&dialog, how);
  });
  QElapsedTimer timer; timer.start();
  QCOMPARE(dialog.exec(), int(QDialog::Rejected));
  QVERIFY(requested);
  QVERIFY(dialog.firmware().isEmpty());
  QVERIFY(timer.elapsed() < 5000);
}

void
DialogTest::testVersionOrder_data() {
  QTest::addColumn<QString>("a");
  QTest::addColumn<QString>("b");
  QTest::addColumn<int>("order");
  QTest::newRow("same") << "1.0.0-beta.2" << "1.0.0-beta.2" << 0;
  QTest::newRow("commits after the tag") << "1.0.0-beta.2" << "1.0.0-beta.2+57.4d10f25" << 0;
  QTest::newRow("next beta") << "1.0.0-beta.3" << "1.0.0-beta.2" << 1;
  QTest::newRow("ten after nine") << "1.0.0-beta.10" << "1.0.0-beta.9" << 1;
  QTest::newRow("stable after beta") << "1.0.0" << "1.0.0-beta.9" << 1;
  QTest::newRow("beta of the next version") << "1.1.0-beta.1" << "1.0.0" << 1;
  QTest::newRow("rc after beta") << "1.0.0-rc.1" << "1.0.0-beta.4" << 1;
}

void
DialogTest::testVersionOrder() {
  QFETCH(QString, a);
  QFETCH(QString, b);
  QFETCH(int, order);
  bool ok = false;
  int ab = UpdateCheck::compareVersions(a, b, &ok), ba = UpdateCheck::compareVersions(b, a);
  QVERIFY(ok);
  QCOMPARE((ab > 0) - (ab < 0), order);
  QCOMPARE((ba > 0) - (ba < 0), -order);
  UpdateCheck::compareVersions(a, "4d10f25", &ok);
  QVERIFY(! ok);
}

static QJsonObject
release(const QString &tag, const QString &date, const QStringList &assets) {
  QJsonArray list;
  foreach (const QString &name, assets + QStringList("SHA256SUMS"))
    list.append(QJsonObject{{"name", name}, {"browser_download_url", "https://example.org"}});
  return QJsonObject{{"tag_name", tag}, {"published_at", date}, {"draft", false},
                     {"prerelease", true}, {"assets", list}};
}

static QByteArray
releaseList(const QString &version) {
  const QString fw = "openrtx_mduv3x0.bin", app = UpdateCheck::qrtxAsset();
  QJsonObject draft = release("v9.0.0", "2099-01-09T00:00:00Z", {fw, app});
  draft["draft"] = true;
  return QJsonDocument(QJsonArray{
    draft,
    release("test-20990103-0000-bbbbbbbb", "2099-01-03T00:00:00Z", {fw}),
    release("qrtx-test-20990103-0000-cccccccc", "2099-01-03T00:00:00Z", {app}),
    release(version, "2099-01-02T00:00:00Z", {fw, app}),
    release("test-20990101-0000-aaaaaaaa", "2099-01-01T00:00:00Z", {fw}),
    release("v1.0.0-beta.2", "2026-12-23T05:24:26Z", {fw, app})}).toJson();
}

void
DialogTest::testUpdateChoice() {
  const QByteArray json = releaseList("v1.0.0-beta.3");
  const auto list = UpdateCheck::parse(json);
  QCOMPARE(list.size(), 5);
  QCOMPARE(UpdateCheck::parse(UpdateCheck::compact(json)).size(), 5);
  QVERIFY(UpdateCheck::parse("{\"message\": \"rate limit\"}").isEmpty());

  // Test builds only on request
  const auto beta = UpdateCheck::newestQrtx(list, false), test = UpdateCheck::newestQrtx(list, true);
  QCOMPARE(beta.tag, QString("v1.0.0-beta.3"));
  QCOMPARE(test.tag, QString("qrtx-test-20990103-0000-cccccccc"));
  QVERIFY(UpdateCheck::isNewerQrtx(beta, "1.0.0-beta.2", "ddddddddd", 0));
  QVERIFY(UpdateCheck::isNewerQrtx(beta, "1.0.0-beta.2+5", "ddddddddd", 0));
  QVERIFY(! UpdateCheck::isNewerQrtx(beta, "1.0.0-beta.3", "ddddddddd", 0));
  QVERIFY(! UpdateCheck::isNewerQrtx(beta, "1.0.0", "ddddddddd", 0));
  QVERIFY(! UpdateCheck::isNewerQrtx(test, "1.0.0-beta.3+1", "ccccccccccc", 0));
  QVERIFY(UpdateCheck::isNewerQrtx(test, "1.0.0-beta.3+1", "ddddddddd", 0));

  const auto fw = UpdateCheck::newestFirmware(list, "openrtx_mduv3x0.bin", false);
  const auto fwTest = UpdateCheck::newestFirmware(list, "openrtx_mduv3x0.bin", true);
  QCOMPARE(fw.tag, QString("v1.0.0-beta.3"));
  QCOMPARE(fwTest.tag, QString("test-20990103-0000-bbbbbbbb"));
  QVERIFY(! UpdateCheck::newestFirmware(list, "openrtx_dm1701.bin", true).isValid());
  QVERIFY(UpdateCheck::isNewerFirmware(fw, "1.0.0-beta.2+6c24638", list));
  QVERIFY(UpdateCheck::isNewerFirmware(fw, "1.0.0-beta.2+57.4d10f25", list));
  QVERIFY(! UpdateCheck::isNewerFirmware(fw, "1.0.0-beta.3+6c24638", list));
  QVERIFY(! UpdateCheck::isNewerFirmware(fw, "1.0.0-beta.3+4.6c24638", list));
  // Only a commit: known or somebody's own build
  QVERIFY(UpdateCheck::isNewerFirmware(fw, "aaaaaaa", list));
  QVERIFY(! UpdateCheck::isNewerFirmware(fw, "1234567", list));
  QVERIFY(! UpdateCheck::isNewerFirmware(fw, "", list));
  // Test builds
  QVERIFY(UpdateCheck::isNewerFirmware(fwTest, "1.0.0-beta.3+6c24638", list));
  QVERIFY(UpdateCheck::isNewerFirmware(fwTest, "1.0.0-beta.2+9.aaaaaaa", list));
  QVERIFY(! UpdateCheck::isNewerFirmware(fwTest, "1.0.0-beta.3+9.bbbbbbb", list));
  QVERIFY(! UpdateCheck::isNewerFirmware(fwTest, "1.0.0-beta.3+9.1234567-dirty", list));
}

/* Stands in for the GitHub API. */
class ReleaseServer: public QTcpServer
{
public:
  explicit ReleaseServer(const QByteArray &answer) {
    connect(this, &QTcpServer::newConnection, this, [this, answer]() {
      QTcpSocket *socket = nextPendingConnection();
      connect(socket, &QTcpSocket::readyRead, socket, [this, socket, answer]() {
        requests.append(socket->readAll());
        socket->write(answer);
        socket->disconnectFromHost();
      });
    });
    listen(QHostAddress::LocalHost);
    qputenv("QRTX_RELEASES_API", QString("http://127.0.0.1:%1").arg(serverPort()).toUtf8());
    qputenv("no_proxy", "127.0.0.1");
  }
  QList<QByteArray> requests;
};

void
DialogTest::testUpdateNotice() {
  Settings settings;
  settings.remove("updates");
  const QByteArray json = releaseList("v99.0.0");
  const QString radio = "OpenRTX MD-UV3x0 1.0.0-beta.2+6c24638 ORTXSEG1 WL";
  auto shown = [](UpdateNotice &notice, const char *name) {
    return ! notice.findChild<QFrame *>(name)->isHidden();
  };

  // An error stays silent and is tried again
  {
    ReleaseServer server("HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\n\r\n");
    UpdateNotice notice;
    notice.start();
    QTRY_COMPARE(server.requests.size(), 1);
    QTest::qWait(200);
    QVERIFY(notice.isHidden());
    QVERIFY(! settings.contains("updates/checked"));
  }

  ReleaseServer server("HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number(json.size())
                       + "\r\n\r\n" + json);
  // Switched off: no request
  settings.setCheckUpdates(false);
  {
    UpdateNotice notice;
    notice.setRadio(radio);
    notice.start();
    QTest::qWait(200);
    QCOMPARE(server.requests.size(), 0);
    QVERIFY(notice.isHidden());
  }
  settings.setCheckUpdates(true);

  {
    UpdateNotice notice;
    notice.start();
    QTRY_VERIFY(shown(notice, "qrtxUpdate"));
    QVERIFY(! server.requests.at(0).contains("Cookie"));
    // The firmware only with a radio
    QVERIFY(! shown(notice, "firmwareUpdate"));
    notice.setRadio(radio);
    QVERIFY(shown(notice, "firmwareUpdate"));
    foreach (QLabel *label, notice.findChildren<QLabel *>())
      QVERIFY(label->text().contains("v99.0.0") && (! label->text().contains("Warning")));
    notice.setRadio(QString());
    QVERIFY(! shown(notice, "firmwareUpdate"));
    notice.findChild<QPushButton *>("qrtxUpdateLater")->click();
    QVERIFY(notice.isHidden());
  }
  {
    // Next start on the same day: no new request, "Later" is over
    UpdateNotice notice;
    notice.setRadio(radio);
    notice.start();
    QVERIFY(shown(notice, "qrtxUpdate"));
    notice.findChild<QPushButton *>("firmwareUpdateSkip")->click();
    QVERIFY(! shown(notice, "firmwareUpdate"));
    QVERIFY(shown(notice, "qrtxUpdate"));
    notice.findChild<QPushButton *>("qrtxUpdateSkip")->click();
    QTest::qWait(200);
    QCOMPARE(server.requests.size(), 1);
  }
  {
    // Skipped for good, but test builds are other releases and come with a warning
    UpdateNotice notice;
    notice.setRadio(radio);
    notice.start();
    QVERIFY(notice.isHidden());
    settings.setOfferTestBuilds(true);
    notice.settingsChanged();
    QVERIFY(shown(notice, "qrtxUpdate"));
    foreach (QLabel *label, notice.findChildren<QLabel *>())
      QVERIFY(label->text().contains("test-2099") && label->text().contains("Warning"));
  }
  // A day later
  settings.setValue("updates/checked", QDateTime::currentDateTimeUtc().addSecs(-25*3600));
  UpdateNotice notice;
  notice.start();
  QTRY_COMPARE(server.requests.size(), 2);
  settings.remove("updates");
}

void
DialogTest::testTestBuildsWarning_data() {
  rejectRows();
  QTest::newRow("Offer Test Builds") << How::Accept;
}

void
DialogTest::testTestBuildsWarning() {
  QFETCH(How, how);
  Settings settings;
  settings.remove("updates");
  SettingsDialog dialog;
  auto box = dialog.findChild<QCheckBox *>("testBuilds");
  QVERIFY(dialog.findChild<QCheckBox *>("checkUpdates")->isChecked());
  QVERIFY(! box->isChecked());
  dialog.show();
  leaveModal(how);
  box->click();
  QCOMPARE(box->isChecked(), How::Accept == how);
  dialog.accept();
  QCOMPARE(settings.offerTestBuilds(), How::Accept == how);
  settings.remove("updates");
}

void
DialogTest::testFlagDialog_data() {
  rejectRows();
  QTest::newRow("OK") << How::Accept;
}

void
DialogTest::testFlagDialog() {
  QFETCH(How, how);
  FlagEditDialog dialog(QMetaEnum::fromType<Qt::Alignment>());
  // The item view takes the value as soon as the dialog gets hidden, before exec() returns.
  bool acceptedWhenHidden = false;
  struct Filter: public QObject {
    std::function<void()> hidden;
    bool eventFilter(QObject *, QEvent *event) override {
      if (QEvent::Hide == event->type())
        hidden();
      return false;
    }
  } filter;
  filter.hidden = [&]() { acceptedWhenHidden = dialog.accepted(); };
  dialog.installEventFilter(&filter);
  leaveModal(how);
  dialog.exec();
  QCOMPARE(acceptedWhenHidden, How::Accept == how);
}

#if defined(Q_OS_LINUX)
/* Radio with OpenRTX on a pseudo terminal: identifies itself and sends a flash backup by XMODEM. */
class FakeRadio: public QThread
{
public:
  FakeRadio() {
    char name[128];
    struct termios raw; cfmakeraw(&raw); raw.c_cflag |= CS8 | CREAD | CLOCAL;
    if (0 == openpty(&_master, &_slave, name, &raw, nullptr))
      port = name;
  }
  ~FakeRadio() {
    stop = true; wait();
    ::close(_master); ::close(_slave);
  }
  QString port;
  std::atomic<bool> stop{false}, cancelled{false};
  std::atomic<int> blocks{0};
  /** Answer to ORTX-GET, set before start(). */
  QByteArray settings;
  /** The answer to ORTX-GET breaks off, set before start(). */
  bool settingsFail = false;
  /** Answer to ORTX-DEFAULTS, set before start(). Empty: firmware without it, no answer. */
  QByteArray defaults;
  /** Answer to ORTX-SETTINGS, set before start(). Empty: firmware without it, no answer. */
  QByteArray descriptions;
  /** M17 messages by their number, all received ones. Only with the lock. */
  QMap<quint32, QByteArray> sms;
  QMutex smsLock;
  /** The firmware deletes messages, set before start(). */
  bool smsDelete = false;
  /** Arguments of ORTX-SET, read after stopping the radio. */
  QList<QByteArray> written;

protected:
  int get(int timeout=100) {
    struct pollfd p = { _master, POLLIN, 0 };
    char c;
    if ((1 != ::poll(&p, 1, timeout)) || (1 != ::read(_master, &c, 1)))
      return -1;
    return uint8_t(c);
  }
  void put(const QByteArray &data) {
    for (qint64 n=0; (n<data.size()) && (! stop); ) {
      ssize_t ret = ::write(_master, data.constData()+n, data.size()-n);
      if (ret > 0)
        n += ret;
    }
  }
  void run() override {
    QByteArray line;
    while (! stop) {
      int c = get();
      if ('\n' == c) {
        line = line.trimmed();
        if ("ORTX?" == line)
          put(QByteArray("OpenRTX MD-UV3x0 test ORTXSEG1 WL RTXC FULL")
              + (defaults.isEmpty() ? "" : " DEF") + (descriptions.isEmpty() ? "" : " TABLE") + " SMS" + (smsDelete ? " SMSDEL" : "")
              + (settingsFail ? " SET" : "") + "\r\n");
        else if (line.startsWith("ORTX-SMS "))
          put(smsAnswer(line.mid(9)) + "\r\n");
        else if (("ORTX-DEFAULTS" == line) && (! defaults.isEmpty()))
          put(defaults + "END\r\n");
        else if (("ORTX-SETTINGS" == line) && (! descriptions.isEmpty()))
          put(descriptions + "END\r\n");
        else if ("ORTX-GET" == line)
          put(settings + (settingsFail ? "" : "END\r\n"));
        else if (line.startsWith("ORTX-SET ")) {
          written.append(line.mid(9));
          put("OK\r\n");
        }
        else if (line.startsWith("ORTX-READ")) {
          put("OK READ\r\n");
          send();
        }
        line.clear();
      } else if (0 <= c)
        line.append(char(c));
    }
  }
  QByteArray smsAnswer(const QByteArray &cmd) {
    QMutexLocker lock(&smsLock);
    const QList<QByteArray> t = cmd.split(' ');
    if ("list" == t.first()) {
      QByteArray reply = "OK list " + QByteArray::number(sms.size()) + " 0";
      for (auto it=sms.end(); it!=sms.begin(); )
        reply += " " + QByteArray::number((--it).key());
      return reply;
    }
    if ("state" == t.first())
      return "OK state idle";
    const quint32 seq = (t.size() > 1) ? t.at(1).toUInt() : 0;
    if (("delete" == t.first()) && (! smsDelete))
      return "ERR SYNTAX";
    if (! sms.contains(seq))
      return "ERR NOTFOUND";
    if ("info" == t.first())
      return "OK info " + t.at(1) + " rx received read DL1ABC DB2OE - - "
          + QByteArray::number(sms[seq].size()) + " 0";
    if ("read" == t.first())
      return "OK read " + t.at(1) + " " + t.at(2) + " " + sms[seq].mid(t.at(2).toInt()).toHex();
    if ("delete" == t.first()) {
      sms.remove(seq);
      return "OK delete " + t.at(1);
    }
    return "ERR SYNTAX";
  }
  void send() {
    while ((! stop) && ('C' != get())) { }
    const QByteArray data(1024, char(0xff));
    uint16_t crc = OpenRTXXModemInterface::crc16(data.constData(), data.size());
    for (uint8_t seq=1; ! stop; seq++) {
      QByteArray packet;
      packet.append(char(0x02)).append(char(seq)).append(char(~seq)).append(data)
          .append(char(crc >> 8)).append(char(crc & 0xff));
      put(packet);
      int c = -1;
      while ((! stop) && (0x06 != c) && (0x18 != c))
        c = get();
      if (0x18 == c) {
        cancelled = true;
        return;
      }
      blocks++;
      QThread::usleep(200);
    }
  }
  int _master = -1, _slave = -1;
};
#endif

void
DialogTest::testBackupCancel_data() {
  rejectRows();
}

void
DialogTest::testBackupCancel() {
#if defined(Q_OS_LINUX)
  QFETCH(How, how);
  QTemporaryDir backups;
  QSettings().setValue(OpenRTXUV390::backupDirectoryKey(), backups.path());
  FakeRadio fake;
  QVERIFY(! fake.port.isEmpty());
  fake.start();

  ErrorStack err;
  OpenRTXUV390 radio(new OpenRTXXModemInterface(fake.port, err));
  radio.setFullBackup(true);
  QSignalSpy error(&radio, &Radio::downloadError), finished(&radio, &Radio::downloadFinished);
  TransferFlags flags; flags.setBlocking(false);
  QVERIFY2(radio.startDownload(flags, err), qPrintable(err.format()));
  RadioTransferDialog dialog("Full device backup", &radio, true);
  dialog.show();
  QTRY_VERIFY_WITH_TIMEOUT(fake.blocks > 20, 10000);

  leave(&dialog, how);
  // Stays until the radio has stopped, the application closes it then.
  QVERIFY(dialog.isVisible());
  QVERIFY(radio.downloadCancelled());
  QTRY_COMPARE_WITH_TIMEOUT(error.count(), 1, 10000);
  QVERIFY(fake.cancelled);
  QCOMPARE(finished.count(), 0);
  QVERIFY(QDir(backups.path()).entryList(QDir::Files).isEmpty());
  QVERIFY(radio.wait(1000));
#else
  QSKIP("Needs a pseudo terminal.");
#endif
}

void
DialogTest::testWriteNotCancellable() {
  OpenRTXUV390 radio;
  // finish() deletes the dialog.
  QPointer<RadioTransferDialog> window = new RadioTransferDialog("Write codeplug", &radio, false);
  RadioTransferDialog &dialog = *window;
  dialog.show();
  QVERIFY(nullptr == dialog.findChild<QPushButton *>());
  leave(&dialog, How::Escape);
  leave(&dialog, How::Close);
  QVERIFY(dialog.isVisible());
  QVERIFY(! radio.downloadCancelled());
  dialog.finish();
  QVERIFY(! dialog.isVisible());
}

void
DialogTest::testSquelchEdit_data() {
  QTest::addColumn<int>("value");   // -1: default
  QTest::newRow("default") << -1;
  QTest::newRow("off") << 0;
  QTest::newRow("1") << 1;
  QTest::newRow("7") << 7;
}

void
DialogTest::testSquelchEdit() {
  QFETCH(int, value);
  FMChannel channel;
  if (0 == value)
    channel.disableSquelch();
  else if (0 < value)
    channel.setSquelch(Level::fromValue(value));
  ChannelSquelchEdit edit(Level::fromValue(1));
  edit.setChannel(&channel);
  edit.accept();
  QCOMPARE(channel.defaultSquelch(), 0 > value);
  QCOMPARE(channel.squelchDisabled(), 0 == value);
  if (0 < value)
    QCOMPARE(channel.squelch().value(), unsigned(value));
}

void
DialogTest::testFrequencyTrim() {
  const double step = FrequencyTrimDialog::ppbPerStep("MD-UV3x0");
  QCOMPARE(FrequencyTrimDialog::ppbPerStep("MD-3x0"), 31.65);
  // 890 Hz too low at 435 MHz: 21 steps up, and on top of a stored value
  QCOMPARE(FrequencyTrimDialog::newTrim(0, 435e6, 434999110, step), 21);
  QCOMPARE(FrequencyTrimDialog::newTrim(5, 435e6, 434999110, step), 26);
  QCOMPARE(FrequencyTrimDialog::newTrim(0, 435e6, 435000890, step), -21);
  // The same error in Hz is three times as many ppm on 2 m
  QCOMPARE(FrequencyTrimDialog::newTrim(0, 145e6, 144999860, step), 10);
  QCOMPARE(FrequencyTrimDialog::newTrim(7, 435e6, 435e6, step), 7);
  // Never beyond the range of the firmware
  QCOMPARE(FrequencyTrimDialog::newTrim(0, 435e6, 434e6, step), 383);
  QCOMPARE(FrequencyTrimDialog::newTrim(0, 435e6, 436e6, step), -383);
}

void
DialogTest::testFrequencyTrimDialog_data() {
  rejectRows();
}

void
DialogTest::testFrequencyTrimDialog() {
  QFETCH(How, how);
  FrequencyTrimDialog dialog("Radio", 5, 96.6);
  dialog.show();
  QPushButton *write = nullptr;
  foreach (QPushButton *b, dialog.findChildren<QPushButton *>())
    if ("Write to Radio" == b->text().remove('&'))
      write = b;
  QVERIFY(write);
  auto nominal = dialog.findChild<QDoubleSpinBox *>("nominal");
  auto measured = dialog.findChild<QDoubleSpinBox *>("measured");
  auto reset = dialog.findChild<QPushButton *>("reset");

  // Everything fits, also with the note about RX trims
  dialog.setRxTrim(0, 250);
  QVERIFY(dialog.height() >= dialog.layout()->totalHeightForWidth(dialog.width()));

  // Starts with the stored value: nothing to write
  QCOMPARE(dialog.trim(), 5);
  QVERIFY(! write->isEnabled());
  measured->setValue(434.999110);
  QCOMPARE(dialog.trim(), 26);
  QVERIFY(write->isEnabled());
  // Enter ends the input, but does not write
  QSignalSpy accepted(&dialog, &QDialog::accepted);
  QTest::keyClick(measured, Qt::Key_Return);
  QCOMPARE(accepted.count(), 0);
  QVERIFY(dialog.isVisible());
  // Decimal point and comma, whatever the locale is
  foreach (const QString &text, QStringList({"434.999110", "434,999110"})) {
    measured->selectAll();
    QTest::keyClicks(measured, text);
    QCOMPARE(measured->value(), 434.999110);
    QCOMPARE(dialog.trim(), 26);
  }
  // Another frequency drops the old measurement
  nominal->setValue(145);
  QCOMPARE(dialog.trim(), 5);
  QVERIFY(! write->isEnabled());
  reset->click();
  QCOMPARE(dialog.trim(), 0);
  QVERIFY(write->isEnabled());

  leave(&dialog, how);
  QCOMPARE(accepted.count(), 0);
  dialog.show();
  write->click();
  QCOMPARE(accepted.count(), 1);
}

void
DialogTest::testFrequencyTrimRadio() {
#if defined(Q_OS_LINUX)
  FakeRadio fake;
  QVERIFY(! fake.port.isEmpty());
  fake.settings = "brightness=80\r\nref_trim=-3\r\nrx_trim_vhf=0\r\nrx_trim_uhf=250\r\n";
  fake.start();
  USBSerial::Descriptor port(0x0483, 0x5740, fake.port);

  // Polls for the dialog, which opens after the settings were read
  auto operate = [](std::function<void(FrequencyTrimDialog *)> action) {
    auto timer = new QTimer(qApp);
    QObject::connect(timer, &QTimer::timeout, [timer, action]() {
      auto dialog = qobject_cast<FrequencyTrimDialog *>(QApplication::activeModalWidget());
      if (! dialog)
        return;
      timer->stop(); timer->deleteLater();
      action(dialog);
    });
    timer->start(50);
  };

  int shown = 0;
  operate([&shown](FrequencyTrimDialog *dialog) {
    shown = dialog->trim();
    QVERIFY(dialog->findChild<QLabel *>("rxTrim")->isVisible());
    dialog->findChild<QDoubleSpinBox *>("measured")->setValue(434.999110);
    leave(dialog, How::Cancel);
  });
  QVERIFY(FrequencyTrimDialog::run(port, "MD-UV3x0", nullptr).isEmpty());
  QCOMPARE(shown, -3);

  operate([](FrequencyTrimDialog *dialog) {
    dialog->findChild<QDoubleSpinBox *>("measured")->setValue(434.999110);
    foreach (QPushButton *b, dialog->findChildren<QPushButton *>())
      if ("Write to Radio" == b->text().remove('&'))
        b->click();
  });
  QVERIFY(! FrequencyTrimDialog::run(port, "MD-UV3x0", nullptr).isEmpty());
  fake.stop = true;
  QVERIFY(fake.wait(2000));
  QCOMPARE(fake.written, QList<QByteArray>({"ref_trim=18"}));
#else
  QSKIP("Needs a pseudo terminal.");
#endif
}

void
DialogTest::testReadDefaults() {
#if defined(Q_OS_LINUX)
  foreach (QByteArray reported, QList<QByteArray>({"", "fm_mic_att_nfm=9\r\nm17_mic_db=30\r\n"})) {
    FakeRadio fake;
    QVERIFY(! fake.port.isEmpty());
    fake.settings = "fm_mic_att_nfm=4\r\nm17_mic_db=0\r\n";
    fake.defaults = reported;
    fake.start();
    ErrorStack err;
    OpenRTXXModemInterface dev(USBSerial::Descriptor(0x0483, 0x5740, fake.port), err);
    QMap<QString, QString> settings, defaults;
    QVERIFY(dev.readSettings(settings, err));
    QCOMPARE(settings.value("fm_mic_att_nfm"), QString("4"));
    QVERIFY(dev.readDefaults(defaults, err));
    if (reported.isEmpty())
      QVERIFY(defaults.isEmpty());
    else
      QCOMPARE(defaults, (QMap<QString, QString>{{"fm_mic_att_nfm", "9"}, {"m17_mic_db", "30"}}));
    dev.close();
  }
#else
  QSKIP("Needs a pseudo terminal.");
#endif
}

void
DialogTest::testMicrophoneDefaults() {
  DeviceSettingsView view;
  // Number of boxes that have this item
  auto count = [&view](const QString &text) {
    int n = 0;
    foreach (QComboBox *box, view.findChildren<QComboBox *>())
      n += (0 <= box->findText(text)) ? 1 : 0;
    return n;
  };
  auto shown = [&view](const QString &text) {
    foreach (QComboBox *box, view.findChildren<QComboBox *>())
      if (text == box->currentText())
        return true;
    return false;
  };
  QPushButton *reset = nullptr;
  foreach (QPushButton *b, view.findChildren<QPushButton *>())
    if ("Set to Defaults" == b->text())
      reset = b;
  QVERIFY(reset);

  // Older firmware does not report its defaults: nothing is claimed about them.
  QMap<QString, QString> radio = {{"fm_mic_att_nfm", "4"}, {"fm_mic_att_fm", "6"},
                                  {"fm_compressor", "1"}, {"m17_mic_db", "30"},
                                  {"m17_mic_filter", "1"}, {"m17_rx_level", "3"}};
  view.setValues(radio);
  QCOMPARE(view.values().value("m17_mic_db"), QString("30"));
  QVERIFY(count("Default") > 0);
  QVERIFY(shown("30 dB"));
  QVERIFY(shown("-4 dB"));
  QVERIFY(reset->isHidden());

  QMap<QString, QString> defaults = {{"fm_mic_att_nfm", "9"}, {"fm_mic_att_fm", "6"},
                                     {"fm_compressor", "0"}, {"m17_mic_db", "30"},
                                     {"m17_mic_filter", "0"}, {"m17_rx_level", "0"}};
  view.setDefaults(defaults);
  view.setValues(radio);
  QVERIFY(! reset->isHidden());
  // The gains are relative to the default, no gain in absolute values is left.
  QCOMPARE(count("30 dB"), 0);
  QVERIFY(shown("+5 dB"));
  // 30 dB set by hand is the default as well
  QCOMPARE(view.values().value("m17_mic_db"), QString("0"));
  QCOMPARE(view.values().value("fm_mic_att_nfm"), QString("4"));

  reset->click();
  auto v = view.values();
  QCOMPARE(v.value("fm_mic_att_nfm"), QString("9"));
  QCOMPARE(v.value("fm_mic_att_fm"), QString("6"));
  QCOMPARE(v.value("fm_compressor"), QString("0"));
  QCOMPARE(v.value("m17_mic_db"), QString("0"));
  QCOMPARE(v.value("m17_mic_filter"), QString("0"));
  QCOMPARE(v.value("m17_rx_level"), QString("3"));   // not in the Microphone card

  // Out of the range of 6 dB: shown and kept.
  radio["m17_mic_db"] = "20";
  radio["fm_mic_att_nfm"] = "15";
  defaults["fm_mic_att_nfm"] = "4";
  view.setDefaults(defaults);
  view.setValues(radio);
  QVERIFY(shown("-10 dB"));
  QVERIFY(shown("-11 dB"));
  QCOMPARE(view.values().value("m17_mic_db"), QString("20"));
  QCOMPARE(view.values().value("fm_mic_att_nfm"), QString("15"));

  // Firmware with other defaults: the zero moves, chosen values stay.
  defaults["m17_mic_db"] = "24";
  view.setDefaults(defaults);
  QCOMPARE(view.values().value("m17_mic_db"), QString("20"));
  QVERIFY(shown("-4 dB"));

  // Changes are listed as the page shows them.
  QCOMPARE(view.changeText("fm_mic_att_nfm", "4", "2"),
           QString::fromUtf8("Gain NFM (fm_mic_att_nfm): 0 dB \u2192 +2 dB"));
  QCOMPARE(view.changeText("m17_mic_db", "0", "20"),
           QString::fromUtf8("Gain M17 (m17_mic_db): 0 dB \u2192 -4 dB"));
  QCOMPARE(view.changeText("fm_preemph", "1", "2"),
           QString::fromUtf8("Pre-emph (fm_preemph): single \u2192 OFF"));
  QCOMPARE(view.changeText("callsign", "", "N0CALL"),
           QString::fromUtf8("callsign: (empty) \u2192 N0CALL"));

  // A radio that cannot use the lowest attenuations: not offered, a stored one shows the lowest.
  QVERIFY(count("+4 dB") > 1);
  defaults["fm_mic_att_nfm_min"] = "3";
  radio["fm_mic_att_nfm"] = "0";
  view.setDefaults(defaults);
  view.setValues(radio);
  QCOMPARE(view.values().value("fm_mic_att_nfm"), QString("3"));
  QVERIFY(shown("+1 dB"));

  // A radio with gains above 0 dB: negative attenuations, 6 dB above the default.
  defaults["fm_mic_att_nfm"] = "1";
  defaults["fm_mic_att_nfm_min"] = "-5";
  radio["fm_mic_att_nfm"] = "-5";
  view.setDefaults(defaults);
  view.setValues(radio);
  QCOMPARE(view.values().value("fm_mic_att_nfm"), QString("-5"));
  QVERIFY(shown("+6 dB"));
}

void
DialogTest::testPreEmphasis() {
  DeviceSettingsView view;
  bool found = false;
  foreach (QComboBox *box, view.findChildren<QComboBox *>()) {
    if (0 > box->findText("single"))
      continue;
    found = true;
    QCOMPARE(box->findText("double"), -1);
  }
  QVERIFY(found);

  view.setValues({{"fm_preemph", "2"}});
  QCOMPARE(view.values().value("fm_preemph"), QString("2"));
  // "double" of an older profile or firmware
  view.setValues({{"fm_preemph", "0"}});
  QCOMPARE(view.values().value("fm_preemph"), QString("1"));
  // Still stored in the radio: that is no change to write
  QVERIFY(DeviceSettingsView::changedValues(
            view.values(), view.normalized({{"fm_preemph", "0"}})).isEmpty());
}

void
DialogTest::testBatteryAndDtmf() {
  DeviceSettingsView view;
  auto battery = [&view]() {
    foreach (QComboBox *box, view.findChildren<QComboBox *>())
      if (0 <= box->findText("Percent"))
        return box;
    return (QComboBox *) nullptr;
  };
  QVERIFY(battery());

  // Older firmware: neither shown nor sent
  QMap<QString, QString> radio = {{"battery_icon", "1"}, {"ctcss_tail", "1"}};
  view.setValues(radio);
  QCOMPARE(battery()->count(), 2);
  QCOMPARE(battery()->currentText(), QString("Icon"));
  QVERIFY(! view.values().contains("battery_num"));
  QVERIFY(! view.values().contains("dtmf1"));

  radio["battery_num"] = "1";
  radio["dtmf1"] = "12AC*#"; radio["dtmf2"] = ""; radio["dtmf3"] = ""; radio["dtmf4"] = "";
  view.setValues(radio);
  QCOMPARE(battery()->currentText(), QString("Icon + No."));
  QCOMPARE(view.values().value("dtmf1"), QString("12AC*#"));
  QMap<QString, QString> changes = DeviceSettingsView::changedValues(view.values(), radio);
  QVERIFY2(changes.isEmpty(), qPrintable(changes.keys().join(' ')));

  battery()->setCurrentIndex(battery()->findText("Percent"));
  QCOMPARE(view.values().value("battery_icon"), QString("0"));
  QCOMPARE(view.values().value("battery_num"), QString("0"));
  battery()->setCurrentIndex(battery()->findText("Icon"));
  QCOMPARE(view.values().value("battery_icon"), QString("1"));
  QCOMPARE(view.values().value("battery_num"), QString("0"));
  QCOMPARE(view.changeText("dtmf1", "12", "34"),
           QString::fromUtf8("DTMF Mem 1 (dtmf1): 12 \u2192 34"));

  view.setValues({{"battery_icon", "1"}});
  QCOMPARE(battery()->count(), 2);
  QVERIFY(! view.values().contains("dtmf1"));

#if defined(Q_OS_LINUX)
  // No capital C to the radio: it would start a transfer in its backup menu.
  FakeRadio fake;
  QVERIFY(! fake.port.isEmpty());
  fake.start();
  ErrorStack err;
  OpenRTXXModemInterface dev(USBSerial::Descriptor(0x0483, 0x5740, fake.port), err);
  QVERIFY(dev.writeSetting("dtmf1", "12AC*#", err));
  QVERIFY(dev.writeSetting("callsign", "DL0ABC", err));
  dev.close();
  fake.stop = true;
  QVERIFY(fake.wait(2000));
  QCOMPARE(fake.written, QList<QByteArray>({"dtmf1=12ac*#", "callsign=dl0abc"}));
#endif
}

void
DialogTest::testAllSettingsInAnyMode() {
  // The radio reports all settings in both modes, and the page sends every one of them: none may
  // depend on the mode or on another setting.
  const QMap<QString, QString> radio = {
    {"callsign", "N0CALL"}, {"locator", "JO31"}, {"timezone", "2"}, {"brightness", "80"},
    {"standby", "10"}, {"timer", "3"}, {"battery_icon", "1"}, {"battery_num", "1"}, {"step", "2"},
    {"auto_shift", "1"}, {"tx_timeout", "4"}, {"m17_mic_filter", "1"}, {"m17_send_loc", "1"},
    {"m17_can_rx", "1"}, {"voice", "1"}, {"phonetic", "1"}, {"macro_latch", "1"}, {"gps", "1"},
    {"gps_time", "1"}, {"meta_text", "Test"}, {"standby_led", "1"}, {"fm_mic_att_nfm", "4"},
    {"fm_mic_att_fm", "4"}, {"m17_mic_db", "33"}, {"m17_tx_bass", "4"}, {"m17_tx_treble", "4"},
    {"fm_preemph", "2"}, {"fm_compressor", "0"}, {"fm_comp_point", "4"}, {"fm_mic_agc", "0"},
    {"fm_agc_level", "4"}, {"m17_rx_level", "4"}, {"m17_rx_bass", "4"}, {"m17_rx_treble", "4"},
    {"fm_deemph", "1"}, {"ctcss_tail", "1"}, {"m17_dc", "4"}, {"ctcss_hold", "100"},
    {"rx_trim_vhf", "50"}, {"rx_trim_uhf", "50"}, {"m17_chip", "1"}, {"m17_chip_mic", "1"},
    {"m17_tx_eq", "1"}, {"m17_refl_once", "1"}, {"dtmf1", "1"}, {"dtmf2", "2"}, {"dtmf3", "3"},
    {"dtmf4", "4"} };
  DeviceSettingsView view;
  view.setValues(radio);
  const QMap<QString, QString> page = view.values();
  foreach (QString key, DeviceSettingsView::shownKeys()) {
    if ("m17_mic_gain" == key)   // firmware before m17_mic_db
      continue;
    QVERIFY2(radio.contains(key), qPrintable(key));
    QCOMPARE(page.value(key), radio.value(key));
    QMap<QString, QString> other = radio;
    other[key] = "x";
    QCOMPARE(DeviceSettingsView::changedValues(page, other).keys(), QStringList({key}));
  }
}

void
DialogTest::testMoreSettings() {
  DeviceSettingsView view;
  view.setDescriptions({{"brightness", "int,all,5,100,Brightness"},
                        {"ref_trim", "int,all,-383,383,Frequency Trim"},
                        {"contrast", "int,all,0,255,Contrast"}, {"new_bool", "bool,fm,0,1,New One"},
                        {"new_text", "text,m17,0,8,New Text"}, {"new_kind", "list,all,0,1,Unknown"}});
  const QMap<QString, QString> radio = {{"brightness", "50"}, {"ref_trim", "3"}, {"contrast", "40"},
                                        {"new_bool", "1"}, {"new_text", "abc"}, {"new_kind", "1"}};
  view.setValues(radio);
  QVERIFY(! view.findChild<QWidget *>("brightness"));
  QVERIFY(! view.findChild<QWidget *>("ref_trim"));
  QVERIFY(! view.findChild<QWidget *>("new_kind"));
  auto contrast = view.findChild<QSpinBox *>("contrast");
  auto flag = view.findChild<QCheckBox *>("new_bool");
  auto text = view.findChild<QLineEdit *>("new_text");
  QVERIFY(contrast && flag && text);
  QCOMPARE(contrast->value(), 40);
  QCOMPARE(contrast->maximum(), 255);
  QVERIFY(flag->isChecked());
  QCOMPARE(text->text(), QString("abc"));
  const QStringList more = {"contrast", "new_bool", "new_text"};
  QVERIFY(DeviceSettingsView::changedValues(view.values(), radio, more).isEmpty());

  contrast->setValue(41);
  flag->setChecked(false);
  QCOMPARE(DeviceSettingsView::changedValues(view.values(), radio, more),
           (QMap<QString, QString>{{"contrast", "41"}, {"new_bool", "0"}}));
  QCOMPARE(view.changeText("contrast", "40", "41"),
           QString::fromUtf8("Contrast (contrast): 40 \u2192 41"));

  // Another radio without them
  view.setDescriptions({});
  view.setValues({{"brightness", "50"}});
  QVERIFY(! view.findChild<QSpinBox *>("contrast"));
}

void
DialogTest::testReadDescriptions() {
#if defined(Q_OS_LINUX)
  foreach (QByteArray reported, QList<QByteArray>({"", "contrast=int,all,0,255,Contrast\r\n"})) {
    FakeRadio fake;
    QVERIFY(! fake.port.isEmpty());
    fake.descriptions = reported;
    fake.start();
    ErrorStack err;
    OpenRTXXModemInterface dev(USBSerial::Descriptor(0x0483, 0x5740, fake.port), err);
    QMap<QString, QString> descriptions;
    QVERIFY(dev.readDescriptions(descriptions, err));
    QCOMPARE(descriptions.value("contrast"),
             reported.isEmpty() ? QString() : QString("int,all,0,255,Contrast"));
    dev.close();
  }
#else
  QSKIP("Needs a pseudo terminal.");
#endif
}

void
DialogTest::testReadWithCodeplug_data() {
  QTest::addColumn<bool>("fail");
  QTest::addColumn<bool>("full");
  QTest::newRow("settings") << false << false;
  QTest::newRow("no settings") << true << false;
  QTest::newRow("full backup") << false << true;
}

void
DialogTest::testReadWithCodeplug() {
#if defined(Q_OS_LINUX)
  // Read in the tool bar reads the device settings too. Without them the codeplug is still read.
  QFETCH(bool, fail);
  QFETCH(bool, full);
  QTemporaryDir backups;
  QSettings().setValue(OpenRTXUV390::backupDirectoryKey(), backups.path());
  FakeRadio fake;
  QVERIFY(! fake.port.isEmpty());
  fake.settings = "battery_icon=1\r\nbattery_num=1\r\ndtmf1=12AC*#\r\n";
  fake.defaults = "ctcss_hold=200\r\n";
  fake.descriptions = "contrast=int,all,0,255,Contrast\r\n";
  fake.settingsFail = fail;
  fake.start();

  ErrorStack err;
  OpenRTXUV390 radio(new OpenRTXXModemInterface(fake.port, err));
  radio.setFullBackup(full);
  QSignalSpy error(&radio, &Radio::downloadError), finished(&radio, &Radio::downloadFinished);
  TransferFlags flags; flags.setBlocking(false);
  QVERIFY2(radio.startDownload(flags, err), qPrintable(err.format()));
  QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 60000);
  QCOMPARE(error.count(), 0);

  const OpenRTXUV390::DeviceSettings &read = radio.deviceSettings();
  QCOMPARE(read.values.isEmpty(), fail || full);
  QCOMPARE(read.error.isEmpty(), ! fail);
  if (! read.values.isEmpty()) {
    QCOMPARE(read.values.value("dtmf1"), QString("12AC*#"));
    QCOMPARE(read.defaults.value("ctcss_hold"), QString("200"));
    QVERIFY(read.descriptions.contains("contrast"));
    DeviceSettingsView view;
    view.showRadioSettings(read.values, read.defaults, read.descriptions);
    QCOMPARE(view.values().value("battery_num"), QString("1"));
    QCOMPARE(view.values().value("dtmf1"), QString("12AC*#"));
    QVERIFY(! view.isEdited());
  }
  QVERIFY(radio.wait(1000));
#else
  QSKIP("Needs a pseudo terminal.");
#endif
}

void
DialogTest::testSettingsEdited() {
  DeviceSettingsView view;
  QVERIFY(! view.isEdited());
  const QMap<QString, QString> radio = {{"callsign", "N0CALL"}, {"battery_icon", "1"},
                                        {"battery_num", "1"}, {"dtmf1", "1"}};
  view.showRadioSettings(radio, {}, {});
  QVERIFY(! view.isEdited());
  // As after loading a profile or a change by hand: not on the radio yet
  QMap<QString, QString> other = radio;
  other["dtmf1"] = "2";
  view.setValues(other);
  QVERIFY(view.isEdited());
  view.showRadioSettings(other, {}, {});
  QVERIFY(! view.isEdited());
  // Kept for the next start
  QVERIFY(! DeviceSettingsView().isEdited());
}

void
DialogTest::testFirmwareSelection() {
  FirmwareDialog dialog;
  auto library = dialog.findChild<FirmwareLibrary *>();
  auto list = dialog.findChild<QTreeWidget *>();
  QVERIFY(library && list);
  QCOMPARE(library->entries().size(), 0);
  library->add("first", "first", FirmwareLibrary::Kind::Imported, "test");
  library->add("second", "second", FirmwareLibrary::Kind::Imported, "test");
  auto selected = [list]() {
    auto items = list->selectedItems();
    return items.isEmpty() ? QString() : items.first()->text(0);
  };
  QCOMPARE(selected(), QString());

  list->setCurrentItem(list->topLevelItem(1));
  QCOMPARE(selected(), QString("first"));
  // The backup before an update: a new entry at the top, also a copy of the selected image
  library->add("backup", "backup", FirmwareLibrary::Kind::Backup, "test");
  QCOMPARE(selected(), QString("first"));
  library->add("first", "copy", FirmwareLibrary::Kind::Backup, "test");
  QCOMPARE(selected(), QString("first"));

  // "Mark as Working" marks the image that was written
  foreach (QPushButton *b, dialog.findChildren<QPushButton *>())
    if ("Mark as Working" == b->text())
      b->click();
  foreach (const FirmwareLibrary::Entry &e, library->entries())
    QCOMPARE(e.lastGood, "first" == e.name);
  QCOMPARE(selected(), QString("first"));

  // Another image removed, then the selected one: no other image takes its place.
  library->remove(0);
  QCOMPARE(selected(), QString("first"));
  library->remove(library->entries().size() - 1);
  QCOMPARE(selected(), QString());
}

void
DialogTest::testDeleteMessages() {
#if defined(Q_OS_LINUX)
  QFile::remove(M17ChatView::historyFile());
  FakeRadio fake;
  QVERIFY(! fake.port.isEmpty());
  fake.smsDelete = true;
  fake.sms = {{3, "one"}, {4, "two"}, {5, "three"}, {6, "four"}};
  fake.start();
  auto left = [&fake]() { QMutexLocker lock(&fake.smsLock); return fake.sms.keys(); };

  // The number may mean another message by now: nothing is deleted then
  {
    OpenRTXSms::Info info;
    info.sequence = 4; info.sender = "DL1ABC"; info.recipient = "DB2OE"; info.length = 3;
    info.text = "six";
    OpenRTXChatLink::Removed res = OpenRTXChatLink::remove(fake.port, {info});
    QVERIFY(res.gone.isEmpty());
    QVERIFY(! res.error.isEmpty());
    QCOMPARE(left().size(), 4);
    info.text = "two";
    res = OpenRTXChatLink::remove(fake.port, {info});
    QCOMPARE(res.gone, QList<quint32>({4}));
    QVERIFY(res.error.isEmpty());
    res = OpenRTXChatLink::remove(fake.port, {info});   // gone already
    QCOMPARE(res.gone, QList<quint32>({4}));
    QCOMPARE(left(), QList<quint32>({3, 5, 6}));

    // The radio has loaded its list again meanwhile: the same messages have new numbers. A second
    // one with the same text stays.
    { QMutexLocker lock(&fake.smsLock); fake.sms = {{13, "one"}, {14, "two"}, {15, "two"}}; }
    res = OpenRTXChatLink::remove(fake.port, {info});
    QCOMPARE(res.gone, QList<quint32>({4}));
    QVERIFY(res.error.isEmpty());
    QCOMPARE(left().size(), 2);
    QVERIFY(left().contains(13));
    { QMutexLocker lock(&fake.smsLock); fake.sms = {{3, "one"}, {5, "three"}, {6, "four"}}; }
  }

  M17ChatView view(nullptr);
  auto messages = view.findChild<QListWidget *>("messages");
  auto conversations = view.findChild<QListWidget *>("conversations");
  QVERIFY(messages && conversations);
  auto choose = [&view](const QString &action, How how, bool radio, bool *enabled=nullptr) {
    QTimer::singleShot(50, qApp, [=]() {
      auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
      QVERIFY(box);
      auto also = box->findChild<QCheckBox *>("alsoOnRadio");
      QVERIFY(also);
      if (enabled)
        *enabled = also->isEnabled();
      if (also->isEnabled())
        also->setChecked(radio);
      leave(box, how);
    });
    for (QAction *a: view.findChildren<QAction *>())
      if (action == a->text())
        return a->trigger();
    QFAIL("No such action");
  };
  const QString ident = "OpenRTX MD-UV3x0 test ORTXSEG1 SMS";
  view.setRadio(fake.port, ident + " SMSDEL");
  QTRY_COMPARE_WITH_TIMEOUT(messages->count(), 4, 10000);   // the day and three messages

  choose("All Messages...", How::Cancel, true);
  choose("All Messages...", How::Close, true);
  choose("All Messages...", How::Escape, true);
  QTest::qWait(300);
  QCOMPARE(messages->count(), 4);
  QCOMPARE(left().size(), 3);

  // Here only: the radio keeps them, and they do not come back
  choose("This Conversation...", How::Accept, false);
  QTRY_COMPARE_WITH_TIMEOUT(messages->count(), 0, 5000);
  QCOMPARE(left().size(), 3);

  // All, also those deleted here before; one the list did not have yet stays
  bool enabled = false;
  { QMutexLocker lock(&fake.smsLock); fake.sms.insert(9, "late"); }
  choose("All Messages...", How::Accept, true, &enabled);
  QVERIFY(enabled);
  QTRY_COMPARE_WITH_TIMEOUT(left(), QList<quint32>({9}), 10000);
  QTRY_COMPARE_WITH_TIMEOUT(conversations->item(0)->text(), QString("DL1ABC"), 20000);

  // Older firmware: here only
  view.setRadio(fake.port, ident);
  choose("All Messages...", How::Accept, true, &enabled);
  QVERIFY(! enabled);
  QTest::qWait(300);
  QCOMPARE(left(), QList<quint32>({9}));
  QVERIFY(conversations->item(0)->text() != "DL1ABC");
#else
  QSKIP("Needs a pseudo terminal.");
#endif
}

int
main(int argc, char *argv[]) {
  // Never touch the settings and the firmware library of the user running the tests.
  QTemporaryDir home;
  qputenv("XDG_CONFIG_HOME", home.path().toUtf8());
  qputenv("XDG_DATA_HOME", home.path().toUtf8());
  if (! qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  DialogTest test;
  return QTest::qExec(&test, argc, argv);
}
