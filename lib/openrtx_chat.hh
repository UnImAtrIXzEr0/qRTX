#ifndef OPENRTX_CHAT_HH
#define OPENRTX_CHAT_HH

#include <QDateTime>
#include <QList>
#include <QMap>
#include <QString>
#include "openrtx_sms.hh"

/** History of M17 text messages, grouped into conversations.
 *
 * The radio keeps at most 32 messages, received and sent, and numbers them anew whenever it loads
 * its list. This history takes over what the radio lists (@c merge), recognises messages it has
 * already, and keeps them on the computer. It is stored as JSON.
 *
 * Messages stay in the order in which the radio got them, not sorted by time: its clock may be
 * wrong or not set. */
class OpenRTXChat
{
public:
  /** A message of the history. */
  struct Message {
    /** Identifies the message within this history, never 0. */
    quint32 id = 0;
    bool outgoing = false;
    QString sender, recipient, via, text;
    /** received, queued, sending, sent, failed, echoed or unknown. */
    QString status;
    /** Why sending failed, for the user. */
    QString reason;
    /** Local time of the radio, invalid if its clock was not set. */
    QDateTime time;
    /** When this computer first saw the message. */
    QDateTime added;
    /** False until the user has seen a received message here (or on the radio). */
    bool seen = false;
    /** Sent from this computer and not found in the list of the radio yet. */
    bool local = false;
    /** The radio still had the message when its list was read last. */
    bool onRadio = false;
    /** Deleted here while the radio still has it: remembered, so that it does not come back. */
    bool hidden = false;
    /** SHA-256 of the text of a hidden message, to know it again on the radio. */
    QString digest;
    /** Number of the message in the list of the radio when it was read last, 0 if it was not there.
     * Not stored, it changes whenever the radio loads its list. */
    quint32 sequence = 0;

    /** Time to show: that of the radio, else when this computer saw the message. */
    QDateTime shownTime() const { return time.isValid() ? time : added; }
    /** True while the radio has not finished sending the message. */
    bool pending() const { return ("queued" == status) || ("sending" == status); }
  };

  /** Summary of a conversation. */
  struct Conversation {
    /** Callsign of the other station in upper case, "ALL" or "ECHO". */
    QString key;
    int count = 0;
    int unread = 0;
    /** The newest message, id 0 if there is none. */
    Message last;
  };

  /** Most messages kept, the oldest are dropped. */
  static constexpr int MaxMessages = 5000;

public:
  /** The conversation a message belongs to: "ALL" for broadcasts, "ECHO" and "INFO" for these
   * services, else the other station. A module letter after the callsign ("DB2OE  D", set by some
   * hotspots) does not count, that of a reflector ("M17-DEU C") does. */
  static QString conversationKey(bool outgoing, const QString &sender, const QString &recipient);
  /** Upper case callsign without the module letter of a station. */
  static QString station(const QString &call);

  /** Takes over the complete list of the radio, oldest message first. Returns true if the history
   * changed. */
  bool merge(const QList<OpenRTXSms::Info> &radio, const QDateTime &now);
  /** Adds a message just handed to the radio and returns its id. */
  quint32 addOutgoing(const QString &recipient, const QString &text, const QDateTime &now);
  /** Sets the status of a message that the radio does not list yet. */
  bool setStatus(quint32 id, const QString &status, const QString &reason=QString());

  /** All conversations, the one with the newest message first. */
  QList<Conversation> conversations() const;
  /** Messages of a conversation, oldest first. */
  QList<Message> messages(const QString &key) const;
  /** The message with this id, nullptr if there is none. */
  const Message *message(quint32 id) const;
  /** Number of received messages not seen yet. */
  int unread() const;
  /** Marks the messages of a conversation as seen. Returns true if one was not. */
  bool markSeen(const QString &key);
  /** All messages of a conversation, or of all with an empty key, by id. Also those deleted here
   * while the radio still has them, but none that is being sent. */
  QList<quint32> removable(const QString &key=QString()) const;
  /** Deletes messages from the history. Those the radio still has are remembered, so that they do
   * not come back. Returns true if there was one to delete. */
  bool remove(const QList<quint32> &ids);

  QByteArray toJson() const;
  /** Replaces the history. Returns false (and changes nothing) if @c json is not valid. */
  bool fromJson(const QByteArray &json);

protected:
  void limit();

protected:
  QList<Message> _messages;
  quint32 _nextId = 1;
};


/** Exchanges messages with the radio for the chat. The functions block and touch no shared state,
 * they are meant for a worker thread. They give way to any other access to the radio. */
class OpenRTXChatLink
{
public:
  /** What is known of the list of the radio. */
  struct Cache {
    bool valid = false;
    int unread = 0;
    /** Sequence numbers, newest first. */
    QList<quint32> order;
    QMap<quint32, OpenRTXSms::Info> messages;

    /** The messages, oldest first. */
    QList<OpenRTXSms::Info> list() const;
  };

  enum class Result {
    Ok,        ///< The cache is up to date.
    NotM17,    ///< Not in M17 mode, and the firmware shows its messages only there.
    GaveWay,   ///< Another access to the radio came first, try again later.
    Failed     ///< No or a wrong answer, see the error.
  };

  /** Result of @c poll. */
  struct Poll {
    Result result = Result::Failed;
    QString error;
    Cache cache;
    bool haveState = false;
    OpenRTXSms::State state;
  };

  /** Result of @c remove. */
  struct Removed {
    /** Sequence numbers of the messages the radio does not have any more. */
    QList<quint32> gone;
    /** Why others are left, empty if there are none. */
    QString error;
  };

  /** Result of @c send. */
  struct Sent {
    /** The radio has the message. */
    bool accepted = false;
    QString error;
  };

public:
  /** Reads what changed in the list of the radio since @c cache. With @c withState, also the state
   * of the last message handed over. */
  static Poll poll(const QString &port, const Cache &cache, bool withState);
  /** Hands a message to the radio. If the answer gets lost, asks whether the radio has it. */
  static Sent send(const QString &port, const QString &dest, const QByteArray &utf8);
  /** Deletes messages on the radio. Each one is read again before, as its number may mean another
   * one by now: then nothing more is deleted. */
  static Removed remove(const QString &port, const QList<OpenRTXSms::Info> &messages);
  /** True if the header of a known message must be read again. */
  static bool needsUpdate(const OpenRTXSms::Info &info, bool unreadChanged);
};

#endif // OPENRTX_CHAT_HH
