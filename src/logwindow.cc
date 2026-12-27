#include "logwindow.hh"
#include "config.h"
#include "build_info.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollBar>
#include <QStandardPaths>
#include <QSysInfo>
#include <QVBoxLayout>

LogBuffer *LogBuffer::_instance = nullptr;
static QtMessageHandler previousQtHandler = nullptr;

static const char *
levelName(int level) {
  switch (level) {
  case LogMessage::TRACE:   return "Trace";
  case LogMessage::DEBUG:   return "Debug";
  case LogMessage::INFO:    return "Info";
  case LogMessage::WARNING: return "Warning";
  case LogMessage::ERROR:   return "ERROR";
  case LogMessage::FATAL:   return "FATAL";
  }
  return "?";
}

/** Qt's own messages (qDebug, qWarning, ... from Qt and qRTX) into the buffer, then on to the
 * previous handler, which prints them on the console as before. */
static void
qtMessageHandler(QtMsgType type, const QMessageLogContext &context, const QString &text) {
  const QString msg = LogMessage::printable(text);
  if (LogBuffer *buffer = LogBuffer::instance()) {
    int level = LogMessage::DEBUG;
    switch (type) {
    case QtDebugMsg:    level = LogMessage::DEBUG; break;
    case QtInfoMsg:     level = LogMessage::INFO; break;
    case QtWarningMsg:  level = LogMessage::WARNING; break;
    case QtCriticalMsg: level = LogMessage::ERROR; break;
    case QtFatalMsg:    level = LogMessage::FATAL; break;
    }
    QString where = context.category ? QString("qt.%1").arg(context.category) : QString("qt");
    if ("default" == QString(context.category))
      where = "qt";
    buffer->add(level, where, msg);
  }
  if (previousQtHandler)
    previousQtHandler(type, context, msg);
}


/* ********************************************************************************************* *
 * LogBuffer
 * ********************************************************************************************* */
LogBuffer::LogBuffer(QObject *parent)
  : LogHandler(parent)
{
  // pass...
}

LogBuffer *
LogBuffer::install() {
  if (_instance)
    return _instance;
  _instance = new LogBuffer();
  Logger::get().addHandler(_instance);
  previousQtHandler = qInstallMessageHandler(qtMessageHandler);
  return _instance;
}

LogBuffer *
LogBuffer::instance() {
  return _instance;
}

void
LogBuffer::handle(const LogMessage &message) {
  QFileInfo finfo(message.file());
  add(message.level(), QString("%1/%2@%3").arg(finfo.dir().dirName(), finfo.fileName())
      .arg(message.line()), message.message());
}

void
LogBuffer::add(int level, const QString &where, const QString &text) {
  if ((LogMessage::TRACE == level) && (! trace()))
    return;
  QString line = QString("%1 %2 %3: %4")
      .arg(QDateTime::currentDateTime().toString("HH:mm:ss.zzz"), levelName(level), where,
           text.trimmed());
  {
    QMutexLocker locker(&_lock);
    _lines.append(line);
    _levels.append(level);
    while (_lines.size() > MaxLines) {
      _lines.removeFirst();
      _levels.removeFirst();
    }
  }
  emit lineAdded(level, line);
}

QStringList
LogBuffer::lines() const {
  QMutexLocker locker(&_lock);
  return _lines;
}

QList<int>
LogBuffer::levels() const {
  QMutexLocker locker(&_lock);
  return _levels;
}

void
LogBuffer::clear() {
  {
    QMutexLocker locker(&_lock);
    _lines.clear();
    _levels.clear();
  }
  emit cleared();
}

void
LogBuffer::setTrace(bool on) {
  QMutexLocker locker(&_lock);
  _trace = on;
}

bool
LogBuffer::trace() const {
  QMutexLocker locker(&_lock);
  return _trace;
}


/* ********************************************************************************************* *
 * LogWindow
 * ********************************************************************************************* */
LogWindow::LogWindow(QWidget *parent)
  : QDialog(parent)
{
  setWindowTitle(tr("Log"));
  setAttribute(Qt::WA_DeleteOnClose);
  resize(980, 620);

  auto layout = new QVBoxLayout(this);
  auto hint = new QLabel(tr("Everything qRTX logged since it was started, live. Useful when "
                            "something goes wrong: copy it or save it and send it along with "
                            "your report. It contains no passwords."));
  hint->setWordWrap(true);
  hint->setObjectName("cardHint");
  layout->addWidget(hint);

  auto bar = new QHBoxLayout();
  bar->addWidget(new QLabel(tr("Show")));
  _level = new QComboBox();
  _level->addItem(tr("Everything (Debug)"), int(LogMessage::DEBUG));
  _level->addItem(tr("Info and above"), int(LogMessage::INFO));
  _level->addItem(tr("Warnings and errors"), int(LogMessage::WARNING));
  bar->addWidget(_level);
  _trace = new QCheckBox(tr("Record USB data"));
  _trace->setToolTip(tr("Also record the raw data exchanged with the radio (trace). This can be "
                        "a lot; switch it on only to reproduce a problem."));
  _trace->setChecked(LogBuffer::instance() && LogBuffer::instance()->trace());
  bar->addWidget(_trace);
  _follow = new QCheckBox(tr("Follow"));
  _follow->setToolTip(tr("Scroll to the newest line."));
  _follow->setChecked(true);
  bar->addWidget(_follow);
  bar->addStretch(1);
  auto copy = new QPushButton(tr("Copy All"));
  auto save = new QPushButton(tr("Save..."));
  auto clear = new QPushButton(tr("Clear"));
  auto close = new QPushButton(tr("Close"));
  bar->addWidget(copy);
  bar->addWidget(save);
  bar->addWidget(clear);
  bar->addWidget(close);
  layout->addLayout(bar);

  _text = new QPlainTextEdit();
  _text->setReadOnly(true);
  _text->setLineWrapMode(QPlainTextEdit::NoWrap);
  _text->setMaximumBlockCount(LogBuffer::MaxLines);
  _text->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  layout->addWidget(_text, 1);

  connect(_level, &QComboBox::currentIndexChanged, this, &LogWindow::reload);
  connect(_trace, &QCheckBox::toggled, this, [](bool on) {
    if (LogBuffer::instance())
      LogBuffer::instance()->setTrace(on);
  });
  connect(copy, &QPushButton::clicked, this, &LogWindow::copyAll);
  connect(save, &QPushButton::clicked, this, &LogWindow::save);
  connect(clear, &QPushButton::clicked, this, &LogWindow::clearLog);
  connect(close, &QPushButton::clicked, this, &QDialog::close);
  if (LogBuffer *buffer = LogBuffer::instance()) {
    // Lines may come from worker threads (radio transfers): queued into the GUI thread.
    connect(buffer, &LogBuffer::lineAdded, this, &LogWindow::onLine, Qt::QueuedConnection);
    connect(buffer, &LogBuffer::cleared, this, &LogWindow::reload, Qt::QueuedConnection);
  }
  reload();
}

void
LogWindow::showWindow(QWidget *parent) {
  static QPointer<LogWindow> window;
  if (window.isNull())
    window = new LogWindow(parent);
  window->show();
  window->raise();
  window->activateWindow();
}

int
LogWindow::minLevel() const {
  return _level->currentData().toInt();
}

void
LogWindow::onLine(int level, const QString &line) {
  if ((level < minLevel()) && (LogMessage::TRACE != level))
    return;
  QScrollBar *sb = _text->verticalScrollBar();
  bool atEnd = sb->value() >= (sb->maximum() - 2);
  _text->appendPlainText(line);
  if (_follow->isChecked() || atEnd)
    sb->setValue(sb->maximum());
}

void
LogWindow::reload() {
  _text->clear();
  if (! LogBuffer::instance())
    return;
  QStringList lines = LogBuffer::instance()->lines();
  QList<int> levels = LogBuffer::instance()->levels();
  QStringList shown;
  for (int i=0; i<lines.size() && i<levels.size(); i++)
    if ((levels[i] >= minLevel()) || (LogMessage::TRACE == levels[i]))
      shown.append(lines[i]);
  _text->setPlainText(shown.join("\n"));
  _text->verticalScrollBar()->setValue(_text->verticalScrollBar()->maximum());
}

QString
LogWindow::header() {
  return QString("qRTX %1 (%2), %3, %4, started log %5\n")
      .arg(QRTX_VERSION_TEXT, QRTX_BUILD_STRING, QSysInfo::prettyProductName(),
           QSysInfo::currentCpuArchitecture(),
           QDateTime::currentDateTime().toString(Qt::ISODate));
}

void
LogWindow::copyAll() {
  QApplication::clipboard()->setText(header() + _text->toPlainText() + "\n");
}

void
LogWindow::save() {
  QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
  QString name = QString("qrtx-log-%1.txt")
      .arg(QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss"));
  QString path = QFileDialog::getSaveFileName(this, tr("Save Log"), dir + "/" + name,
                                              tr("Text files (*.txt)"));
  if (path.isEmpty())
    return;
  QFile f(path);
  if (! f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
    QMessageBox::critical(this, tr("Cannot Save Log"),
                          tr("Cannot write '%1': %2").arg(path, f.errorString()));
    return;
  }
  f.write((header() + _text->toPlainText() + "\n").toUtf8());
}

void
LogWindow::clearLog() {
  if (LogBuffer::instance())
    LogBuffer::instance()->clear();
  else
    _text->clear();
}
