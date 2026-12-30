#include "openrtx_chat.hh"
#include "openrtx_xmodem.hh"
#include "logger.hh"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

static QString tr(const char *text) {
  return QCoreApplication::translate("OpenRTXChatLink", text);
}

/* ********************************************************************************************* *
 * History
 * ********************************************************************************************* */
QString
OpenRTXChat::station(const QString &call) {
  QString c = call.simplified().toUpper();
  if (c.startsWith('@'))   // "@ALL"
    c.remove(0, 1);
  static const QRegularExpression module("^(\\S+) [A-Z]$");
  static const QRegularExpression reflector("^(M17-|URF|XLX|XRF|REF)");
  auto match = module.match(c);
  if (match.hasMatch() && (! reflector.match(c).hasMatch()))
    return match.captured(1);
  return c;
}

QString
OpenRTXChat::conversationKey(bool outgoing, const QString &sender, const QString &recipient) {
  QString from = station(sender), to = station(recipient);
  // Broadcasts and services are a conversation of their own, whoever wrote.
  for (const char *service: {"ALL", "ECHO", "INFO"}) {
    if (service == to)
      return to;
  }
  return outgoing ? to : from;
}

static QString
keyOf(const OpenRTXChat::Message &m) {
  return OpenRTXChat::conversationKey(m.outgoing, m.sender, m.recipient);
}

static QString
digestOf(const QString &text) {
  return QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256).toHex();
}

bool
OpenRTXChat::merge(const QList<OpenRTXSms::Info> &radio, const QDateTime &now) {
  bool changed = false;
  // Each message of the history stands for at most one of the radio, so equal ones are all kept.
  QSet<quint32> claimed;

  for (const OpenRTXSms::Info &info: radio) {
    const QString text = QString::fromUtf8(info.text);
    Message *found = nullptr;
    for (Message &m: _messages) {
      if ((! m.local) && (! claimed.contains(m.id)) && (m.outgoing == info.outgoing)
          && (m.time == info.time) && (m.sender == info.sender) && (m.recipient == info.recipient)
          && (m.via == info.via)
          && (m.hidden ? (m.digest == digestOf(text)) : (m.text == text))) {
        found = &m;
        break;
      }
    }
    if ((nullptr == found) && info.outgoing) {
      // The newest one, an earlier try with the same text may have failed before the radio had it.
      for (auto m=_messages.rbegin(); m!=_messages.rend(); m++) {
        if (m->local && (! claimed.contains(m->id)) && (m->text == text)
            && (station(m->recipient) == station(info.recipient))) {
          found = &(*m);
          found->local = false;
          found->sender = info.sender;
          found->recipient = info.recipient;
          found->via = info.via;
          found->time = info.time;
          changed = true;
          break;
        }
      }
    }
    if (nullptr == found) {
      Message m;
      m.id = _nextId++;
      m.outgoing = info.outgoing;
      m.sender = info.sender;
      m.recipient = info.recipient;
      m.via = info.via;
      m.text = text;
      m.time = info.time;
      m.added = now;
      _messages.append(m);
      found = &_messages.last();
      changed = true;
    }

    claimed.insert(found->id);
    found->sequence = info.sequence;
    // Read on the radio counts here too, but not the other way round.
    const bool seen = found->seen || info.outgoing || (! info.unread);
    if ((found->status != info.status) || (found->seen != seen) || (! found->onRadio)) {
      if (found->status != info.status)
        found->reason.clear();
      found->status = info.status;
      found->seen = seen;
      found->onRadio = true;
      changed = true;
    }
  }

  for (int i=0; i<_messages.size();) {
    Message &m = _messages[i];
    if (claimed.contains(m.id) || (! m.onRadio)) {
      i++;
      continue;
    }
    changed = true;
    if (m.hidden) {
      _messages.removeAt(i);
      continue;
    }
    m.onRadio = false;
    m.sequence = 0;
    // It left the list before the radio reported how sending ended.
    if (m.pending())
      m.status = "unknown";
    i++;
  }

  limit();
  return changed;
}

void
OpenRTXChat::limit() {
  if (_messages.size() > MaxMessages)
    _messages.remove(0, _messages.size() - MaxMessages);
}

quint32
OpenRTXChat::addOutgoing(const QString &recipient, const QString &text, const QDateTime &now) {
  Message m;
  m.id = _nextId++;
  m.outgoing = m.seen = m.local = true;
  m.recipient = recipient.toUpper();
  m.text = text;
  m.status = "queued";
  m.added = now;
  _messages.append(m);
  limit();
  return m.id;
}

bool
OpenRTXChat::setStatus(quint32 id, const QString &status, const QString &reason) {
  for (Message &m: _messages) {
    if (m.id != id)
      continue;
    if ((m.status == status) && (m.reason == reason))
      return false;
    m.status = status;
    m.reason = reason;
    return true;
  }
  return false;
}

QList<OpenRTXChat::Conversation>
OpenRTXChat::conversations() const {
  QList<Conversation> list;
  QMap<QString, int> index;
  // Newest message first, so the conversations come out in that order too.
  for (auto m=_messages.rbegin(); m!=_messages.rend(); m++) {
    if (m->hidden)
      continue;
    const QString key = keyOf(*m);
    if (! index.contains(key)) {
      index.insert(key, list.size());
      Conversation c;
      c.key = key;
      c.last = *m;
      list.append(c);
    }
    Conversation &c = list[index[key]];
    c.count++;
    if (! m->seen)
      c.unread++;
  }
  return list;
}

QList<OpenRTXChat::Message>
OpenRTXChat::messages(const QString &key) const {
  QList<Message> list;
  for (const Message &m: _messages) {
    if ((! m.hidden) && (keyOf(m) == key))
      list.append(m);
  }
  return list;
}

const OpenRTXChat::Message *
OpenRTXChat::message(quint32 id) const {
  for (const Message &m: _messages) {
    if (m.id == id)
      return &m;
  }
  return nullptr;
}

int
OpenRTXChat::unread() const {
  return std::count_if(_messages.begin(), _messages.end(), [](const Message &m) {
    return (! m.hidden) && (! m.seen);
  });
}

bool
OpenRTXChat::markSeen(const QString &key) {
  bool changed = false;
  for (Message &m: _messages) {
    if ((! m.seen) && (keyOf(m) == key)) {
      m.seen = true;
      changed = true;
    }
  }
  return changed;
}

QList<quint32>
OpenRTXChat::removable(const QString &key) const {
  QList<quint32> ids;
  for (const Message &m: _messages) {
    if ((! m.pending()) && (key.isEmpty() || (keyOf(m) == key)))
      ids.append(m.id);
  }
  return ids;
}

bool
OpenRTXChat::remove(const QList<quint32> &ids) {
  const QSet<quint32> wanted(ids.begin(), ids.end());
  bool changed = false;
  for (int i=0; i<_messages.size();) {
    Message &m = _messages[i];
    if (m.hidden || (! wanted.contains(m.id))) {
      i++;
      continue;
    }
    changed = true;
    if (m.onRadio) {
      m.hidden = m.seen = true;
      // Deleted here: its text does not stay in the file either
      m.digest = digestOf(m.text);
      m.text.clear();
      i++;
    } else {
      _messages.removeAt(i);
    }
  }
  return changed;
}

QByteArray
OpenRTXChat::toJson() const {
  QJsonArray list;
  for (const Message &m: _messages) {
    QJsonObject o;
    o["direction"] = m.outgoing ? "tx" : "rx";
    o["from"] = m.sender;
    o["to"] = m.recipient;
    if (! m.via.isEmpty())
      o["via"] = m.via;
    o["text"] = m.text;
    o["status"] = m.status;
    if (! m.reason.isEmpty())
      o["reason"] = m.reason;
    if (m.time.isValid())
      o["time"] = m.time.toString("yyyy-MM-ddTHH:mm:ss");   // radio time, no time zone
    o["added"] = m.added.toUTC().toString(Qt::ISODate);
    o["seen"] = m.seen;
    if (m.local)
      o["local"] = true;
    if (m.onRadio)
      o["onRadio"] = true;
    if (m.hidden) {
      o["deleted"] = true;
      o["digest"] = m.digest;
    }
    list.append(o);
  }
  QJsonObject root;
  root["format"] = "qrtx-m17-messages";
  root["version"] = 1;
  root["messages"] = list;
  return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

bool
OpenRTXChat::fromJson(const QByteArray &json) {
  QJsonObject root = QJsonDocument::fromJson(json).object();
  if (("qrtx-m17-messages" != root["format"].toString()) || (1 != root["version"].toInt())
      || (! root["messages"].isArray()))
    return false;

  QList<Message> messages;
  quint32 id = 1;
  for (const QJsonValue &v: root["messages"].toArray()) {
    QJsonObject o = v.toObject();
    Message m;
    m.id = id++;
    m.outgoing = ("tx" == o["direction"].toString());
    m.sender = o["from"].toString();
    m.recipient = o["to"].toString();
    m.via = o["via"].toString();
    m.text = o["text"].toString();
    m.status = o["status"].toString();
    m.reason = o["reason"].toString();
    m.time = QDateTime::fromString(o["time"].toString(), "yyyy-MM-ddTHH:mm:ss");
    m.added = QDateTime::fromString(o["added"].toString(), Qt::ISODate).toLocalTime();
    m.seen = o["seen"].toBool();
    m.local = o["local"].toBool();
    m.onRadio = o["onRadio"].toBool();
    m.hidden = o["deleted"].toBool();
    m.digest = o["digest"].toString();
    // Written by an older version with its text
    if (m.hidden && m.digest.isEmpty()) {
      m.digest = digestOf(m.text);
      m.text.clear();
    }
    // Nobody followed it since qRTX was closed. The list of the radio corrects this if it has it.
    if (m.pending())
      m.status = "unknown";
    messages.append(m);
  }
  _messages = messages;
  _nextId = id;
  return true;
}


/* ********************************************************************************************* *
 * Radio
 * ********************************************************************************************* */
QList<OpenRTXSms::Info>
OpenRTXChatLink::Cache::list() const {
  QList<OpenRTXSms::Info> infos;
  for (auto seq=order.rbegin(); seq!=order.rend(); seq++)
    infos.append(messages.value(*seq));
  return infos;
}

bool
OpenRTXChatLink::needsUpdate(const OpenRTXSms::Info &info, bool unreadChanged) {
  if (info.unread && unreadChanged)
    return true;
  if (! info.outgoing)
    return false;
  // The echo service returns a message after it was sent.
  return ("sending" == info.status)
      || (("sent" == info.status) && ("ECHO" == OpenRTXChat::station(info.recipient)));
}

static bool
sameMessage(const OpenRTXSms::Info &a, const OpenRTXSms::Info &b) {
  return (a.outgoing == b.outgoing) && (a.sender == b.sender) && (a.recipient == b.recipient)
      && (a.via == b.via) && (a.time == b.time) && (a.length == b.length) && (a.type == b.type);
}

OpenRTXChatLink::Poll
OpenRTXChatLink::poll(const QString &port, const Cache &cache, bool withState) {
  Poll res;
  OpenRTXXModemInterface::BackgroundAccess access;
  if (access.giveWay(0)) {
    res.result = Result::GaveWay;
    return res;
  }

  ErrorStack err;
  OpenRTXXModemInterface dev(port, err);
  if (! dev.isOpen()) {
    res.error = err.format();
    return res;
  }

  if (withState) {
    if (! dev.readSmsState(res.state, err)) {
      res.error = err.format();
      return res;
    }
    res.haveState = true;
  }

  QByteArray reply;
  if (! dev.smsQuery("list", reply, err)) {
    res.result = reply.startsWith("ERR MODE") ? Result::NotM17 : Result::Failed;
    res.error = err.format();
    return res;
  }
  int count = 0, unread = 0;
  QList<quint32> seqs;
  if (! OpenRTXSms::parseList(reply, count, unread, seqs)) {
    res.error = tr("Unexpected answer from the radio: %1").arg(QString::fromLatin1(reply));
    return res;
  }

  // Sequence numbers only grow while the radio keeps its list loaded. A new one below those known
  // means that it was loaded again and all numbers changed: read every header again.
  bool all = ! cache.valid;
  const quint32 newest = cache.order.isEmpty() ? 0 : cache.order.first();
  for (quint32 seq: seqs)
    all |= (! cache.messages.contains(seq)) && (seq < newest);

  const auto notFound = [](const ErrorStack &e) {
    return e.format().contains(OpenRTXSms::errorText("ERR NOTFOUND"));
  };
  Cache fresh;
  fresh.valid = true;
  fresh.unread = unread;
  for (quint32 seq: seqs) {
    const bool known = cache.messages.contains(seq);
    const OpenRTXSms::Info old = cache.messages.value(seq);
    if (known && (! all) && (! needsUpdate(old, unread != cache.unread))) {
      fresh.order.append(seq);
      fresh.messages.insert(seq, old);
      continue;
    }

    if (access.giveWay(1)) {
      res.result = Result::GaveWay;
      return res;
    }
    OpenRTXSms::Info info;
    ErrorStack ierr;
    bool ok = dev.readSmsInfo(seq, info, ierr);
    if (ok) {
      if (known && sameMessage(old, info) && (old.text.size() == info.length))
        info.text = old.text;
      else if (info.length > 0)
        ok = dev.readSmsText(info, ierr);
    }
    if (! ok) {
      if (notFound(ierr))   // Deleted on the radio meanwhile
        continue;
      res.error = tr("Reading message %1 failed: %2").arg(seq).arg(ierr.format());
      return res;
    }
    fresh.order.append(seq);
    fresh.messages.insert(seq, info);
  }

  res.cache = fresh;
  res.result = Result::Ok;
  return res;
}

OpenRTXChatLink::Removed
OpenRTXChatLink::remove(const QString &port, const QList<OpenRTXSms::Info> &messages) {
  Removed res;
  OpenRTXXModemInterface::BackgroundAccess access;
  ErrorStack err;
  OpenRTXXModemInterface dev(port, err);
  if (! dev.isOpen()) {
    res.error = err.format();
    return res;
  }
  // The radio releases its list outside M17 mode and numbers the messages anew when it loads it
  // again, also while the user is being asked. So one whose number is gone may still be there.
  QList<OpenRTXSms::Info> renumbered;
  bool haveList = false;
  auto readList = [&](const ErrorStack &e) {
    int count = 0, unread = 0;
    QList<quint32> seqs;
    if (! dev.readSmsList(count, unread, seqs, e))
      return false;
    for (quint32 seq: seqs) {
      OpenRTXSms::Info info;
      if ((! dev.readSmsInfo(seq, info, e)) || ((info.length > 0) && (! dev.readSmsText(info, e))))
        return false;
      renumbered.append(info);
    }
    haveList = true;
    return true;
  };

  for (const OpenRTXSms::Info &message: messages) {
    OpenRTXSms::Info now;
    ErrorStack merr;
    if (! dev.readSmsInfo(message.sequence, now, merr)) {
      if (! merr.format().contains(OpenRTXSms::errorText("ERR NOTFOUND"))) {
        res.error = merr.format();
        return res;
      }
      ErrorStack lerr;
      if ((! haveList) && (! readList(lerr))) {
        res.error = lerr.format();
        return res;
      }
      int found = -1;
      for (int i=0; (i<renumbered.size()) && (found<0); i++)
        if (sameMessage(renumbered[i], message) && (renumbered[i].text == message.text))
          found = i;
      if (found < 0) {
        res.gone.append(message.sequence);
        continue;
      }
      if (dev.deleteSms(renumbered[found].sequence, lerr)) {
        res.gone.append(message.sequence);
        renumbered.removeAt(found);
      } else {
        res.error = lerr.format();
      }
      continue;
    }
    if ((now.length > 0) && (! dev.readSmsText(now, merr))) {
      res.error = merr.format();
      return res;
    }
    if ((! sameMessage(now, message)) || (now.text != message.text)) {
      res.error = tr("The list on the radio has changed. Try again in a moment.");
      return res;
    }
    if (dev.deleteSms(message.sequence, merr))
      res.gone.append(message.sequence);
    else
      res.error = merr.format();   // It may be the only one, being sent just now
  }
  logInfo() << "Deleted " << res.gone.size() << " of " << messages.size()
            << " messages on the radio.";
  return res;
}

OpenRTXChatLink::Sent
OpenRTXChatLink::send(const QString &port, const QString &dest, const QByteArray &utf8) {
  Sent res;
  OpenRTXXModemInterface::BackgroundAccess access;
  ErrorStack err;
  OpenRTXSms::State before;
  bool haveBefore = false;
  {
    OpenRTXXModemInterface dev(port, err);
    if (! dev.isOpen()) {
      res.error = err.format();
      return res;
    }
    haveBefore = dev.readSmsState(before, ErrorStack());
    dev.sendSms(dest, utf8, res.accepted, err);
  }
  if (res.accepted)
    return res;
  res.error = err.format();

  // The connection may have broken after the radio took "send" but before its answer came. It
  // resets the sequence number when it takes a message, so if it was not busy before, a pending
  // state or a new number means that it has this one.
  if (haveBefore && (! before.pending())) {
    OpenRTXXModemInterface dev(port, ErrorStack());
    OpenRTXSms::State state;
    if (dev.isOpen() && dev.readSmsState(state, ErrorStack())
        && (state.pending() || ((0 != state.sequence) && (state.sequence != before.sequence)))) {
      logWarn() << "Answer to the message lost, but the radio has it ("
                << OpenRTXSms::stateText(state) << ").";
      res.accepted = true;
      res.error.clear();
    }
  }
  return res;
}
