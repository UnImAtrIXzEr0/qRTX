#ifndef OPENRTX_SMS_HH
#define OPENRTX_SMS_HH

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QDateTime>
#include <QList>

/** Helpers for sending an M17 SMS from the host through the radio ("ORTX-SMS", see
 * @c openrtx/include/core/usb_sms.h of the firmware).
 *
 * The radio sends the text on its current channel or VFO with the same rules as a message composed
 * on the radio: M17 mode, its own callsign as sender, not on an RX-only channel or while the
 * transmit time limit blocks TX. The message also lands in the radio's message list.
 *
 * Commands are lower case ("ORTX-SMS clear", "add <hex>", "send <dest>", "state"): the host must
 * never send an upper case 'C', the XMODEM CRC request of the backup menu. A command line holds
 * 95 characters, so the text goes over in parts of at most 40 bytes, hex coded. */
class OpenRTXSms
{
public:
  /** Longest text the radio takes, in bytes (UTF-8). */
  static constexpr int MaxTextBytes = 821;
  /** Bytes of text per "add" line. */
  static constexpr int ChunkBytes = 40;
  /** Longest destination callsign. */
  static constexpr int MaxCallLength = 9;

  /** State of the last message sent through the radio ("ORTX-SMS state"). */
  struct State {
    enum class Kind { Unknown, Idle, Queued, Sending, Sent, Failed, Echoed };
    Kind kind = Kind::Unknown;
    /** Sequence number of the message in the radio's list, 0 if not known. */
    quint32 sequence = 0;
    /** Why sending failed (e.g. "mode", "inhibit", "busy", "lost"), else empty. */
    QString reason;

    /** True while the radio has not finished with the message. */
    bool pending() const { return (Kind::Queued == kind) || (Kind::Sending == kind); }
  };

  /** A message in the radio's list ("ORTX-SMS info"), received or sent. */
  struct Info {
    quint32 sequence = 0;
    /** True for a message sent by the radio, false for a received one. */
    bool outgoing = false;
    /** received, sending, sent, failed or echoed. */
    QString status;
    bool unread = false;
    QString sender, recipient, via;
    /** Time as the radio shows it (its local time, no time zone), invalid if it had no time. */
    QDateTime time;
    int length = 0;
    int type = 0;
    /** Text, filled by reading it ("ORTX-SMS read"). */
    QByteArray text;
  };

  /** Text bytes per "read" reply. */
  static constexpr int ReadChunk = 160;
  /** Most messages the radio keeps. */
  static constexpr int MaxMessages = 32;

public:
  /** Turns @c text into the bytes the radio accepts: UTF-8, line breaks, tabs and other control
   * characters become spaces, runs of spaces are kept, leading and trailing spaces removed. */
  static QByteArray normalizeText(const QString &text);
  /** The "ORTX-SMS add <hex>" command lines (without line end) for @c utf8. */
  static QStringList addCommands(const QByteArray &utf8);
  /** Checks a destination: "all" (broadcast) or a callsign of letters, digits, '-', '/' and '.'
   * with at most @c MaxCallLength characters. Returns it in lower case in @c normalized. */
  static bool validDestination(const QString &dest, QString *normalized=nullptr);

  /** Parses an "OK state ..." reply. */
  static bool parseState(const QByteArray &line, State &state);
  /** Name of a state for the user. */
  static QString stateText(const State &state);
  /** Parses "OK list <count> <unread> <seq> ..." (newest first). */
  static bool parseList(const QByteArray &line, int &count, int &unread, QList<quint32> &seqs);
  /** Parses "OK info <seq> rx|tx <status> new|read <sender> <recipient> <via> <time> <length>
   * <type>". Addresses: "-" is empty, "_" stands for a space. */
  static bool parseInfo(const QByteArray &line, Info &info);
  /** Parses "OK read <seq> <offset> [<hex>]"; @c data is empty at the end of the text. */
  static bool parseRead(const QByteArray &line, quint32 &seq, int &offset, QByteArray &data);
  /** Status of a listed message for the user. */
  static QString statusText(const QString &status);

  /** Explains an "ERR ..." reply of an ORTX-SMS command for the user. */
  static QString errorText(const QByteArray &line);
};

#endif // OPENRTX_SMS_HH
