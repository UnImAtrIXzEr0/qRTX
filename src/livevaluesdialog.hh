#ifndef LIVEVALUESDIALOG_HH
#define LIVEVALUESDIALOG_HH

#include <QDialog>
#include <QTimer>
#include <QFile>
#include <QMap>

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
 * closed. The radio waits for each reply to be read, so it is asked at most twice per second. */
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
  int _fails = 0;
  int _readings = 0;
};

#endif // LIVEVALUESDIALOG_HH
