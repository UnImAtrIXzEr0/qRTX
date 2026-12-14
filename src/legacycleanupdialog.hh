#ifndef LEGACYCLEANUPDIALOG_HH
#define LEGACYCLEANUPDIALOG_HH

#include <QDialog>
#include "openrtx_cleanup.hh"

class QLineEdit;
class QPushButton;

/** Removes data the OpenRTX firmware no longer uses (TyT codeplug, TyT channel leftovers, TyT DMR
 * user database) from the flash of an MD-UV3x0 / RT3S.
 *
 * Steps: full device backup (16 MB and calibration, saved first), preview of what is removed,
 * confirmation by typing CLEAN, then the areas are overwritten with 0xFF through the normal
 * restore path of the firmware. The OpenRTX codeplug, the OpenRTX settings, the calibration and
 * the firmware are never touched. See @c OpenRTXCleanup. */
class LegacyCleanupDialog: public QDialog
{
  Q_OBJECT

public:
  /** The confirmation word. */
  static const QString ConfirmWord;

  /** Runs the whole clean-up, asking the user at each step. */
  static void run(QWidget *parent);

protected:
  /** Preview dialog for a plan and the backup file. */
  LegacyCleanupDialog(const OpenRTXCleanup &plan, const QString &backupFile, QWidget *parent);

protected:
  QLineEdit *_confirm;
  QPushButton *_cleanButton;
};

#endif // LEGACYCLEANUPDIALOG_HH
