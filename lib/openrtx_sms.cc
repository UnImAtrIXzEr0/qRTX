#include "openrtx_sms.hh"
#include <QCoreApplication>
#include <QRegularExpression>

static QString tr(const char *text) {
  return QCoreApplication::translate("OpenRTXSms", text);
}

QByteArray
OpenRTXSms::normalizeText(const QString &text) {
  QString t;
  t.reserve(text.size());
  for (const QChar c: text) {
    if ((c.unicode() < 0x20) || (0x7F == c.unicode()) || (QChar::LineSeparator == c)
        || (QChar::ParagraphSeparator == c))
      t.append(' ');
    else
      t.append(c);
  }
  return t.trimmed().toUtf8();
}

QStringList
OpenRTXSms::addCommands(const QByteArray &utf8) {
  QStringList lines;
  for (int i=0; i<utf8.size(); i+=ChunkBytes)
    lines.append("ORTX-SMS add " + QString::fromLatin1(utf8.mid(i, ChunkBytes).toHex()));
  return lines;
}

bool
OpenRTXSms::validDestination(const QString &dest, QString *normalized) {
  QString d = dest.trimmed().toLower();
  static const QRegularExpression call("^[a-z0-9/.-]+$");
  bool ok = (! d.isEmpty()) && (d.size() <= MaxCallLength) && call.match(d).hasMatch();
  if (ok && normalized)
    *normalized = d;
  return ok;
}

bool
OpenRTXSms::parseState(const QByteArray &line, State &state) {
  state = State();
  QList<QByteArray> t = line.trimmed().split(' ');
  if ((t.size() < 3) || ("OK" != t.at(0)) || ("state" != t.at(1)))
    return false;
  const QByteArray &k = t.at(2);
  if ("idle" == k) state.kind = State::Kind::Idle;
  else if ("queued" == k) state.kind = State::Kind::Queued;
  else if ("sending" == k) state.kind = State::Kind::Sending;
  else if ("sent" == k) state.kind = State::Kind::Sent;
  else if ("failed" == k) state.kind = State::Kind::Failed;
  else if ("echoed" == k) state.kind = State::Kind::Echoed;
  else state.kind = State::Kind::Unknown;
  if (t.size() > 3) {
    bool ok = false;
    quint32 seq = t.at(3).toUInt(&ok);
    if (ok)
      state.sequence = seq;
    else
      state.reason = QString::fromLatin1(t.at(3));
  }
  return true;
}

QString
OpenRTXSms::stateText(const State &state) {
  switch (state.kind) {
  case State::Kind::Idle: return tr("Nothing sent");
  case State::Kind::Queued: return tr("Waiting for the radio");
  case State::Kind::Sending: return tr("Sending");
  case State::Kind::Sent: return tr("Sent");
  case State::Kind::Echoed: return tr("Sent, echo received");
  case State::Kind::Failed:
    if ("mode" == state.reason)
      return tr("Failed: the radio is not on an M17 channel");
    if ("inhibit" == state.reason)
      return tr("Failed: transmitting is not allowed (RX-only channel or TX time limit)");
    if ("busy" == state.reason)
      return tr("Failed: the radio was busy");
    if ("lost" == state.reason)
      return tr("Failed: the message is no longer in the radio's list");
    if (! state.reason.isEmpty())
      return tr("Failed (%1)").arg(state.reason);
    return tr("Failed");
  case State::Kind::Unknown: break;
  }
  return tr("Unknown");
}

QString
OpenRTXSms::errorText(const QByteArray &line) {
  QByteArray l = line.trimmed();
  if (! l.startsWith("ERR"))
    return tr("Unexpected answer from the radio: %1").arg(QString::fromLatin1(l));
  QByteArray code = l.mid(3).trimmed();
  if ("MODE" == code)
    return tr("The radio is not on an M17 channel. Switch it to an M17 channel or the M17 VFO.");
  if ("INHIBIT" == code)
    return tr("The radio may not transmit now: RX-only channel or transmit time limit.");
  if ("BUSY" == code)
    return tr("The radio is still sending the previous message. Try again in a moment.");
  if ("EMPTY" == code)
    return tr("The message is empty.");
  if ("LEN" == code)
    return tr("The message is too long (at most %1 bytes).").arg(MaxTextBytes);
  if ("VALUE" == code)
    return tr("The radio did not accept the text or the destination.");
  if ("SYNTAX" == code)
    return tr("The radio did not understand the command (firmware too old?).");
  return tr("The radio reported an error: %1").arg(QString::fromLatin1(l));
}
