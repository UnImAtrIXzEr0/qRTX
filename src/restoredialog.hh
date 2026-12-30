#ifndef RESTOREDIALOG_HH
#define RESTOREDIALOG_HH

#include <QDialog>
#include "openrtx_restore.hh"

class QPushButton;
class QTreeWidget;

/** Writes a full device backup back to the radio it was read from.
 *
 * Steps: choose the backup, save the current state of the radio as a new full backup, check by the
 * calibration that the backup belongs to this radio, choose the areas, write what differs and
 * compare the result. See @c OpenRTXRestore. */
class RestoreDialog: public QDialog
{
  Q_OBJECT

public:
  /** Runs the whole restore, asking the user at each step. */
  static void run(QWidget *parent);

  /** Lists the areas of a plan to choose from. */
  RestoreDialog(const OpenRTXRestore &plan, const QString &source, const QString &saved,
                QWidget *parent=nullptr);

  /** Indices of the chosen areas. */
  QList<int> selected() const;

protected:
  QTreeWidget *_list;
  QPushButton *_restore;
};

#endif // RESTOREDIALOG_HH
