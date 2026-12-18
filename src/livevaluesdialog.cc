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
  bool running = (nullptr != _dev);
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
  if (nullptr != _dev)
    stop(tr("Stopped."));
  else
    start();
}

bool
LiveValuesDialog::start() {
  USBDeviceDescriptor port; QString ident;
  if (! OpenRTXXModemInterface::findRadio(port, ident)) {
    QMessageBox::information(this, tr("No Radio Found"),
                             tr("No radio running OpenRTX was found. Switch it on normally and "
                                "connect it over USB."));
    return false;
  }

  ErrorStack err;
  auto dev = new OpenRTXXModemInterface(port, err);
  if ((! dev->isOpen()) || (! dev->verifyRadio(err))) {
    delete dev;
    QMessageBox::warning(this, tr("Cannot Read the Radio"), err.format());
    return false;
  }
  if (! dev->hasCapability("STAT")) {
    dev->close();
    delete dev;
    QMessageBox::information(this, tr("Firmware Too Old"),
                             tr("The firmware on the radio cannot report live values. Update it "
                                "to a version with ORTX-STAT."));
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

  _dev = dev;
  _fails = 0;
  _readings = 0;
  _startStop->setText(tr("Stop"));
  updateLogLabel();
  _status->setText(tr("Reading..."));
  poll();
  if (nullptr != _dev)
    _timer.start(_interval->currentData().toInt());
  return nullptr != _dev;
}

void
LiveValuesDialog::stop(const QString &reason) {
  _timer.stop();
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
LiveValuesDialog::poll() {
  if (nullptr == _dev)
    return;

  RadioStatus::Values values;
  ErrorStack err;
  if (! _dev->readStatus(values, err)) {
    // A restarting radio (after a transfer started in its menu) or one switched off stops
    // answering. Give up after three misses and release the port.
    if (++_fails >= 3)
      stop(tr("Stopped: the radio does not answer (switched off, restarted or busy). "
              "Press Start to try again."));
    return;
  }
  _fails = 0;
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

  QDateTime now = QDateTime::currentDateTime();
  if (_logFile.isOpen()) {
    _logFile.write((RadioStatus::csvLine(now.toString(Qt::ISODate), values) + "\n").toUtf8());
    _logFile.flush();
  }
  _status->setText(tr("%n reading(s), last at %1.", "", _readings)
                   .arg(now.toString("HH:mm:ss")));
}
