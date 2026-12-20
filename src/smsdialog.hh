#ifndef SMSDIALOG_HH
#define SMSDIALOG_HH

#include <QDialog>
#include <QTimer>
#include <QElapsedTimer>
#include <QMap>
#include "usbdevice.hh"
#include "openrtx_sms.hh"

class Config;
class QComboBox;
class QPlainTextEdit;
class QPushButton;
class QLabel;
class QTreeWidget;
class OpenRTXXModemInterface;

/** M17 text messages (SMS) through the radio ("ORTX-SMS"): shows the messages on the radio
 * (received and sent, read only), sends new ones and follows their state.
 *
 * The radio sends on its current channel or VFO (must be M17) with its own callsign as sender,
 * like a message composed on the radio. Its message list is only loaded in M17 mode. A lost USB
 * connection is no reason to give up: the radio keeps the message and its state, qRTX finds the
 * radio again (also on another port) and asks. */
class SmsDialog: public QDialog
{
  Q_OBJECT

public:
  explicit SmsDialog(Config *config, QWidget *parent=nullptr);

protected slots:
  void send();
  void tick();
  void refresh();
  void checkNow();
  void updateCount();
  void replyTo();

protected:
  /** Finds the radio and checks that it can send messages. Shows a message if not. */
  bool findRadio(bool quiet);
  /** Opens the radio, finding it again if the port changed. nullptr if not reachable. */
  OpenRTXXModemInterface *open(QString &error);
  /** Asks the radio for the state of the last message. False if the radio cannot be reached. */
  bool askState(OpenRTXSms::State &state, QString &error);
  /** Reads the list of messages, their headers and the texts of new ones. @c text gets a summary
   * or why reading failed (radio not reachable, not in M17 mode). Touches no widget, so it can
   * run in a worker thread. */
  bool updateInbox(OpenRTXXModemInterface &dev, QString &text);
  /** Shows the messages read. */
  void showInbox();

protected:
  QTreeWidget *_list;
  QLabel *_inboxState;
  QPushButton *_refresh;
  QComboBox *_dest;
  QPlainTextEdit *_text;
  QLabel *_count;
  QPushButton *_send;
  QPushButton *_check;
  QLabel *_status;

  /** Port of the radio, found again if it changes (radio restarted, cable plugged again). */
  USBDeviceDescriptor _port;
  /** Messages read from the radio by sequence number, newest first in @c _order. */
  QMap<quint32, OpenRTXSms::Info> _inbox;
  QList<quint32> _order;
  int _unread = 0;

  QTimer _timer;
  int _ticks = 0;
  /** True while a message handed to the radio is followed. */
  bool _following = false;
  /** Time since the message was handed to the radio. */
  QElapsedTimer _since;
  /** Polls in a row that could not reach the radio. */
  int _failures = 0;
  /** Last state read of the message followed. */
  OpenRTXSms::State _last;
};

#endif // SMSDIALOG_HH
