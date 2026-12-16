#ifndef LOGWINDOW_HH
#define LOGWINDOW_HH

#include "logger.hh"
#include <QDialog>
#include <QMutex>
#include <QStringList>

class QPlainTextEdit;
class QComboBox;
class QCheckBox;

/** Keeps the log of this session in memory, from the start of the program, for the log window
 * (Help > Log). Receives the messages of the qRTX logger and the Qt messages (qDebug, qWarning,
 * ...), so it works the same on Windows and Linux, also without a console. Holds the newest
 * lines only (ring buffer). Raw USB data (trace level) is only kept while switched on in the
 * window. */
class LogBuffer: public LogHandler
{
  Q_OBJECT

public:
  /** Maximum number of lines kept. */
  static constexpr int MaxLines = 20000;

  /** Creates the buffer, registers it with the logger and installs the Qt message handler.
   * Call once at the very start of main(). */
  static LogBuffer *install();
  /** The buffer, or nullptr if not installed. */
  static LogBuffer *instance();

  void handle(const LogMessage &message) override;
  /** Adds a line (level as in LogMessage::Level). Thread safe. */
  void add(int level, const QString &where, const QString &text);

  /** All lines kept, as "time level where: text". */
  QStringList lines() const;
  /** Levels of the lines, same order as lines(). */
  QList<int> levels() const;
  void clear();

  /** Records raw USB data (trace level). Off by default, as it can be a lot. */
  void setTrace(bool on);
  bool trace() const;

signals:
  /** A line was added (emitted in the thread that logged it). */
  void lineAdded(int level, const QString &line);
  void cleared();

protected:
  explicit LogBuffer(QObject *parent=nullptr);

protected:
  mutable QMutex _lock;
  QStringList _lines;
  QList<int> _levels;
  bool _trace = false;
  static LogBuffer *_instance;
};


/** Window that shows the log since the program started, live (Help > Log). */
class LogWindow: public QDialog
{
  Q_OBJECT

public:
  explicit LogWindow(QWidget *parent=nullptr);

  /** Shows the window (one per program). */
  static void showWindow(QWidget *parent);

protected slots:
  void onLine(int level, const QString &line);
  void reload();
  void copyAll();
  void save();
  void clearLog();

protected:
  /** Header with program version and system, for copy and save. */
  static QString header();
  int minLevel() const;

protected:
  QPlainTextEdit *_text;
  QComboBox *_level;
  QCheckBox *_follow, *_trace;
};

#endif // LOGWINDOW_HH
