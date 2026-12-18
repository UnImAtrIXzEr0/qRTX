#include "livevaluesdialog.hh"
#include "openrtx_xmodem.hh"
#include "radiostatus.hh"
#include "errorstack.hh"
#include "qrtxui.hh"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QComboBox>
#include <QPushButton>
#include <QCheckBox>
#include <QLabel>
#include <QTableWidget>
#include <QHeaderView>
#include <QDialogButtonBox>
#include <QMessageBox>
#include <QFileDialog>
#include <QStandardPaths>
#include <QDir>
#include <QDateTime>
#include <QFileInfo>

LiveValuesDialog::LiveValuesDialog(QWidget *parent)
  : QDialog(parent)
{
  setWindowTitle(tr("Live Values"));
  setModal(true);
  resize(520, 680);

  auto intro = new QLabel(
        tr("Reads the values of the test page of the radio over USB, also while it transmits. "
           "While reading, no other function of qRTX can use the radio: press Stop or close "
           "this window first."));
  intro->setWordWrap(true);

  auto card = new Card(tr("Reading"));
  _interval = new QComboBox();
  _interval->addItem(tr("Every 0.5 s"), 500);
  _interval->addItem(tr("Every second"), 1000);
  _interval->addItem(tr("Every 2 s"), 2000);
  _interval->addItem(tr("Every 5 s"), 5000);
  _interval->addItem(tr("Every 10 s"), 10000);
  _interval->addItem(tr("Every 30 s"), 30000);
  _interval->addItem(tr("Every minute"), 60000);
  _interval->setCurrentIndex(1);
  _startStop = new QPushButton(tr("Start"));
  _startStop->setObjectName("primary");
  auto row = new QHBoxLayout();
  row->addWidget(_interval, 1);
  row->addWidget(_startStop);
  card->form()->addRow(tr("Interval"), row);

  _log = new QCheckBox(tr("Write a log file (CSV)"));
  _log->setToolTip(tr("One line per reading, for spreadsheets or plots, e.g. a battery discharge "
                      "curve with the interval set to one minute."));
  _logLabel = new QLabel();
  _logLabel->setWordWrap(true);
  _logLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
  _chooseLog = new QPushButton(tr("Choose..."));
  auto logRow = new QHBoxLayout();
  logRow->addWidget(_logLabel, 1);
  logRow->addWidget(_chooseLog);
  card->form()->addRow(QString(), _log);
  card->form()->addRow(tr("Log file"), logRow);

  _status = new QLabel(tr("Stopped."));
  _status->setWordWrap(true);
  card->form()->addRow(tr("Status"), _status);

  _table = new QTableWidget(0, 2);
  _table->setHorizontalHeaderLabels({tr("Value"), tr("Reading")});
  _table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
  _table->horizontalHeader()->setStretchLastSection(true);
  _table->verticalHeader()->hide();
  _table->setEditTriggers(QAbstractItemView::NoEditTriggers);
  _table->setSelectionMode(QAbstractItemView::NoSelection);

  auto buttons = new QDialogButtonBox(QDialogButtonBox::Close);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

  auto layout = new QVBoxLayout(this);
  layout->addWidget(intro);
  layout->addWidget(card);
  layout->addWidget(_table, 1);
  layout->addWidget(buttons);

  connect(_startStop, &QPushButton::clicked, this, &LiveValuesDialog::toggle);
  connect(_chooseLog, &QPushButton::clicked, this, &LiveValuesDialog::chooseLogFile);
  connect(_log, &QCheckBox::toggled, this, [this]() { updateLogLabel(); });
  connect(&_timer, &QTimer::timeout, this, &LiveValuesDialog::poll);
  // TX block heartbeat: every 5 s, whatever the interval, so the radio's 15 s block never
  // lapses between readings and ends soon after qRTX stops (or crashes).
  _holdTimer.setInterval(OpenRTXXModemInterface::HoldTxRenewMs);
  connect(&_holdTimer, &QTimer::timeout, this, [this]() {
    if (nullptr != _dev)
      _dev->holdTx(OpenRTXXModemInterface::HoldTxSeconds);
  });
  updateLogLabel();
}

LiveValuesDialog::~LiveValuesDialog() {
  stop();
}

QString
LiveValuesDialog::defaultLogFolder() {
  return QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
      .filePath("qRTX/Logs");
}

void
LiveValuesDialog::done(int r) {
  stop();
  QDialog::done(r);
}

void
LiveValuesDialog::updateLogLabel() {
  bool running = _running;
  _chooseLog->setEnabled(_log->isChecked() && (! running));
  _log->setEnabled(! running);
  _interval->setEnabled(! running);
  if (! _log->isChecked())
    _logLabel->setText(tr("No log."));
  else if (_logPath.isEmpty())
    _logLabel->setText(tr("New file in %1 at start").arg(QDir::toNativeSeparators(defaultLogFolder())));
  else
    _logLabel->setText(QDir::toNativeSeparators(_logPath));
}

void
LiveValuesDialog::chooseLogFile() {
  QString start = _logPath.isEmpty() ? defaultLogFolder() : _logPath;
  QDir().mkpath(defaultLogFolder());
  QString name = QFileDialog::getSaveFileName(this, tr("Log File"), start, tr("CSV (*.csv)"),
                                              nullptr, QFileDialog::DontConfirmOverwrite);
  if (name.isEmpty())
    return;
  _logPath = name;
  updateLogLabel();
}

void
LiveValuesDialog::toggle() {
  if (_running)
    stop(tr("Stopped."));
  else
    start();
}

OpenRTXXModemInterface *
LiveValuesDialog::connectRadio(QString &error, bool &tooOld, const QSet<QString> &skip,
                               QString *portName) {
  tooOld = false;
  USBDeviceDescriptor port; QString ident;
  bool found = false;
  if (skip.isEmpty()) {
    found = OpenRTXXModemInterface::findRadio(port, ident);
  } else {
    // Reconnect: only ports that were not another device at start, with a short timeout.
    foreach (const USBDeviceDescriptor &candidate, OpenRTXXModemInterface::detect()) {
      if (skip.contains(candidate.device().toString()))
        continue;
      OpenRTXXModemInterface probe(candidate);
      if (! probe.isOpen())
        continue;
      QString id = probe.identify(300);
      probe.close();
      if (! id.isEmpty()) {
        port = candidate; ident = id; found = true;
        break;
      }
    }
  }
  if (! found) {
    error = tr("No radio running OpenRTX was found. Switch it on normally and connect it over "
               "USB.");
    return nullptr;
  }
  if (portName)
    *portName = port.device().toString();
  ErrorStack err;
  auto dev = new OpenRTXXModemInterface(port, err);
  if ((! dev->isOpen()) || (! dev->verifyRadio(err))) {
    delete dev;
    error = err.format();
    return nullptr;
  }
  if (! dev->hasCapability("STAT")) {
    dev->close();
    delete dev;
    tooOld = true;
    error = tr("The firmware on the radio cannot report live values. Update it to a version with "
               "ORTX-STAT.");
    return nullptr;
  }
  return dev;
}

bool
LiveValuesDialog::start() {
  QString error; bool tooOld = false;
  QString radioPort;
  auto dev = connectRadio(error, tooOld, QSet<QString>(), &radioPort);
  if (nullptr == dev) {
    if (tooOld)
      QMessageBox::information(this, tr("Firmware Too Old"), error);
    else
      QMessageBox::warning(this, tr("Cannot Read the Radio"), error);
    return false;
  }

  if (_log->isChecked()) {
    if (_logPath.isEmpty()) {
      QDir().mkpath(defaultLogFolder());
      _logPath = QDir(defaultLogFolder()).filePath(
            "live-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss") + ".csv");
    }
    bool exists = QFileInfo::exists(_logPath) && (QFileInfo(_logPath).size() > 0);
    _logFile.setFileName(_logPath);
    if (! _logFile.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
      dev->close();
      delete dev;
      QMessageBox::critical(this, tr("Cannot Write the Log"), _logFile.errorString());
      return false;
    }
    // Appending to an existing log keeps its header; a new file gets one.
    if (! exists)
      _logFile.write((RadioStatus::csvHeader() + "\n").toUtf8());
  }

  // Other devices with the radio's USB ID (e.g. a tinySA) are not asked again on reconnect.
  _foreignPorts.clear();
  foreach (const USBDeviceDescriptor &p, OpenRTXXModemInterface::detect())
    if (p.device().toString() != radioPort)
      _foreignPorts.insert(p.device().toString());

  _dev = dev;
  _running = true;
  _readings = 0;
  _dropouts = 0;
  _lostSince = QDateTime();
  _startStop->setText(tr("Stop"));
  updateLogLabel();
  _status->setText(tr("Reading..."));
  poll();
  _timer.start(_interval->currentData().toInt());
  _holdTimer.start();
  return true;
}

void
LiveValuesDialog::stop(const QString &reason) {
  _timer.stop();
  _holdTimer.stop();
  _running = false;
  if (nullptr != _dev) {
    _dev->close();
    delete _dev;
    _dev = nullptr;
  }
  if (_logFile.isOpen())
    _logFile.close();
  _startStop->setText(tr("Start"));
  updateLogLabel();
  if (! reason.isEmpty())
    _status->setText(reason);
}

void
LiveValuesDialog::lost(const QDateTime &now) {
  if (nullptr != _dev) {
    _dev->close();
    delete _dev;
    _dev = nullptr;
  }
  if (! _lostSince.isValid()) {
    _lostSince = now;
    _dropouts++;
  }
  // A row with the time only: the gap shows in the log, no value is made up.
  if (_logFile.isOpen()) {
    _logFile.write((RadioStatus::csvLine(now.toString(Qt::ISODate), RadioStatus::Values())
                    + "\n").toUtf8());
    _logFile.flush();
  }
  _status->setText(tr("Connection lost since %1, reconnecting... (%n dropout(s) so far)", "",
                      _dropouts).arg(_lostSince.toString("HH:mm:ss")));
}

void
LiveValuesDialog::poll() {
  if (! _running)
    return;

  QDateTime now = QDateTime::currentDateTime();
  if (nullptr == _dev) {
    // Lost before: look for the radio again, at most every 5 s (each try can take a moment),
    // the port name may have changed.
    if (_lastTry.isValid() && (_lastTry.elapsed() < 5000)) {
      lost(now);
      return;
    }
    _lastTry.restart();
    QString error; bool tooOld = false;
    _dev = connectRadio(error, tooOld, _foreignPorts);
    if (tooOld) {
      stop(tr("Stopped: the radio that answered has firmware without live values (ORTX-STAT)."));
      return;
    }
    if (nullptr == _dev) {
      lost(now);
      return;
    }

  }

  RadioStatus::Values values;
  ErrorStack err;
  if (! _dev->readStatus(values, err)) {
    lost(now);
    return;
  }
  _lostSince = QDateTime();
  _readings++;

  for (const auto &kv: values) {
    int row = _rows.value(kv.first, -1);
    if (row < 0) {
      row = _table->rowCount();
      _table->insertRow(row);
      _table->setItem(row, 0, new QTableWidgetItem(RadioStatus::label(kv.first)));
      _table->setItem(row, 1, new QTableWidgetItem());
      _rows.insert(kv.first, row);
    }
    _table->item(row, 1)->setText(RadioStatus::format(kv.first, kv.second));
  }

  if (_logFile.isOpen()) {
    _logFile.write((RadioStatus::csvLine(now.toString(Qt::ISODate), values) + "\n").toUtf8());
    _logFile.flush();
  }
  QString text = tr("%n reading(s), last at %1.", "", _readings).arg(now.toString("HH:mm:ss"));
  if (_dropouts > 0)
    text += " " + tr("%n dropout(s), reconnected.", "", _dropouts);
  _status->setText(text);
}
