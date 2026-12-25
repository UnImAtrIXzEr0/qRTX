#include "restoredialog.hh"
#include "batterygate.hh"
#include "jobrunner.hh"
#include "logger.hh"
#include "openrtx_uv390.hh"
#include "openrtx_xmodem.hh"

#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <atomic>
#include <memory>

static QString
formatSize(qint64 size) {
  return QLocale().formattedDataSize(size, 1, QLocale::DataSizeTraditionalFormat);
}

/** Connects to the radio and reads the start of its flash and its calibration. */
static bool
readRadio(QByteArray &flash, QByteArray &secRegs, qint64 size, const JobProgress &progress,
          const std::function<bool()> &cancelled, const ErrorStack &err) {
  std::unique_ptr<OpenRTXXModemInterface> dev(
        OpenRTXXModemInterface::connectRadio(45000, cancelled, err));
  if (! dev)
    return false;
  dev->setReadCancelled(cancelled);
  return dev->readFlash(flash, size, [&progress](int p) { progress(p, QString()); }, 30000, err,
                        &secRegs);
}

void
RestoreDialog::run(QWidget *parent) {
  // 1. The backup
  const QString source = QFileDialog::getOpenFileName(
        parent, tr("Restore Device Backup"), OpenRTXUV390::backupDirectory(),
        tr("Full device backups (*.ortxdev)"));
  if (source.isEmpty())
    return;
  QByteArray backup, backupRegs; ErrorStack err;
  if (! OpenRTXRestore::readBackup(source, backupRegs, backup, err)) {
    QMessageBox::critical(parent, tr("Cannot Read the Backup"), err.format());
    return;
  }

  // 2. The radio
  USBDeviceDescriptor port; QString ident;
  OpenRTXXModemInterface::findRadio(port, ident);
  if (ident.isEmpty()) {
    QMessageBox::information(parent, tr("No Radio Found"),
                             tr("No radio running OpenRTX was found. Switch the radio on normally "
                                "and connect it over USB."));
    return;
  }
  const QStringList caps = ident.split(' ', Qt::SkipEmptyParts);
  if ((OpenRTXXModemInterface::Compatibility::Supported
       != OpenRTXXModemInterface::compatibility(ident)) || (! caps.contains("FULL"))) {
    QMessageBox::warning(parent, tr("Firmware Too Old"),
                         tr("The firmware on the radio does not support restoring a backup. Update "
                            "the firmware first.\n\nRadio: %1").arg(ident));
    return;
  }
  if (! BatteryGate::confirm(parent, BatteryGate::read(port), tr("Restoring a backup")))
    return;

  // 3. Save what is on the radio now. It is needed for the comparison as well.
  QByteArray radio, radioRegs;
  std::atomic<bool> cancelled(false);
  bool ok = runJob(parent, tr("Saving the current state of the radio..."),
                   [&](const JobProgress &progress) {
    return readRadio(radio, radioRegs, OpenRTXUV390::FlashSize, progress,
                     [&cancelled]() { return cancelled.load(); }, err);
  }, &cancelled);
  if (cancelled)
    return;
  if (! ok) {
    QMessageBox::critical(parent, tr("Backup Failed"),
                          tr("The radio could not be read. Nothing was changed.\n\n%1")
                          .arg(err.format()));
    return;
  }
  OpenRTXRestore plan;
  if (! plan.plan(backupRegs, backup, radioRegs, radio, err)) {
    QMessageBox::critical(parent, tr("Cannot Restore This Backup"),
                          tr("%1\n\nNothing was changed.").arg(err.format()));
    return;
  }
  uint32_t different = 0;
  foreach (const OpenRTXRestore::Area &a, plan.areas())
    different += a.different;
  if (0 == different) {
    QMessageBox::information(parent, tr("Nothing to Restore"),
                             tr("The radio already holds the data of this backup."));
    return;
  }
  const QString saved = OpenRTXUV390::saveDeviceBackup(radioRegs, radio);
  if (saved.isEmpty()) {
    QMessageBox::critical(parent, tr("Backup Failed"),
                          tr("The current state of the radio could not be saved. Nothing was "
                             "changed."));
    return;
  }

  // 4. Choose the areas
  RestoreDialog dialog(plan, source, saved, parent);
  if (QDialog::Accepted != dialog.exec())
    return;
  const QList<OpenRTXRestore::Range> ranges = plan.ranges(dialog.selected());
  if (ranges.isEmpty())
    return;
  const uint32_t end = ranges.last().first + ranges.last().second;

  // 5. The radio restarted after the read: make sure that it is still the same one, then write.
  QList<OpenRTXXModemInterface::Segment> segments;
  foreach (const OpenRTXRestore::Range &r, ranges)
    segments.append(OpenRTXXModemInterface::Segment(r.first, backup.mid(r.first, r.second)));
  bool started = false;
  auto never = []() { return false; };
  ok = runJob(parent, tr("Restoring the backup..."), [&](const JobProgress &progress) {
    QByteArray start, regs;
    if (! readRadio(start, regs, OpenRTXRestore::SectorSize, [](int, const QString &) {}, never,
                    err))
      return false;
    if (regs != radioRegs) {
      errMsg(err) << "Another radio is connected now.";
      return false;
    }
    std::unique_ptr<OpenRTXXModemInterface> dev(
          OpenRTXXModemInterface::connectRadio(45000, never, err));
    if (! dev)
      return false;
    started = true;
    return dev->writeFlash(segments, [&progress](int p) { progress(p, QString()); }, 120000, err);
  });
  if (! ok) {
    QMessageBox::critical(parent, tr("Restore Failed"),
                          started
                          ? tr("Writing to the radio failed, the chosen areas may be incomplete. "
                               "Settings, calibration and firmware are not affected. Start the "
                               "restore again. The state from before is saved as\n%1\n\n%2")
                            .arg(saved, err.format())
                          : tr("Nothing was changed.\n\n%1").arg(err.format()));
    return;
  }

  // 6. Read back and compare
  QByteArray after, regs; QList<uint32_t> unchanged;
  if (! runJob(parent, tr("Checking the result..."), [&](const JobProgress &progress) {
        return readRadio(after, regs, end, progress, never, err); })) {
    QMessageBox::warning(parent, tr("Restore Not Checked"),
                         tr("The backup was written, but the radio could not be read afterwards to "
                            "check the result.\n\n%1").arg(err.format()));
    return;
  }
  if (! plan.matchesAfter(ranges, after, unchanged)) {
    QMessageBox::critical(parent, tr("Restore Check Failed"),
                          tr("After writing, the radio does not hold the data of the backup. Start "
                             "the restore again. The state from before is saved as\n%1")
                          .arg(saved));
    return;
  }
  if (! unchanged.isEmpty()) {
    QStringList names;
    foreach (uint32_t addr, unchanged)
      names.append(QString("%1h").arg(addr, 6, 16, QChar('0')).toUpper());
    logWarn() << "Restore: sectors not written: " << names.join(", ") << ".";
    QMessageBox::warning(parent, tr("Backup Partly Restored"),
                         tr("%n sector(s) of 4 kB kept their old content, everything else was "
                            "restored. Details are in Help > Log.", "", unchanged.size()));
    return;
  }
  logInfo() << "Restored '" << source << "'.";
  QMessageBox::information(parent, tr("Backup Restored"),
                           tr("The backup was restored and checked. Read the codeplug from the "
                              "radio before you change it.\n\nThe state from before is saved "
                              "as\n%1").arg(saved));
}


RestoreDialog::RestoreDialog(const OpenRTXRestore &plan, const QString &source,
                             const QString &saved, QWidget *parent)
  : QDialog(parent)
{
  setWindowTitle(tr("Restore Device Backup"));
  resize(680, 380);
  auto layout = new QVBoxLayout(this);
  auto intro = new QLabel(tr("Backup: <code>%1</code><br>It belongs to the connected radio. The "
                             "current state of the radio was saved as <code>%2</code>.<br><br>"
                             "Choose what to restore. Only the data that differ are written:")
                          .arg(QDir::toNativeSeparators(source).toHtmlEscaped(),
                               QDir::toNativeSeparators(saved).toHtmlEscaped()));
  intro->setWordWrap(true);
  intro->setTextInteractionFlags(Qt::TextSelectableByMouse);
  layout->addWidget(intro);

  _list = new QTreeWidget();
  _list->setObjectName("areas");
  _list->setRootIsDecorated(false);
  _list->setHeaderLabels({tr("Area"), tr("Different")});
  _list->header()->setStretchLastSection(false);
  _list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
  _list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  foreach (const OpenRTXRestore::Area &a, plan.areas()) {
    auto item = new QTreeWidgetItem({ a.name, a.different ? formatSize(a.different) : tr("same") });
    item->setCheckState(0, a.different ? Qt::Checked : Qt::Unchecked);
    item->setDisabled(0 == a.different);
    _list->addTopLevelItem(item);
  }
  layout->addWidget(_list, 1);

  auto note = new QLabel(tr("Not restored: OpenRTX settings, calibration, bootloader and firmware. "
                            "Channels written since the backup are lost in the chosen areas."));
  note->setWordWrap(true);
  layout->addWidget(note);

  auto box = new QDialogButtonBox(QDialogButtonBox::Cancel);
  _restore = box->addButton(tr("Restore"), QDialogButtonBox::DestructiveRole);
  _restore->setObjectName("restore");
  layout->addWidget(box);
  connect(_list, &QTreeWidget::itemChanged, this,
          [this]() { _restore->setEnabled(! selected().isEmpty()); });
  connect(_restore, &QPushButton::clicked, this, &QDialog::accept);
  connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
  box->button(QDialogButtonBox::Cancel)->setDefault(true);
}

QList<int>
RestoreDialog::selected() const {
  QList<int> areas;
  for (int i=0; i<_list->topLevelItemCount(); i++)
    if (Qt::Checked == _list->topLevelItem(i)->checkState(0))
      areas.append(i);
  return areas;
}
