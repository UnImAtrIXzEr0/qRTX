#ifndef M17CHATVIEW_HH
#define M17CHATVIEW_HH

#include <QDateTime>
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QMap>
#include <QTimer>
#include <QWidget>
#include "openrtx_chat.hh"

class Config;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QPlainTextEdit;
class QPushButton;

/** M17 text messages (SMS) as a chat: the conversations on the left, the messages of the selected
 * one as bubbles, received and sent, and a field to answer.
 *
 * The messages come from the radio ("ORTX-SMS"), which receives and sends them on its current M17
 * channel or VFO with its own callsign. It keeps 32 of them, qRTX keeps the history in a file
 * (see OpenRTXChat). All access to the radio happens in a worker thread and gives way to other
 * windows. */
class M17ChatView: public QWidget
{
  Q_OBJECT

public:
  explicit M17ChatView(Config *config, QWidget *parent=nullptr);
  ~M17ChatView();

  /** Sets the port of the connected radio, empty if there is none, and its identification. */
  void setRadio(const QString &port, const QString &ident);
  /** Number of messages not seen yet. */
  int unread() const;
  /** File with the history. */
  static QString historyFile();

public slots:
  /** Asks for a callsign and opens the conversation with it. */
  void newMessage();

signals:
  void unreadChanged(int count);

protected slots:
  void tick();
  void send();
  void polled();
  void sent();
  void updateInput();
  void conversationSelected();
  void messageMenu(const QPoint &pos);
  void removeConversation();
  void removeAll();
  /** The radio has deleted its messages, or failed to. */
  void removed();

protected:
  void showEvent(QShowEvent *event) override;
  bool eventFilter(QObject *object, QEvent *event) override;

  void load();
  void save();
  /** Reads the messages of the radio in the background, unless that is running already. */
  void startPoll();
  /** Takes over the state of the message being sent. */
  void applyState(const OpenRTXSms::State &state);
  void openConversation(const QString &key);
  /** Asks whether to delete these messages, here only or on the radio too, and does it. */
  void askRemove(const QString &title, const QString &question, const QList<quint32> &ids);
  /** Deletes messages here and shows what is left. */
  void removeHere(const QList<quint32> &ids);
  /** Remembers where the new messages of the open conversation start. */
  void findFirstNew();
  /** The user can see the open conversation. */
  bool watching() const;
  void showAll();
  void showConversations();
  void showMessages();
  void showRadio();
  /** Name of a callsign in the codeplug, empty if it has none. */
  QString contactName(const QString &key) const;

protected:
  Config *_config;
  OpenRTXChat _chat;
  /** False if the file could not be read: it is not overwritten then. */
  bool _canSave = true;

  QListWidget *_conversations;
  QListWidget *_messages;
  QLabel *_title, *_subtitle, *_radio, *_hint, *_count;
  QPlainTextEdit *_text;
  QPushButton *_send, *_remove;
  QAction *_removeConversation, *_removeAll;

  /** The open conversation. */
  QString _key;
  /** The open conversation was not chosen by the user nor found in the history. */
  bool _startKey = false;
  /** Conversations started with "New Message" that have no message yet. */
  QStringList _started;
  /** Texts not sent yet, by conversation. */
  QMap<QString, QString> _drafts;
  /** First message that was new when the conversation was opened, 0 if there was none. */
  quint32 _firstNew = 0;

  QString _port;
  bool _canSms = false;
  /** The firmware can delete messages for qRTX. */
  bool _canDelete = false;
  OpenRTXChatLink::Cache _cache;
  OpenRTXChatLink::Result _result = OpenRTXChatLink::Result::GaveWay;
  QString _error;
  int _failures = 0;
  /** The port changed while the radio was asked: the answer is outdated. */
  bool _outdated = false;

  QTimer _timer;
  QElapsedTimer _sincePoll, _sinceFull, _sinceSend;
  QFutureWatcher<OpenRTXChatLink::Poll> _poll;
  QFutureWatcher<OpenRTXChatLink::Sent> _sending;
  QFutureWatcher<OpenRTXChatLink::Removed> _removing;
  /** Messages being deleted, here once the radio is done with them. */
  /** Messages being deleted and their numbers on the radio when it was asked to, 0 for none.
   * The radio may have renumbered them by the time the answer is here. */
  QMap<quint32, unsigned> _removeIds;
  /** Message handed to the radio last while it is followed, else 0. */
  quint32 _follow = 0;
  /** Conversation and text being handed to the radio. */
  QString _sendKey, _sendText;
};

#endif // M17CHATVIEW_HH
