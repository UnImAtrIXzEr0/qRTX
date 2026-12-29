#include "firmwaredialog.hh"
#include "firmwaredownload.hh"
#include "jobrunner.hh"
#include "tyt_firmware.hh"
#include "tyt_firmware_flasher.hh"
#include "openrtx_xmodem.hh"
#include "logger.hh"
#include "usbaccess.hh"
#include "firmwareplan.hh"
#include "opengd77_interface.hh"
#include "settings.hh"
#include "batterygate.hh"
#include <atomic>
#include <memory>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTreeWidget>
#include <QHeaderView>
#include <QPushButton>
#include <QDialogButtonBox>
#include <QLabel>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QProgressDialog>
#include <QApplication>
#include <QElapsedTimer>
#include <QThread>
#include <QtConcurrent>
#include <QLocale>

static QString
formatSize(qint64 size) {
  return QLocale().formattedDataSize(size, 1, QLocale::DataSizeTraditionalFormat);
}


FirmwareDialog::FirmwareDialog(QWidget *parent)
  : QDialog(parent), _library(this)
{
  setWindowTitle(tr("Firmware"));
  resize(900, 420);

  auto layout = new QVBoxLayout(this);
  auto intro = new QLabel(tr(
      "Firmware for the MD-UV3x0 / RT3S, the MD-380/390 (partly tested) and the DM-1701 (untested). "
      "Before an update, qRTX saves the firmware currently on the radio here (radio running OpenRTX with firmware backup support). The bootloader is "
      "never written. Calibration and codeplug are not touched by a firmware update."));
  intro->setWordWrap(true);
  layout->addWidget(intro);

  _list = new QTreeWidget();
  _list->setRootIsDecorated(false);
  _list->setHeaderLabels({tr("Name"), tr("Type"), tr("Status"), tr("Added"), tr("Size"), tr("SHA-256")});
  _list->setSelectionMode(QAbstractItemView::SingleSelection);
  _list->header()->setStretchLastSection(false);
  _list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
  for (int i=1; i<6; i++)
    _list->header()->setSectionResizeMode(i, QHeaderView::ResizeToContents);

  auto buttons = new QVBoxLayout();
  auto backupButton = new QPushButton(tr("Back Up from Radio"));
  backupButton->setToolTip(tr("Read the firmware of a radio running OpenRTX (switched on normally, "
                              "connected over USB)."));
  auto downloadButton = new QPushButton(tr("Download..."));
  downloadButton->setToolTip(tr("Download an OpenRTX release or test build from GitHub into the library."));
  auto importButton = new QPushButton(tr("Import File..."));
  importButton->setToolTip(tr("Add a firmware file (OpenRTX build or vendor firmware) to the library."));
  auto bootButton = new QPushButton(tr("Start Bootloader Mode"));
  bootButton->setToolTip(tr("Switch a radio running OpenRTX to bootloader mode over USB, after a "
                            "confirmation on the radio. It then stays in bootloader mode until a "
                            "firmware is written."));
  _writeButton = new QPushButton(tr("Write to Radio..."));
  _writeButton->setToolTip(tr("Write the selected firmware to a radio in bootloader mode."));
  _markButton = new QPushButton(tr("Mark as Working"));
  _markButton->setToolTip(tr("Mark the selected firmware as the last one known to work."));
  _exportButton = new QPushButton(tr("Export..."));
  _removeButton = new QPushButton(tr("Remove"));
  buttons->addWidget(backupButton);
  buttons->addWidget(downloadButton);
  buttons->addWidget(importButton);
  buttons->addSpacing(12);
  buttons->addWidget(bootButton);
  buttons->addWidget(_writeButton);
  buttons->addWidget(_markButton);
  buttons->addSpacing(12);
  buttons->addWidget(_exportButton);
  buttons->addWidget(_removeButton);
  buttons->addStretch(1);

  auto middle = new QHBoxLayout();
  middle->addWidget(_list, 1);
  middle->addLayout(buttons);
  layout->addLayout(middle, 1);

  auto close = new QDialogButtonBox(QDialogButtonBox::Close);
  layout->addWidget(close);

  connect(close, &QDialogButtonBox::rejected, this, &QDialog::reject);
  connect(backupButton, &QPushButton::clicked, this, [this]() { backupFirmware(false); });
  connect(downloadButton, &QPushButton::clicked, this, &FirmwareDialog::onDownload);
  connect(importButton, &QPushButton::clicked, this, &FirmwareDialog::onImport);
  connect(bootButton, &QPushButton::clicked, this, &FirmwareDialog::onStartBootloader);
  connect(_writeButton, &QPushButton::clicked, this, &FirmwareDialog::onWrite);
  connect(_markButton, &QPushButton::clicked, this, &FirmwareDialog::onMarkGood);
  connect(_exportButton, &QPushButton::clicked, this, &FirmwareDialog::onExport);
  connect(_removeButton, &QPushButton::clicked, this, &FirmwareDialog::onRemove);
  connect(_list, &QTreeWidget::itemSelectionChanged, this, &FirmwareDialog::onSelectionChanged);
  connect(&_library, &FirmwareLibrary::changed, this, &FirmwareDialog::updateList);

  updateList();
}

void
FirmwareDialog::updateList() {
  // Keep the selected image, not its row: new images are added at the top. If it was removed,
  // nothing is selected, the buttons must not act on another image.
  QVariant key = (selected() >= 0) ? _list->currentItem()->data(0, Qt::UserRole) : QVariant();
  QTreeWidgetItem *selectedItem = nullptr;
  _list->clear();
  foreach (const FirmwareLibrary::Entry &e, _library.entries()) {
    auto item = new QTreeWidgetItem({e.name, FirmwareLibrary::kindName(e.kind),
                                     e.lastGood ? tr("Known good") : QString(),
                                     QLocale().toString(e.added, QLocale::ShortFormat),
                                     formatSize(e.size), e.sha256.left(12)});
    item->setToolTip(0, e.origin);
    item->setToolTip(5, e.sha256);
    // The library holds one entry per checksum and kind
    item->setData(0, Qt::UserRole, QString("%1 %2").arg(e.sha256).arg(int(e.kind)));
    _list->addTopLevelItem(item);
    if (key.isValid() && (key == item->data(0, Qt::UserRole)))
      selectedItem = item;
  }
  if (selectedItem)
    _list->setCurrentItem(selectedItem);
  onSelectionChanged();
}

int
FirmwareDialog::selected() const {
  if (nullptr == _list->currentItem() || ! _list->currentItem()->isSelected())
    return -1;
  return _list->indexOfTopLevelItem(_list->currentItem());
}

void
FirmwareDialog::onSelectionChanged() {
  int idx = selected();
  bool any = (idx >= 0);
  bool writable = any && (FirmwareLibrary::Kind::Bootloader != _library.entries().at(idx).kind);
  _writeButton->setEnabled(writable);
  _markButton->setEnabled(writable);
  _exportButton->setEnabled(any);
  _removeButton->setEnabled(any);
}

int
FirmwareDialog::importFile(const QString &filename) {
  QFile file(filename);
  if (! file.open(QIODevice::ReadOnly)) {
    QMessageBox::critical(this, tr("Cannot Import Firmware"),
                          tr("Cannot read '%1': %2").arg(filename).arg(file.errorString()));
    return -1;
  }
  return importData(file.readAll(), QFileInfo(filename).fileName(), filename);
}

int
FirmwareDialog::importData(const QByteArray &data, const QString &name, const QString &origin,
                           FirmwareLibrary::Kind kind) {
  // Accept the TYT container (OpenRTX "_wrap" build, vendor firmware) or a raw image for 0x0800C000.
  TyTFirmware fw;
  ErrorStack err;
  if (TyTFirmware::isContainer(data)) {
    if (! TyTFirmware::parse(data, fw, err)) {
      QMessageBox::critical(this, tr("Cannot Import Firmware"), err.format());
      return -1;
    }
  } else {
    if (QMessageBox::Yes != QMessageBox::question(
          this, tr("Import Raw Firmware"),
          tr("'%1' is not a TYT firmware container. Import it as a raw firmware image for address "
             "0x0800C000 (e.g. an OpenRTX .bin build)?").arg(name)))
      return -1;
    // The container model (key) follows the OpenRTX identification in the image, if any.
    bool known = false;
    TyTFirmware::Model model = TyTFirmware::modelForPlatform(
          FirmwarePlan::platform(FirmwarePlan::firmwareIdent(data)), &known);
    fw = TyTFirmware(known ? model : TyTFirmware::Model::UV3x0);
    fw.addRegion(TyTFirmware::FirmwareStart, data);
  }
  if (! fw.check(err)) {
    QMessageBox::critical(this, tr("Cannot Import Firmware"), err.format());
    return -1;
  }

  QString error;
  int idx = _library.add(fw.serialize(), name, kind, origin, &error);
  if (idx < 0)
    QMessageBox::critical(this, tr("Cannot Import Firmware"), error);
  return idx;
}

void
FirmwareDialog::onImport() {
  QString filename = QFileDialog::getOpenFileName(
        this, tr("Import Firmware"), QString(),
        tr("Firmware Files (*.bin *_wrap);;All Files (*)"));
  if (filename.isEmpty())
    return;
  int idx = importFile(filename);
  if (idx >= 0)
    _list->setCurrentItem(_list->topLevelItem(idx));
}

void
FirmwareDialog::onDownload() {
  // Preselect the radio that is connected and running OpenRTX, if any.
  QString platform;
  USBDeviceDescriptor port; QString ident;
  if (OpenRTXXModemInterface::findRadio(port, ident, 1000))
    platform = OpenRTXXModemInterface::platformOf(ident);
  if (! OpenRTXXModemInterface::isSupportedPlatform(platform))
    platform.clear();
  FirmwareDownloadDialog dialog(platform, this);
  if (QDialog::Accepted != dialog.exec())
    return;
  int idx = importData(dialog.firmware(), dialog.name(), dialog.origin());
  if (idx >= 0)
    _list->setCurrentItem(_list->topLevelItem(idx));
}

bool
FirmwareDialog::backupFirmware(bool beforeUpdate) {
  // The port that answers as OpenRTX: other devices may share its USB ID.
  USBDeviceDescriptor port; QString foundIdent;
  if (! OpenRTXXModemInterface::findRadio(port, foundIdent, 1000)) {
    if (! beforeUpdate)
      QMessageBox::information(
            this, tr("No Radio Found"),
            tr("No radio running OpenRTX was found. Switch the radio on normally and connect it "
               "over USB."));
    return false;
  }

  QByteArray image; uint32_t address = 0; QString ident;
  ErrorStack err; std::atomic<bool> cancelled(false);
  bool ok = runJob(this, tr("Backing up the firmware from the radio..."),
                   [&](const JobProgress &progress) {
    OpenRTXXModemInterface dev(port, err);
    if (! dev.isOpen())
      return false;
    dev.setReadCancelled([&cancelled]() { return cancelled.load(); });
    bool res = dev.readFirmware(image, address, ident, [&progress](int p) {
      progress(p, QString());
    }, err);
    dev.close();
    return res;
  }, &cancelled);
  if (cancelled) {
    _cancelled = true;
    return false;
  }
  if (! ok) {
    QMessageBox::critical(this, tr("Firmware Backup Failed"),
                          tr("The firmware could not be read from the radio.\n\n%1").arg(err.format()));
    return false;
  }

  TyTFirmware fw;
  TyTFirmware::Model model = TyTFirmware::modelForPlatform(FirmwarePlan::platform(ident));
  if (! TyTFirmware::fromFlashImage(image, address, model, fw, err)
      || ! fw.check(err)) {
    QMessageBox::critical(this, tr("Firmware Backup Failed"),
                          tr("The image read from the radio is not usable.\n\n%1").arg(err.format()));
    return false;
  }

  QStringList id = ident.split(' ', Qt::SkipEmptyParts);
  QString version = (id.size() > 2) ? id.at(2) : tr("unknown version");
  QString name = beforeUpdate ? tr("OpenRTX %1 (saved before update)").arg(version)
                              : tr("OpenRTX %1 (from radio)").arg(version);
  QString error;
  int idx = _library.add(fw.serialize(), name, FirmwareLibrary::Kind::Backup, ident, &error);
  if (idx < 0) {
    QMessageBox::critical(this, tr("Firmware Backup Failed"), error);
    return false;
  }
  // The bootloader is part of the image as well, keep it for a repair with a debug adapter.
  if (0x08000000 == address)
    _library.add(image.left(TyTFirmware::FirmwareStart - address), tr("TYT bootloader (from radio)"),
                 FirmwareLibrary::Kind::Bootloader, ident);
  return true;
}

bool
FirmwareDialog::switchToBootloader() {
  // Already in bootloader mode?
  if (! TyTFirmwareFlasher::detect().isEmpty())
    return true;
  if (OpenRTXXModemInterface::detect().isEmpty() && (! _expectOpenRTX))
    return false;

  // The radio restarts after every transfer (e.g. the firmware backup), wait until it is back.
  USBDeviceDescriptor port; QString ident;
  std::atomic<bool> cancelled(false);
  auto isCancelled = [&cancelled]() { return cancelled.load(); };
  bool found = runJob(this, tr("Looking for the radio..."), [&](const JobProgress &) {
    return OpenRTXXModemInterface::waitForRadio(port, ident, 20000, isCancelled);
  }, &cancelled);
  if (cancelled) {
    _cancelled = true;
    return false;
  }
  if ((! found) || (! ident.split(' ', Qt::SkipEmptyParts).contains("BOOT")))
    return false;

  QMessageBox ask(QMessageBox::Question, tr("Start Bootloader Mode"),
                  tr("The radio can switch to bootloader mode by itself."), QMessageBox::NoButton,
                  this);
  ask.setInformativeText(
        tr("The radio shows 'Start update mode?'. Press ENT on the radio to confirm, ESC to "
           "cancel.\n\nThe radio then erases the start of its firmware: it stays in bootloader "
           "mode, also after switching it off and on, until a firmware is written. The bootloader, "
           "codeplug, settings and calibration are not touched."));
  QPushButton *autoButton = ask.addButton(tr("Switch Automatically"), QMessageBox::AcceptRole);
  QPushButton *manualButton = ask.addButton(tr("Use the Buttons"), QMessageBox::RejectRole);
  ask.addButton(QMessageBox::Cancel);
  ask.setDefaultButton(autoButton);
  ask.setEscapeButton(QMessageBox::Cancel);
  ask.exec();
  if (ask.clickedButton() == manualButton)
    return false;
  if (ask.clickedButton() != autoButton) {
    _cancelled = true;
    return false;
  }

  ErrorStack err;
  bool ok = runJob(this, tr("Confirm on the radio: press ENT..."), [&](const JobProgress &) {
    OpenRTXXModemInterface dev(port, err);
    if (! dev.isOpen())
      return false;
    bool res = dev.requestBootloader(isCancelled, err);
    dev.close();
    return res;
  }, &cancelled);
  // The radio may have confirmed just before the user cancelled: then it is in bootloader mode.
  _cancelled = (! ok) && cancelled;
  _switchedToBootloader = ok;
  if (! ok) {
    QMessageBox::warning(this, tr("Bootloader Mode Not Started"),
                         tr("The radio did not switch to bootloader mode.\n\n%1").arg(err.format()));
    return false;
  }
  return waitForDfu();
}

bool
FirmwareDialog::waitForDfu() {
  QElapsedTimer timer; timer.start();
  QProgressDialog wait(tr("Waiting for the radio in bootloader mode..."), tr("Cancel"), 0, 0, this);
  wait.setWindowModality(Qt::WindowModal);
  wait.setMinimumDuration(0);
  while (TyTFirmwareFlasher::detect().isEmpty()) {
    if (wait.wasCanceled()) {
      _cancelled = true;
      return false;
    }
    if (timer.elapsed() > 60000)
      return false;
    QApplication::processEvents(QEventLoop::AllEvents, 200);
    QThread::msleep(300);
  }
  return true;
}

bool
FirmwareDialog::waitForBootloader() {
  _cancelled = false;
  if (switchToBootloader())
    return true;
  if (_cancelled)
    return false;

  QMessageBox box(QMessageBox::Information, tr("Start Bootloader Mode"),
                  tr("Switch the radio off. Hold PTT and the button above it, then switch the radio "
                     "on. The LED blinks red and green. Connect it over USB and click OK.\n\n"
                     "DM-1701 (untested): the buttons may differ, see the manual of the radio."),
                  QMessageBox::Ok | QMessageBox::Cancel, this);
  if (QMessageBox::Ok != box.exec())
    return false;
  return waitForDfu();
}

void
FirmwareDialog::onStartBootloader() {
  if (! TyTFirmwareFlasher::detect().isEmpty()) {
    QMessageBox::information(this, tr("Bootloader Mode"), tr("The radio is already in bootloader mode."));
    return;
  }
  if (OpenRTXXModemInterface::detect().isEmpty()) {
    QMessageBox::information(
          this, tr("No Radio Found"),
          tr("No radio running OpenRTX was found. Switch the radio on normally and connect it "
             "over USB, or start bootloader mode with PTT and the button above it."));
    return;
  }
  _cancelled = _switchedToBootloader = false;
  if (switchToBootloader())
    QMessageBox::information(this, tr("Bootloader Mode"),
                             tr("The radio is in bootloader mode. Select a firmware and click "
                                "'Write to Radio...'."));
  else if (_cancelled)
    warnBootloaderMode();
  else
    QMessageBox::information(
          this, tr("Bootloader Mode"),
          tr("The firmware on the radio cannot switch to bootloader mode by itself (it needs a "
             "newer OpenRTX build). Start it with PTT and the button above it."));
}

bool
FirmwareDialog::writeToRadio(int idx) {
  if ((idx < 0) || (idx >= _library.entries().size()))
    return false;
  FirmwareLibrary::Entry entry = _library.entries().at(idx);
  if (FirmwareLibrary::Kind::Bootloader == entry.kind)
    return false;
  _switchedToBootloader = false;

  QByteArray data; QString error;
  TyTFirmware fw; ErrorStack err;
  if ((! _library.read(idx, data, &error)) || (! TyTFirmware::parse(data, fw, err)) || (! fw.check(err))) {
    QMessageBox::critical(this, tr("Cannot Write Firmware"), error.isEmpty() ? err.format() : error);
    return false;
  }
  switch (TyTFirmwareFlasher::firmwareKind(fw)) {
  case TyTFirmwareFlasher::FirmwareKind::OpenRTXMatching:
    break;
  case TyTFirmwareFlasher::FirmwareKind::OpenRTXOther:
    QMessageBox::critical(this, tr("Cannot Write Firmware"),
                          tr("This is an OpenRTX firmware for another radio, or its file is made "
                             "for another radio than the OpenRTX inside. Only firmware for the "
                             "MD-UV380/390, RT3S, MD-380/390 and DM-1701 can be written."));
    return false;
  case TyTFirmwareFlasher::FirmwareKind::Other:
    if (QMessageBox::Yes != QMessageBox::warning(
          this, tr("Not an OpenRTX Firmware"),
          tr("This file is not an OpenRTX firmware, e.g. the original TYT/Retevis/Baofeng "
             "firmware (file made for: %1). Only write it if it is made for exactly this radio "
             "(MD-UV380, MD-UV390 or RT3S with or without GPS, MD-380/390, or DM-1701). "
             "Afterwards qRTX can no longer access the radio.\n\nWrite it anyway?").arg(fw.modelName()),
          QMessageBox::Yes | QMessageBox::No, QMessageBox::No))
      return false;
    break;
  }
  if (OpenRTXXModemInterface::isUntestedPlatform(TyTFirmware::openrtxPlatform(fw.model()))) {
    if (QMessageBox::Yes != QMessageBox::warning(
          this, tr("%1: Untested").arg(fw.modelName()),
          tr("Writing firmware to the %1 has not been tested with qRTX yet. qRTX writes it the "
             "same way as radio_tool, and only if the radio in bootloader mode reports the name of "
             "this model. The bootloader itself is never written: if something goes wrong, the "
             "firmware can be written again, also with radio_tool.\n\n"
             "Continue?").arg(fw.modelName()),
          QMessageBox::Yes | QMessageBox::No, QMessageBox::No))
      return false;
  }

  // 1. What runs on the radio now. Keep it, or say plainly that it cannot be kept.
  QString radioIdent; bool ortxPort = false;
  // Ask every port with the USB ID of OpenRTX, other devices may share it.
  USBDeviceDescriptor radioPort;
  OpenRTXXModemInterface::findRadio(radioPort, radioIdent, 1000);
  ortxPort = radioPort.isValid();
  FirmwarePlan::Running running = FirmwarePlan::classify(
        radioIdent, ortxPort, ! OpenGD77Interface::detect().isEmpty(),
        ! TyTFirmwareFlasher::detect().isEmpty());
  logInfo() << "Firmware update: radio runs " << FirmwarePlan::runningName(running)
            << (radioIdent.isEmpty() ? QString() : (" ('" + radioIdent + "')")) << ".";

  // Battery: read while OpenRTX still runs, the bootloader cannot report it.
  BatteryCheck::Reading battery;
  if (FirmwarePlan::Running::OpenRTX == running)
    battery = BatteryGate::read(radioPort);
  if (! BatteryGate::confirm(this, battery, tr("Writing the firmware")))
    return false;

  QString fwIdent = FirmwarePlan::firmwareIdent(fw);
  QString planText;
  _expectOpenRTX = (FirmwarePlan::Running::OpenRTX == running);
  if (FirmwarePlan::Running::OpenRTX == running) {
    // OpenRTX over OpenRTX: update, or does the new one lose data or functions?
    FirmwarePlan::Check check = FirmwarePlan::compare(radioIdent, fwIdent);
    planText = FirmwarePlan::describe(check, radioIdent, fwIdent);
    if (FirmwarePlan::Update::OtherRadio == check.kind) {
      QMessageBox::critical(this, tr("Cannot Write Firmware"), planText);
      return false;
    }
    if ((FirmwarePlan::Update::LosesData == check.kind)
        || (FirmwarePlan::Update::LosesFunctions == check.kind)
        || (FirmwarePlan::Update::Unknown == check.kind)) {
      if (QMessageBox::Yes != QMessageBox::warning(
            this, (FirmwarePlan::Update::LosesData == check.kind)
                  ? tr("Data on the Radio Will Not Be Read") : tr("Check the New Firmware"),
            planText + "\n\n" + tr("Write it anyway?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No))
        return false;
    }
    _cancelled = false;
    if (! backupFirmware(true)) {
      // Cancelling the backup cancels the update.
      if (_cancelled)
        return false;
      if (QMessageBox::Yes != QMessageBox::warning(
            this, tr("No Backup of the Current Firmware"),
            tr("The firmware currently on the radio could not be saved. Without a backup you can "
               "only go back to a firmware file you have.\n\nContinue anyway?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No))
        return false;
    }
  } else {
    if (! keepForeignFirmware(int(running)))
      return false;
    planText = tr("On the radio now: %1. After the first start of OpenRTX qRTX saves the "
                  "complete memory of the radio, with its calibration.")
        .arg(FirmwarePlan::runningName(running));
  }

  // 2. Bootloader mode.
  if (! waitForBootloader()) {
    if (_cancelled)
      warnBootloaderMode();
    return false;
  }

  QList<USBDeviceDescriptor> found = TyTFirmwareFlasher::detect();
  if (found.isEmpty())
    return false;
  std::unique_ptr<TyTFirmwareFlasher> device(new TyTFirmwareFlasher(found.first(), err));
  QString openError = err.format();
  if ((! device->isOpen()) && UsbAccess::offerAfterBootloaderOpenFailure(this)) {
    // Driver or udev rules just installed: the radio is available again after a moment.
    QThread::msleep(2000);
    found = TyTFirmwareFlasher::detect();
    if (! found.isEmpty()) {
      ErrorStack retryErr;
      device.reset(new TyTFirmwareFlasher(found.first(), retryErr));
      openError = retryErr.format();
    }
  }
  if (! device->isOpen()) {
    QMessageBox::critical(this, tr("Cannot Write Firmware"),
                          tr("Cannot open the radio in bootloader mode.\n\n%1").arg(openError));
    return false;
  }
  TyTFirmwareFlasher &flasher = *device;

  // 3. Keep the bootloader (read only, must be the first request), then identify.
  QByteArray bootloader;
  if (flasher.readBootloader(bootloader, ErrorStack()))
    _library.add(bootloader, tr("TYT bootloader (bootloader mode)"),
                 FirmwareLibrary::Kind::Bootloader, tr("Read in bootloader mode"));
  QString radio = flasher.identify(err);
  if (! TyTFirmwareFlasher::isSupportedModel(radio)) {
    flasher.close();
    QMessageBox::critical(this, tr("Unsupported Radio"),
                          tr("The radio in bootloader mode reports '%1'. qRTX only writes firmware "
                             "to an MD-UV380, MD-UV390, RT3S, MD-380, MD-390 or DM-1701. Nothing was "
                             "written.")
                          .arg(radio.isEmpty() ? tr("nothing") : radio));
    return false;
  }
  if (! TyTFirmware::matchesBootloader(fw.model(), radio)) {
    flasher.close();
    QMessageBox::critical(this, tr("Wrong Firmware for This Radio"),
                          tr("The radio in bootloader mode reports '%1', the firmware file is made "
                             "for the %2. Nothing was written. Select the firmware for this radio.")
                          .arg(radio, fw.modelName()));
    return false;
  }

  // 4. Confirmation.
  QMessageBox confirm(QMessageBox::Warning, tr("Write Firmware"),
                      tr("Write this firmware to the radio?"),
                      QMessageBox::Cancel, this);
  confirm.setInformativeText(
        tr("Radio (bootloader): %1\n%7\nFirmware: %2\nType: %3\nSize: %4\nSHA-256: %5\n\n%6\n\n"
           "Do not disconnect or switch off the radio while writing. If writing fails, the radio "
           "stays in bootloader mode and the firmware can be written again.")
        .arg(radio).arg(entry.name).arg(fw.modelName()).arg(formatSize(fw.size())).arg(entry.sha256)
        .arg(planText).arg(BatteryGate::confirmLine(battery)));
  QPushButton *write = confirm.addButton(tr("Write Firmware"), QMessageBox::AcceptRole);
  confirm.setDefaultButton(QMessageBox::Cancel);
  confirm.exec();
  if (confirm.clickedButton() != write) {
    flasher.close();
    warnBootloaderMode();
    return false;
  }

  // 5. Write.
  bool ok = runJob(this, tr("Writing firmware..."), [&](const JobProgress &progress) {
    return flasher.write(fw, [&progress](qint64 done, qint64 total, const QString &what) {
      progress(int(done*100/qMax(qint64(1), total)), what);
    }, err);
  });
  if (! ok) {
    QMessageBox::critical(this, tr("Writing Firmware Failed"),
                          tr("%1\n\nThe radio is still in bootloader mode. Write the firmware "
                             "again, or the last firmware known to work.").arg(err.format()));
    return false;
  }
  flasher.reboot();
  flasher.close();

  bool openrtxNow = (TyTFirmwareFlasher::FirmwareKind::OpenRTXMatching == TyTFirmwareFlasher::firmwareKind(fw));
  if (openrtxNow && (FirmwarePlan::Running::OpenRTX != running)) {
    // First OpenRTX on this radio: the full backup (TYT data, calibration) comes before anything
    // is written. Kept as pending until it was made.
    _firstBackupWanted = true;
    Settings().setValue("firmware/firstBackupPending", true);
    if (waitForOpenRTX()) {
      QMessageBox::information(this, tr("Firmware Written"),
                               tr("OpenRTX runs. Next comes the backup of the complete memory of "
                                  "the radio (16 MB, with the calibration and the data of the "
                                  "previous firmware); you start it in the next window. "
                                  "Afterwards qRTX offers to remove that old data."));
    } else {
      QMessageBox::information(this, tr("Firmware Written"),
                               tr("The firmware was written. Switch the radio off and on again, "
                                  "connect it, then run Maintenance > Full Device Backup before "
                                  "anything else: it keeps the calibration and the data of the "
                                  "previous firmware."));
      _firstBackupWanted = false;
    }
    return true;
  }

  QMessageBox::information(this, tr("Firmware Written"),
                           tr("The firmware was written. Switch the radio off and on again.\n\n"
                              "If it works, mark it as working in the firmware library."));
  return true;
}

void
FirmwareDialog::warnBootloaderMode() {
  if (! _switchedToBootloader)
    return;
  QMessageBox::warning(this, tr("Radio in Bootloader Mode"),
                       tr("No firmware was written. The radio is already in bootloader mode and "
                          "stays there, also after switching it off and on, until a firmware is "
                          "written. Write one from Maintenance > Firmware Library when you are "
                          "ready."));
}

bool
FirmwareDialog::firstBackupWanted() const {
  return _firstBackupWanted;
}

bool
FirmwareDialog::keepForeignFirmware(int r) {
  FirmwarePlan::Running running = FirmwarePlan::Running(r);
  // Is the original firmware already in the library?
  bool haveVendor = false;
  for (int i=0; i<_library.entries().size(); i++) {
    const FirmwareLibrary::Entry &e = _library.entries().at(i);
    if (FirmwareLibrary::Kind::Bootloader == e.kind)
      continue;
    QByteArray data; TyTFirmware f;
    if (_library.read(i, data) && TyTFirmware::parse(data, f)
        && (TyTFirmwareFlasher::FirmwareKind::Other == TyTFirmwareFlasher::firmwareKind(f)))
      haveVendor = true;
  }

  while (true) {
    QMessageBox box(QMessageBox::Warning, tr("Keep the Current Firmware"),
                    tr("On the radio now: %1.").arg(FirmwarePlan::runningName(running)),
                    QMessageBox::Cancel, this);
    box.setInformativeText(
          tr("This firmware cannot be read from the radio: neither the TYT bootloader nor the "
             "original firmware give the program out over USB. To go back later you need the "
             "firmware file, e.g. from the manufacturer (TYT/Retevis download page for your "
             "model).\n\n"
             "Import it into the firmware library now. The memory of the radio (channels, "
             "contacts, calibration) is saved separately, as soon as OpenRTX runs.") +
          (haveVendor ? tr("\n\nThe library already holds a non-OpenRTX firmware.") : QString()));
    QPushButton *import = box.addButton(tr("Import Original Firmware..."), QMessageBox::ActionRole);
    QPushButton *without = box.addButton(haveVendor ? tr("Continue") : tr("Continue Without"),
                                         QMessageBox::DestructiveRole);
    box.setDefaultButton(import);
    box.exec();
    if (box.clickedButton() == import) {
      QString filename = QFileDialog::getOpenFileName(
            this, tr("Import Original Firmware"), QString(),
            tr("Firmware Files (*.bin *_wrap);;All Files (*)"));
      if (filename.isEmpty())
        continue;
      int idx = importFile(filename);
      if (idx >= 0) {
        haveVendor = true;
        updateList();
      }
      continue;
    }
    if (box.clickedButton() != without)
      return false;
    if (haveVendor)
      return true;
    return QMessageBox::Yes == QMessageBox::warning(
          this, tr("No Original Firmware"),
          tr("Without the original firmware file the radio cannot be returned to its original "
             "state by qRTX. Continue without it?"),
          QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
  }
}

bool
FirmwareDialog::waitForOpenRTX() {
  QElapsedTimer timer; timer.start();
  QProgressDialog wait(tr("Waiting for the radio to start OpenRTX. Switch it off and on again if "
                          "it does not restart by itself..."), tr("Later"), 0, 0, this);
  wait.setWindowModality(Qt::WindowModal);
  wait.setMinimumDuration(0);
  while (timer.elapsed() < 120000) {
    if (wait.wasCanceled())
      return false;
    USBDeviceDescriptor port; QString ident;
    if (OpenRTXXModemInterface::findRadio(port, ident, 1000)
        && (OpenRTXXModemInterface::Compatibility::Supported
            == OpenRTXXModemInterface::compatibility(ident)))
      return true;
    QApplication::processEvents(QEventLoop::AllEvents, 200);
    QThread::msleep(500);
  }
  return false;
}

void
FirmwareDialog::onWrite() {
  writeToRadio(selected());
}

void
FirmwareDialog::onMarkGood() {
  _library.setLastGood(selected());
}

void
FirmwareDialog::onExport() {
  int idx = selected();
  if (idx < 0)
    return;
  const FirmwareLibrary::Entry &e = _library.entries().at(idx);
  QString filename = QFileDialog::getSaveFileName(this, tr("Export Firmware"), e.file,
                                                  tr("Firmware Files (*.bin)"));
  if (filename.isEmpty())
    return;
  QFile::remove(filename);
  if (! QFile::copy(_library.path(e), filename))
    QMessageBox::critical(this, tr("Cannot Export Firmware"),
                          tr("Cannot write '%1'.").arg(filename));
}

void
FirmwareDialog::onRemove() {
  int idx = selected();
  if (idx < 0)
    return;
  if (QMessageBox::Yes != QMessageBox::question(
        this, tr("Remove Firmware"),
        tr("Remove '%1' from the library? The file is deleted.").arg(_library.entries().at(idx).name),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No))
    return;
  _library.remove(idx);
}
