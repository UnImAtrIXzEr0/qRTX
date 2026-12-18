#ifndef LIVEVALUESDIALOG_HH
#define LIVEVALUESDIALOG_HH

#include <QDialog>
#include <QTimer>
#include <QFile>
#include <QMap>
#include <QSet>
#include <QDateTime>
#include <QElapsedTimer>

class OpenRTXXModemInterface;
class QComboBox;
class QPushButton;
class QCheckBox;
class QLabel;
class QTableWidget;

/** Shows the live values of a radio running OpenRTX ("ORTX-STAT": RSSI, mode, battery,
 * temperature, M17 receive quality, ...) and can log them to a CSV file, e.g. for a battery
 * discharge curve.
 *
 * The serial port stays open while values are read, so no other function can use the radio
 * meanwhile. The dialog is modal for that reason and closes the port on Stop and when it is
 * closed. The radio waits for each reply to be read, so it is asked at most twice per second.
 *
 * If the radio stops answering (cable pulled, USB reset by RF while transmitting, radio switched
 * off), the port is closed and the radio is searched again at every interval, also under a new
 * port name. Each missed reading is logged as a row with the time and empty values, so the gap
 * shows in the log. Reading only ends on Stop. */
class LiveValuesDialog: public QDialog
{
  Q_OBJECT

public:
  explicit LiveValuesDialog(QWidget *parent=nullptr);
  ~LiveValuesDialog();

  /** Default folder of the logs: Documents/qRTX/Logs. */
  static QString defaultLogFolder();

public slots:
  void done(int r) override;

protected slots:
  void toggle();
  void poll();
  void chooseLogFile();

protected:
  bool start();
  /** Finds and opens the radio. Returns nullptr and sets @c error if it fails. */
  static OpenRTXXModemInterface *connectRadio(QString &error, bool &tooOld,
                                              const QSet<QString> &skip,
                                              QString *portName=nullptr);
  /** Closes the port after a missed reading and logs the gap. */
  void lost(const QDateTime &now);
  void stop(const QString &reason=QString());
  void updateLogLabel();

protected:
  OpenRTXXModemInterface *_dev = nullptr;
  QTimer _timer;
  QComboBox *_interval;
  QPushButton *_startStop;
  QCheckBox *_log;
  QLabel *_logLabel;
  QPushButton *_chooseLog;
  QLabel *_status;
  QTableWidget *_table;
  QMap<QString, int> _rows;
  QString _logPath;
  QFile _logFile;
  bool _running = false;
  int _readings = 0;
  int _dropouts = 0;
  QDateTime _lostSince;
  /** Renews the TX block of the radio (heartbeat, independent of the interval). */
  QTimer _holdTimer;
  /** Time since the last reconnect attempt. */
  QElapsedTimer _lastTry;
  /** Ports of other devices with the radio's USB ID at start, skipped on reconnect. */
  QSet<QString> _foreignPorts;
};

#endif // LIVEVALUESDIALOG_HH
