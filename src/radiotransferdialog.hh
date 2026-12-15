#ifndef RADIOTRANSFERDIALOG_HH
#define RADIOTRANSFERDIALOG_HH

#include <QDialog>

class Radio;
class QLabel;
class QProgressBar;

/** Shows a codeplug transfer (read, write, full backup) prominently: what happens right now, a
 * large progress bar and a warning not to disconnect the radio. It cannot be closed by the user;
 * the application closes it when the transfer ends. */
class RadioTransferDialog: public QDialog
{
  Q_OBJECT

public:
  RadioTransferDialog(const QString &title, Radio *radio, QWidget *parent=nullptr);

  /** Closes the dialog (transfer finished or failed). */
  void finish();

protected slots:
  void onProgress(int percent);
  void onStatus(const QString &text);

protected:
  void keyPressEvent(class QKeyEvent *event) override;
  void closeEvent(class QCloseEvent *event) override;
  void reject() override;

protected:
  QLabel *_step;
  QProgressBar *_bar;
  bool _finished = false;
};

#endif // RADIOTRANSFERDIALOG_HH
