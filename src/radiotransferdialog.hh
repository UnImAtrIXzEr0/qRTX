#ifndef RADIOTRANSFERDIALOG_HH
#define RADIOTRANSFERDIALOG_HH

#include <QDialog>
#include <QPointer>
#include "radio.hh"

class QLabel;
class QProgressBar;

/** Shows a codeplug transfer (read, write, full backup) prominently: what happens right now, a
 * large progress bar and a warning not to disconnect the radio.
 *
 * Reading can be cancelled with the Cancel button, Esc or by closing the window: the radio is
 * asked to stop and the dialog stays until it has. Writing cannot be cancelled, the dialog then
 * has no Cancel button and cannot be closed. The application closes it when the transfer ends. */
class RadioTransferDialog: public QDialog
{
  Q_OBJECT

public:
  /** @c reading: the transfer only reads from the radio and may be cancelled. */
  RadioTransferDialog(const QString &title, Radio *radio, bool reading, QWidget *parent=nullptr);

  /** Closes the dialog (transfer finished or failed). */
  void finish();

protected slots:
  void onProgress(int percent);
  void onStatus(const QString &text);
  void cancel();

protected:
  void closeEvent(class QCloseEvent *event) override;
  void reject() override;

protected:
  QLabel *_step;
  QProgressBar *_bar;
  QPointer<Radio> _radio;
  /** Only if the transfer can be cancelled. */
  class QPushButton *_cancel = nullptr;
  bool _cancelling = false;
  bool _finished = false;
};

#endif // RADIOTRANSFERDIALOG_HH
