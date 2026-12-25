#include "lastheardview.hh"
#include "openrtx_xmodem.hh"
#include "livevaluesdialog.hh"
#include "jobrunner.hh"
#include "logger.hh"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>
#include <QHeaderView>
#include <QMessageBox>
#include <QFileDialog>
#include <QFile>
#include <QDir>
#include <QDialogButtonBox>

LastHeardDialog::LastHeardDialog(QWidget *parent)
  : QDialog(parent)
{
  setWindowTitle(tr("M17 Last Heard"));
  resize(820, 480);

  auto layout = new QVBoxLayout(this);
  auto intro = new QLabel(
        tr("The radio keeps every received M17 transmission (the last 250 to 336) with time, "
           "duration, signal level and destination. Read the list to see it here and to save it "
           "as a CSV file. Switch the radio on normally, connect it over USB and do not transmit. "
           "The radio restarts after each transfer."));
  intro->setWordWrap(true);
  layout->addWidget(intro);

  auto buttons = new QHBoxLayout();
  _read = new QPushButton(tr("Read from Radio"));
  _save = new QPushButton(tr("Save as CSV..."));
  _clear = new QPushButton(tr("Clear on Radio..."));
  _save->setEnabled(false);
  buttons->addWidget(_read);
  buttons->addWidget(_save);
  buttons->addStretch(1);
  buttons->addWidget(_clear);
  layout->addLayout(buttons);

  _list = new QTreeWidget();
  _list->setRootIsDecorated(false);
  _list->setAlternatingRowColors(true);
  _list->setHeaderLabels({ tr("Time"), tr("Station"), tr("To"), tr("Via"), tr("Duration"),
                           tr("Level"), tr("Position") });
  _list->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
  layout->addWidget(_list, 1);

  _status = new QLabel(tr("Not read yet."));
  layout->addWidget(_status);

  auto close = new QDialogButtonBox(QDialogButtonBox::Close);
  layout->addWidget(close);

  connect(_read, &QPushButton::clicked, this, &LastHeardDialog::readFromRadio);
  connect(_save, &QPushButton::clicked, this, &LastHeardDialog::saveCsv);
  connect(_clear, &QPushButton::clicked, this, &LastHeardDialog::clearOnRadio);
  connect(close, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

bool
LastHeardDialog::findRadio(USBDeviceDescriptor &port) {
  QString ident;
  if (! OpenRTXXModemInterface::findRadio(port, ident)) {
    QMessageBox::information(this, tr("No Radio Found"),
                             tr("No radio running OpenRTX was found. Switch it on normally (not in "
                                "bootloader mode, no menu open) and connect it over USB."));
    return false;
  }
  if (OpenRTXXModemInterface::Compatibility::Supported
      != OpenRTXXModemInterface::compatibility(ident)) {
    QMessageBox::information(this, tr("Radio Not Supported"),
                             tr("The radio connected is not supported.\n\nRadio: %1").arg(ident));
    return false;
  }
  QStringList caps = ident.split(' ', Qt::SkipEmptyParts);
  if ((! caps.contains("HEARD")) || (! caps.contains("RANGE"))) {
    QMessageBox::information(this, tr("Firmware Too Old"),
                             tr("The firmware on the radio does not keep the Last Heard list. "
                                "Update it first.\n\nRadio: %1").arg(ident));
    return false;
  }
  return true;
}

void
LastHeardDialog::readFromRadio() {
  USBDeviceDescriptor port;
  if (! findRadio(port))
    return;

  QByteArray area; ErrorStack err;
  bool ok = runJob(this, tr("Reading the Last Heard list..."), [&](const JobProgress &progress) {
    OpenRTXXModemInterface dev(port, err);
    if (! dev.isOpen())
      return false;
    bool res = dev.readRange(area, OpenRTXLastHeard::Address, OpenRTXLastHeard::AreaSize,
                             [&progress](int p) { progress(p, QString()); }, err);
    dev.close();
    return res;
  });
  if (! ok) {
    QMessageBox::warning(this, tr("Cannot Read the Radio"), err.format());
    return;
  }

  _entries = OpenRTXLastHeard::decode(area);
  logInfo() << "Read " << _entries.size() << " M17 Last Heard entries from the radio.";
  showEntries();
}

void
LastHeardDialog::showEntries() {
  _list->clear();
  // Newest first, as on the radio
  for (int i=_entries.size()-1; i>=0; i--) {
    const OpenRTXLastHeard::Entry &e = _entries.at(i);
    QString time = e.timeValid
        ? e.time.toLocalTime().toString("yyyy-MM-dd HH:mm:ss")
        : tr("power on %1, +%2 s").arg(e.powerCycle).arg(e.uptime);
    QString via = e.reflector.isEmpty() ? e.relay : e.reflector;
    QString pos = e.positionValid
        ? QString("%1, %2").arg(e.latitude, 0, 'f', 5).arg(e.longitude, 0, 'f', 5) : QString();
    _list->addTopLevelItem(new QTreeWidgetItem(QStringList{
      time, e.source, e.destination, via, tr("%1 s").arg(e.duration, 0, 'f', 1),
      tr("%1 dBm").arg(e.rssi), pos }));
  }
  _save->setEnabled(! _entries.isEmpty());
  if (_entries.isEmpty())
    _status->setText(tr("The list on the radio is empty."));
  else
    _status->setText(tr("%n transmission(s). Times without a date were received while the radio "
                        "had no valid time (no GPS fix, not set by hand).", "", _entries.size()));
}

void
LastHeardDialog::saveCsv() {
  QDir().mkpath(LiveValuesDialog::defaultLogFolder());
  QString name = QDir(LiveValuesDialog::defaultLogFolder()).filePath(
        "lastheard-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss") + ".csv");
  QString filename = QFileDialog::getSaveFileName(this, tr("Save Last Heard List"), name,
                                                  tr("CSV Files (*.csv);;All Files (*)"));
  if (filename.isEmpty())
    return;
  QFile file(filename);
  if ((! file.open(QIODevice::WriteOnly)) ||
      (file.write(OpenRTXLastHeard::toCsv(_entries).toUtf8()) < 0)) {
    QMessageBox::critical(this, tr("Cannot Save"), file.errorString());
    return;
  }
  file.close();
  _status->setText(tr("Saved to %1").arg(QDir::toNativeSeparators(filename)));
}

void
LastHeardDialog::clearOnRadio() {
  if (QMessageBox::Yes != QMessageBox::question(
        this, tr("Clear the Last Heard List"),
        tr("This removes all received transmissions from the radio. It cannot be undone. Save "
           "the list as CSV first if you want to keep it.\n\nOnly the Last Heard list is erased; "
           "channels, stations, messages and settings stay as they are. Do not transmit "
           "meanwhile. Clear the list now?"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No))
    return;

  USBDeviceDescriptor port;
  if (! findRadio(port))
    return;
  if (! OpenRTXXModemInterface::isWritableArea(OpenRTXLastHeard::Address,
                                               OpenRTXLastHeard::AreaSize))
    return;

  ErrorStack err;
  QList<OpenRTXXModemInterface::Segment> segments;
  segments.append(OpenRTXXModemInterface::Segment(OpenRTXLastHeard::Address,
                                                  OpenRTXLastHeard::erased()));
  QByteArray back;
  bool ok = runJob(this, tr("Clearing the Last Heard list..."), [&](const JobProgress &progress) {
    {
      OpenRTXXModemInterface dev(port, err);
      if (! dev.isOpen())
        return false;
      bool res = dev.writeFlash(segments, [&progress](int p) { progress(p/2, QString()); },
                                30000, err);
      dev.close();
      if (! res)
        return false;
    }
    // The radio restarts after the transfer: read the area back to check it.
    QString ident;
    if (! OpenRTXXModemInterface::waitForRadio(port, ident)) {
      errMsg(err) << tr("The radio did not come back after clearing the list.");
      return false;
    }
    OpenRTXXModemInterface dev(port, err);
    if (! dev.isOpen())
      return false;
    bool res = dev.readRange(back, OpenRTXLastHeard::Address, OpenRTXLastHeard::AreaSize,
                             [&progress](int p) { progress(50 + p/2, QString()); }, err);
    dev.close();
    return res;
  });
  if (! ok) {
    QMessageBox::warning(this, tr("Clearing Failed"),
                         tr("The list could not be cleared or checked. Only the Last Heard area "
                            "is written, nothing else on the radio is affected.\n\n%1")
                         .arg(err.format()));
    return;
  }
  if (back != OpenRTXLastHeard::erased()) {
    QMessageBox::warning(this, tr("Clearing Not Complete"),
                         tr("The radio still holds data in the Last Heard area. Try again."));
    return;
  }

  logInfo() << "Cleared the M17 Last Heard list on the radio.";
  _entries.clear();
  showEntries();
  _status->setText(tr("The list on the radio was cleared."));
}
