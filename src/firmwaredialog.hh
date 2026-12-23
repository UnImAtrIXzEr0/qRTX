#ifndef FIRMWAREDIALOG_HH
#define FIRMWAREDIALOG_HH

#include <QDialog>
#include "firmwarelibrary.hh"

class QTreeWidget;
class QPushButton;
class QLabel;

/** Firmware library and firmware update for the MD-UV3x0 / RT3S running OpenRTX.
 *
 * Lists the stored firmware images, backs up the firmware of a radio running OpenRTX, imports
 * firmware files and writes a selected firmware to a radio in bootloader mode. Before writing,
 * the current firmware is backed up automatically if the radio runs OpenRTX. */
class FirmwareDialog: public QDialog
{
  Q_OBJECT

public:
  /** Constructor. */
  explicit FirmwareDialog(QWidget *parent=nullptr);

  /** Imports a firmware file into the library. Returns the index or -1. */
  int importFile(const QString &filename);
  /** Checks a firmware image (TYT container, or raw image for 0x0800C000 after asking) and adds
   * it to the library. Returns the index or -1. */
  int importData(const QByteArray &data, const QString &name, const QString &origin,
                 FirmwareLibrary::Kind kind=FirmwareLibrary::Kind::Imported);
  /** Runs the complete update with the given library entry: backup of the current firmware,
   * bootloader mode, checks, confirmation, writing. */
  bool writeToRadio(int idx);
  /** @c true after OpenRTX was written over another firmware: the full device backup (with the
   * calibration) is due as soon as OpenRTX runs, before anything else is written. */
  bool firstBackupWanted() const;

public slots:
  /** Reads the firmware of a radio running OpenRTX into the library. */
  bool backupFirmware(bool beforeUpdate=false);

protected slots:
  void onImport();
  void onDownload();
  void onWrite();
  void onStartBootloader();
  void onMarkGood();
  void onExport();
  void onRemove();
  void onSelectionChanged();
  void updateList();

protected:
  /** Index of the selected entry or -1. */
  int selected() const;
  /** Waits for a radio in bootloader mode, asking the user to start it. */
  bool waitForBootloader();
  /** Switches a radio running OpenRTX to bootloader mode over USB, if its firmware can. Returns
   * false if not possible or refused; sets _cancelled if the user cancelled. */
  bool switchToBootloader();
  /** After a cancelled update: tells the user that the radio stays in bootloader mode, if qRTX
   * switched it there. */
  void warnBootloaderMode();
  /** Waits up to 60 s for a radio in bootloader mode; sets _cancelled if the user cancelled. */
  bool waitForDfu();
  /** Another firmware runs (or none was found): its program cannot be read. Asks for the original
   * firmware file or an explicit "continue without". Returns false to stop. */
  bool keepForeignFirmware(int running);
  /** After OpenRTX was written over another firmware: waits for it to start. */
  bool waitForOpenRTX();

protected:
  FirmwareLibrary _library;
  QTreeWidget *_list;
  bool _cancelled = false;
  /** The radio was switched to bootloader mode by qRTX: its firmware no longer starts. */
  bool _switchedToBootloader = false;
  bool _firstBackupWanted = false;
  /** The radio ran OpenRTX a moment ago (e.g. before the firmware backup, after which it
   * restarts): wait for it instead of giving up when its port is gone for a moment. */
  bool _expectOpenRTX = false;
  QPushButton *_writeButton, *_markButton, *_exportButton, *_removeButton;
};

#endif // FIRMWAREDIALOG_HH
