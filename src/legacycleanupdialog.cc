#include "legacycleanupdialog.hh"
#include "jobrunner.hh"
#include "openrtx_xmodem.hh"
#include "openrtx_uv390.hh"
#include "logger.hh"
#include "batterygate.hh"
#include <atomic>
#include <QVBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QDialogButtonBox>
#include <QTreeWidget>
#include <QHeaderView>
#include <QMessageBox>
#include <QProgressDialog>
#include <QElapsedTimer>
#include <QApplication>
#include <QThread>
#include <QLocale>
#include <QSettings>

const QString LegacyCleanupDialog::ConfirmWord = "CLEAN";

static QString
formatSize(qint64 size) {
  return QLocale().formattedDataSize(size, 1, QLocale::DataSizeTraditionalFormat);
}

/* Waits for a radio running OpenRTX on USB (it restarts after each transfer). */
static bool
waitForRadio(QWidget *parent, USBDeviceDescriptor &port, QString &ident) {
  QProgressDialog wait(QObject::tr("Waiting for the radio to restart..."), QObject::tr("Cancel"),
                       0, 0, parent);
  wait.setWindowModality(Qt::WindowModal);
  wait.setMinimumDuration(0);
  QElapsedTimer timer; timer.start();
  while (timer.elapsed() < 45000) {
    if (wait.wasCanceled())
      return false;
    // Ask every port: another device with the same USB ID must not be taken for the radio.
    foreach (const USBDeviceDescriptor &candidate, OpenRTXXModemInterface::detect()) {
      ErrorStack err;
      OpenRTXXModemInterface dev(candidate, err);
      if (! dev.isOpen())
        continue;
      QString id = dev.identify();
      dev.close();
      if (OpenRTXXModemInterface::Compatibility::Supported
          == OpenRTXXModemInterface::compatibility(id)) {
        port = candidate;
        ident = id;
        return true;
      }
    }
    for (int i=0; i<50; i++) {
      QApplication::processEvents(QEventLoop::AllEvents, 20);
      QThread::msleep(20);
    }
  }
  return false;
}

void
LegacyCleanupDialog::run(QWidget *parent) {
  if (QMessageBox::Ok != QMessageBox::question(
        parent, tr("Clean Up Legacy Data"),
        tr("This removes data the OpenRTX firmware no longer uses from the radio: the TyT "
           "codeplug, TyT channel leftovers and the TyT DMR user database.\n\n"
           "1. qRTX reads and saves a full device backup (16 MB and calibration). This takes a few "
           "minutes.\n"
           "2. You see what will be removed and confirm by typing %1.\n"
           "3. qRTX checks that the same radio is still connected, overwrites these areas "
           "and checks the result. The radio restarts a few times.\n\n"
           "The OpenRTX codeplug, the channels saved on the radio, the OpenRTX settings, the "
           "calibration and the firmware are not touched. Switch the radio on normally, connect it over USB and do not transmit.")
        .arg(ConfirmWord), QMessageBox::Ok | QMessageBox::Cancel))
    return;

  // 1. Find the radio and check that its firmware supports everything needed.
  USBDeviceDescriptor port; QString ident;
  if (OpenRTXXModemInterface::detect().isEmpty()) {
    QMessageBox::information(parent, tr("No Radio Found"),
                             tr("No radio running OpenRTX was found. Switch the radio on normally "
                                "and connect it over USB."));
    return;
  }
  // Ask every port with the radio's USB ID: other devices (e.g. a tinySA) use the same ID.
  OpenRTXXModemInterface::findRadio(port, ident);
  if (ident.isEmpty()) {
    QStringList asked;
    foreach (const USBDeviceDescriptor &p, OpenRTXXModemInterface::detect())
      asked.append(p.device().toString());
    QMessageBox::warning(parent, LegacyCleanupDialog::tr("No Answer from the Radio"),
                         LegacyCleanupDialog::tr("No radio answered on %1. Check that it is "
                            "switched on normally (not in bootloader mode, no menu open) and that "
                            "no other program uses the port, then try again. Details are in Help > "
                            "Log.").arg(asked.join(", ")));
    return;
  }
  QStringList caps = ident.split(' ', Qt::SkipEmptyParts);
  if ((! caps.contains("FULL")) || (! caps.contains("WL")) || (! caps.contains("RTXC"))) {
    QMessageBox::warning(parent, tr("Firmware Too Old"),
                         tr("The firmware on the radio does not support the clean-up (it needs a "
                            "full backup, protected write areas and the OpenRTX codeplug). Update "
                            "the firmware first.\n\nRadio: %1")
                         .arg(ident.isEmpty() ? tr("no answer") : ident));
    return;
  }
  // Same areas on every supported radio: the firmware keeps its codeplug at 0x110000 and its own data
  // from 0xFA0000, the calibration is in the security registers. The TyT codeplug of the MD-380/390
  // lies in the first area, the DM-1701 has the layout of the MD-UV3x0.
  const QString platform = OpenRTXXModemInterface::platformOf(ident);
  if (OpenRTXXModemInterface::isUntestedPlatform(platform)
      && (QMessageBox::Yes != QMessageBox::warning(
            parent, tr("Clean-Up Not Tested on This Radio"),
            tr("The clean-up has not been tested on a real radio of this type yet (%1). The areas "
               "follow from the memory layout in the firmware.\n\n"
               "First write your channels with qRTX and check on the radio that they are there. "
               "Keep the full device backup: it is then the only copy of the old data.\n\n"
               "Continue?").arg(OpenRTXXModemInterface::platformDisplayName(platform)),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No)))
    return;
  if (! BatteryGate::confirm(parent, BatteryGate::read(port), tr("The clean-up")))
    return;

  // 2. Full device backup, saved before anything else happens.
  QByteArray flash, secRegs; ErrorStack err;
  std::atomic<bool> cancelled(false);
  bool ok = runJob(parent, tr("Reading the full device backup..."),
                   [&](const JobProgress &progress) {
    OpenRTXXModemInterface dev(port, err);
    if (! dev.isOpen())
      return false;
    dev.setReadCancelled([&cancelled]() { return cancelled.load(); });
    bool res = dev.readFlash(flash, OpenRTXUV390::FlashSize,
                             [&progress](int p) { progress(p, QString()); }, 120000, err, &secRegs);
    dev.close();
    return res;
  }, &cancelled);
  if (cancelled)
    return;
  if (! ok) {
    QMessageBox::critical(parent, tr("Backup Failed"),
                          tr("The full device backup could not be read. Nothing was changed.\n\n%1")
                          .arg(err.format()));
    return;
  }
  QString backupFile = OpenRTXUV390::saveDeviceBackup(secRegs, flash);
  if (backupFile.isEmpty()) {
    QMessageBox::critical(parent, tr("Backup Failed"),
                          tr("The full device backup could not be saved. Nothing was changed."));
    return;
  }
  logInfo() << "Saved full device backup to '" << backupFile << "' before the clean-up.";

  // 3. Plan and preview
  // Sectors that kept their content in an earlier clean-up are not planned again on their own.
  QList<uint32_t> keep;
  foreach (const QString &s, QSettings().value("cleanup/unerasableSectors").toStringList()) {
    bool ok = false; uint32_t addr = s.toUInt(&ok, 16);
    if (ok) keep.append(addr);
  }
  if (! keep.isEmpty())
    logInfo() << "Clean-up ignores sectors that resisted an earlier erase: "
              << QSettings().value("cleanup/unerasableSectors").toStringList().join(", ") << ".";
  OpenRTXCleanup plan;
  if (! plan.plan(flash, keep, err)) {
    QMessageBox::warning(parent, tr("Clean-Up Not Possible"),
                         tr("%1\n\nThe full device backup was saved as\n%2")
                         .arg(err.format(), backupFile));
    return;
  }
  if (plan.ranges().isEmpty()) {
    QMessageBox::information(parent, tr("Nothing to Clean Up"),
                             tr("The radio holds no legacy data. The full device backup was saved "
                                "as\n%1").arg(backupFile));
    return;
  }
  LegacyCleanupDialog preview(plan, backupFile, parent);
  if (QDialog::Accepted != preview.exec())
    return;

  // 4. The radio restarts after the backup. Before anything is written, read the start of the
  // flash again: it must be the same radio (calibration) holding the same codeplug the plan was
  // made from, not another radio or one that changed in between.
  if (! waitForRadio(parent, port, ident)) {
    QMessageBox::warning(parent, tr("Radio Not Found"),
                         tr("The radio did not come back after the backup. Nothing was changed."));
    return;
  }
  QByteArray again, secRegsAgain;
  auto readStart = [&](QByteArray &image, QByteArray &regs) {
    return [&](const JobProgress &progress) {
      OpenRTXXModemInterface dev(port, err);
      if (! dev.isOpen())
        return false;
      bool res = dev.readFlash(image, plan.codeplugEnd(),
                               [&progress](int p) { progress(p, QString()); }, 30000, err, &regs);
      dev.close();
      return res;
    };
  };
  if (! runJob(parent, tr("Checking the radio..."), readStart(again, secRegsAgain))) {
    QMessageBox::critical(parent, tr("Clean-Up Not Started"),
                          tr("The radio could not be checked before writing. Nothing was changed.\n\n%1")
                          .arg(err.format()));
    return;
  }
  if (secRegs.isEmpty() || (secRegs != secRegsAgain) || (! plan.matchesBefore(flash, again))) {
    QMessageBox::critical(parent, tr("Clean-Up Not Started"),
                          tr("The radio connected now is not the one the backup was read from, or "
                             "its content changed since. Nothing was changed. Connect only the "
                             "radio to clean up and start again."));
    return;
  }

  // 5. Write.
  if (! waitForRadio(parent, port, ident)) {
    QMessageBox::warning(parent, tr("Radio Not Found"),
                         tr("The radio did not come back after the check. Nothing was changed."));
    return;
  }
  QList<OpenRTXXModemInterface::Segment> segments;
  foreach (const OpenRTXCleanup::Range &r, plan.ranges())
    segments.append(OpenRTXXModemInterface::Segment(r.first, QByteArray(r.second, char(0xff))));
  ok = runJob(parent, tr("Removing legacy data..."), [&](const JobProgress &progress) {
    OpenRTXXModemInterface dev(port, err);
    if (! dev.isOpen())
      return false;
    bool res = dev.writeFlash(segments, [&progress](int p) { progress(p, QString()); }, 120000, err);
    dev.close();
    return res;
  });
  if (! ok) {
    QMessageBox::critical(parent, tr("Clean-Up Failed"),
                          tr("Writing to the radio failed. The areas being written may be partly "
                             "erased; the OpenRTX codeplug and settings are not affected. The "
                             "full device backup is\n%1\n\n%2").arg(backupFile, err.format()));
    return;
  }

  // 6. Read the start of the flash once more: the OpenRTX codeplug must be unchanged.
  QByteArray after, secRegsAfter;
  if ((! waitForRadio(parent, port, ident))
      || (! runJob(parent, tr("Checking the result..."), readStart(after, secRegsAfter)))) {
    QMessageBox::warning(parent, tr("Clean-Up Not Checked"),
                         tr("The legacy data were removed, but the radio could not be read "
                            "afterwards to check the result. Read the codeplug from the radio to "
                            "see that it is complete. The full device backup from before is\n%1")
                         .arg(backupFile));
    return;
  }
  QList<uint32_t> unerased;
  if (! plan.matchesAfter(flash, after, &unerased)) {
    QMessageBox::critical(parent, tr("Clean-Up Check Failed"),
                          tr("After the clean-up the radio does not hold what was expected: the "
                             "OpenRTX codeplug changed or data were not erased. Read the codeplug "
                             "from the radio and write it again if channels are missing. The full "
                             "device backup from before is\n%1").arg(backupFile));
    return;
  }

  if (! unerased.isEmpty()) {
    // The flash kept these sectors as they were (seen on an MD-UV380 at 0x2F000). OpenRTX does
    // not use them; remember them so that the next clean-up does not try again.
    QStringList list = QSettings().value("cleanup/unerasableSectors").toStringList();
    QStringList names;
    foreach (uint32_t addr, unerased) {
      QString hex = QString::number(addr, 16).toUpper();
      names.append(hex + "h");
      if (! list.contains(hex))
        list.append(hex);
    }
    QSettings().setValue("cleanup/unerasableSectors", list);
    logWarn() << "Clean-up: " << unerased.size() << " sector(s) kept their content after the "
              << "erase: " << names.join(", ") << ". The OpenRTX codeplug is unchanged.";
    QMessageBox::information(parent, tr("Clean-Up Done"),
                             tr("The legacy data were removed, except %n sector(s) of 4 kB that "
                                "the flash kept as they were (%1). OpenRTX does not use them, the "
                                "radio works normally, and the next clean-up leaves them alone. "
                                "The OpenRTX codeplug is unchanged. The radio restarts.\n\nThe "
                                "full device backup from before is\n%2", "", unerased.size())
                             .arg(names.join(", "), backupFile));
    return;
  }

  QMessageBox::information(parent, tr("Clean-Up Done"),
                           tr("%1 of legacy data were removed. The radio restarts.\n\nThe full "
                              "device backup from before is\n%2")
                           .arg(formatSize(plan.total()), backupFile));
}


LegacyCleanupDialog::LegacyCleanupDialog(const OpenRTXCleanup &plan, const QString &backupFile,
                                         QWidget *parent)
  : QDialog(parent)
{
  setWindowTitle(tr("Clean Up Legacy Data"));
  resize(620, 360);
  auto layout = new QVBoxLayout(this);

  auto intro = new QLabel(tr("The full device backup was saved as<br><code>%1</code><br><br>"
                             "These areas still hold data from the TyT firmware and will be "
                             "erased:").arg(backupFile.toHtmlEscaped()));
  intro->setWordWrap(true);
  intro->setTextInteractionFlags(Qt::TextSelectableByMouse);
  layout->addWidget(intro);

  auto list = new QTreeWidget();
  list->setRootIsDecorated(false);
  list->setHeaderLabels({tr("Area"), tr("Address"), tr("Data found")});
  list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
  list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  list->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
  foreach (const OpenRTXCleanup::Area &a, plan.areas()) {
    list->addTopLevelItem(new QTreeWidgetItem({
      a.name, QString("%1h - %2h").arg(a.start, 6, 16, QChar('0')).arg(a.end-1, 6, 16, QChar('0')).toUpper(),
      a.used ? formatSize(a.used) : tr("empty")}));
  }
  layout->addWidget(list, 1);

  auto keep = new QLabel(tr("Not touched: the OpenRTX codeplug, the channels saved on the radio "
                            "(device memory, FA0000h - FAFFFFh), the OpenRTX settings, the "
                            "calibration and the firmware. %1 in %2 ranges are written.")
                         .arg(formatSize(plan.total())).arg(plan.ranges().size()));
  keep->setWordWrap(true);
  layout->addWidget(keep);

  auto confirmLabel = new QLabel(tr("Type %1 to confirm:").arg(ConfirmWord));
  layout->addWidget(confirmLabel);
  _confirm = new QLineEdit();
  _confirm->setPlaceholderText(ConfirmWord);
  layout->addWidget(_confirm);

  auto box = new QDialogButtonBox(QDialogButtonBox::Cancel);
  _cleanButton = box->addButton(tr("Erase Legacy Data"), QDialogButtonBox::DestructiveRole);
  _cleanButton->setEnabled(false);
  layout->addWidget(box);

  connect(_confirm, &QLineEdit::textChanged, this, [this](const QString &text) {
    _cleanButton->setEnabled(ConfirmWord == text.trimmed());
  });
  connect(_cleanButton, &QPushButton::clicked, this, &QDialog::accept);
  connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
  box->button(QDialogButtonBox::Cancel)->setDefault(true);
}
