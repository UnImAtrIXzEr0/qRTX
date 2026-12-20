#ifndef SMSDIALOG_HH
#define SMSDIALOG_HH

#include <QDialog>
#include <QTimer>
#include <QElapsedTimer>
#include "usbdevice.hh"
#include "openrtx_sms.hh"

class Config;
class QComboBox;
class QPlainTextEdit;
class QPushButton;
class QLabel;
class QTreeWidget;
class QTreeWidgetItem;

/** Sends M17 text messages (SMS) through the radio ("ORTX-SMS") and follows their state.
 *
 * The radio sends on its current channel or VFO (must be M17) with its own callsign as sender,
 * like a message composed on the radio; the message also appears in the radio's message list.
 * The list shows the messages sent in this window. A lost USB connection is no reason to give
 * up: the radio keeps the message and its state, qRTX finds the radio again and asks. */
class SmsDialog: public QDialog
{
  Q_OBJECT

public:
  explicit SmsDialog(Config *config, QWidget *parent=nullptr);

protected slots:
  void send();
  void poll();
  void checkNow();
  void updateCount();

protected:
  /** Finds the radio and checks that it can send messages. Shows a message if not. */
  bool findRadio(bool quiet);
  /** Asks the radio for the state of the last message. False if the radio cannot be reached. */
  bool askState(OpenRTXSms::State &state, QString &error);
  /** Shows @c text as state of the last message. */
  void setLastState(const QString &text);

protected:
  QComboBox *_dest;
  QPlainTextEdit *_text;
  QLabel *_count;
  QPushButton *_send;
  QPushButton *_check;
  QTreeWidget *_list;
  QLabel *_status;

  /** Port of the radio, found again if it changes (radio restarted, cable plugged again). */
  USBDeviceDescriptor _port;
  /** Row of the message whose state is followed, nullptr if none. */
  QTreeWidgetItem *_current = nullptr;
  QTimer _timer;
  /** Time since the message was handed to the radio. */
  QElapsedTimer _since;
  /** Polls in a row that could not reach the radio. */
  int _failures = 0;
  /** Last state read, to wait for an echo after "sent". */
  OpenRTXSms::State _last;
};

#endif // SMSDIALOG_HH
