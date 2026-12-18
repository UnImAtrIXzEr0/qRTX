#ifndef LASTHEARDVIEW_HH
#define LASTHEARDVIEW_HH

#include <QDialog>
#include "openrtx_lastheard.hh"
#include "usbdevice.hh"

class QPushButton;
class QLabel;
class QTreeWidget;

/** Shows the M17 Last Heard log of a radio running OpenRTX (see OpenRTXLastHeard), saves it as
 * CSV and clears it on the radio.
 *
 * Reading and clearing are single transfers: the radio restarts after each, like after every
 * transfer. Clearing writes the erased area through the protected write path ("ORTXSEG1"), so
 * nothing outside the log is touched, and reads it back to check. */
class LastHeardDialog: public QDialog
{
  Q_OBJECT

public:
  explicit LastHeardDialog(QWidget *parent=nullptr);

protected slots:
  void readFromRadio();
  void saveCsv();
  void clearOnRadio();

protected:
  /** Finds the radio and checks that its firmware keeps the log. */
  bool findRadio(USBDeviceDescriptor &port);
  void showEntries();

protected:
  QList<OpenRTXLastHeard::Entry> _entries;
  QPushButton *_read;
  QPushButton *_save;
  QPushButton *_clear;
  QLabel *_status;
  QTreeWidget *_list;
};

#endif // LASTHEARDVIEW_HH
