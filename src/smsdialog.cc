#include "smsdialog.hh"
#include "openrtx_xmodem.hh"
#include "jobrunner.hh"
#include "logger.hh"
#include "config.hh"
#include "contact.hh"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QComboBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QLabel>
#include <QTreeWidget>
#include <QHeaderView>
#include <QMessageBox>
#include <QDialogButtonBox>
#include <QDateTime>

/** Poll interval while a message is being sent. */
static constexpr int PollMs = 1000;
/** How long to follow a message after the radio sent it (an echo service may return it). */
static constexpr qint64 EchoWaitMs = 30000;
/** Give up following a message that never leaves "queued"/"sending". */
static constexpr qint64 SendTimeoutMs = 120000;
/** Polls in a row without the radio before following stops (the state can still be asked). */
static constexpr int MaxFailures = 10;
/** The message list is read again every this many ticks. */
static constexpr int InboxTicks = 5;

SmsDialog::SmsDialog(Config *config, QWidget *parent)
  : QDialog(parent)
{
  setWindowTitle(tr("M17 Messages"));
  resize(760, 620);

  auto layout = new QVBoxLayout(this);

  // Messages on the radio
  auto top = new QHBoxLayout();
  _inboxState = new QLabel(tr("Messages on the radio"));
  _inboxState->setWordWrap(true);
  top->addWidget(_inboxState, 1);
  _refresh = new QPushButton(tr("Refresh"));
  _refresh->setToolTip(tr("Read the message list of the radio again."));
  top->addWidget(_refresh);
  layout->addLayout(top);

  _list = new QTreeWidget();
  _list->setRootIsDecorated(false);
  _list->setAlternatingRowColors(true);
  _list->setWordWrap(true);
  _list->setHeaderLabels({ tr("Time"), tr("From"), tr("To"), tr("Message"), tr("State") });
  _list->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
  _list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  _list->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
  _list->header()->setSectionResizeMode(3, QHeaderView::Stretch);
  _list->header()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
  _list->setToolTip(tr("Messages received and sent by the radio, newest first. qRTX only reads "
                       "them: nothing is marked read or deleted on the radio. Double click a "
                       "received message to answer it."));
  layout->addWidget(_list, 2);

  // New message
  auto intro = new QLabel(
        tr("The radio sends on its current M17 channel or VFO with its own callsign as sender, "
           "like a message written on the radio."));
  intro->setWordWrap(true);
  layout->addWidget(intro);

  auto form = new QFormLayout();
  _dest = new QComboBox();
  _dest->setEditable(true);
  _dest->addItem(tr("ALL (broadcast)"), "all");
  if (config) {
    for (int i=0; i<config->contacts()->count(); i++) {
      auto contact = config->contacts()->contact(i);
      if (! contact->is<M17Contact>())
        continue;
      M17Contact *m17 = contact->as<M17Contact>();
      QString call;
      if (m17->isBroadcast() || (! OpenRTXSms::validDestination(m17->call(), &call)))
        continue;
      _dest->addItem(QString("%1 (%2)").arg(m17->call(), m17->name()), call);
    }
  }
  _dest->setToolTip(tr("ALL, a contact or any callsign (letters, digits, '-', '/' and '.', at "
                       "most %1 characters).").arg(OpenRTXSms::MaxCallLength));
  form->addRow(tr("To"), _dest);
  _text = new QPlainTextEdit();
  _text->setPlaceholderText(tr("Message (line breaks are sent as spaces)"));
  form->addRow(tr("Text"), _text);
  _count = new QLabel();
  form->addRow(QString(), _count);
  layout->addLayout(form, 1);

  auto buttons = new QHBoxLayout();
  _send = new QPushButton(tr("Send"));
  _send->setDefault(true);
  auto reply = new QPushButton(tr("Reply"));
  reply->setToolTip(tr("Send the next message to the sender of the selected message."));
  _check = new QPushButton(tr("Check State"));
  _check->setToolTip(tr("Ask the radio again what became of the last message sent from qRTX."));
  _check->setEnabled(false);
  buttons->addWidget(_send);
  buttons->addWidget(reply);
  buttons->addStretch(1);
  buttons->addWidget(_check);
  layout->addLayout(buttons);

  _status = new QLabel(tr("No message sent from qRTX yet."));
  _status->setWordWrap(true);
  layout->addWidget(_status);

  auto close = new QDialogButtonBox(QDialogButtonBox::Close);
  layout->addWidget(close);

  _timer.setInterval(PollMs);
  connect(&_timer, &QTimer::timeout, this, &SmsDialog::tick);
  connect(_send, &QPushButton::clicked, this, &SmsDialog::send);
  connect(reply, &QPushButton::clicked, this, &SmsDialog::replyTo);
  connect(_list, &QTreeWidget::itemDoubleClicked, this, &SmsDialog::replyTo);
  connect(_refresh, &QPushButton::clicked, this, &SmsDialog::refresh);
  connect(_check, &QPushButton::clicked, this, &SmsDialog::checkNow);
  connect(_text, &QPlainTextEdit::textChanged, this, &SmsDialog::updateCount);
  connect(close, &QDialogButtonBox::rejected, this, &QDialog::reject);
  updateCount();

  // First read after the dialog is shown.
  QTimer::singleShot(0, this, &SmsDialog::refresh);
}

void
SmsDialog::updateCount() {
  int n = OpenRTXSms::normalizeText(_text->toPlainText()).size();
  _count->setText(tr("%1 of %2 bytes").arg(n).arg(OpenRTXSms::MaxTextBytes));
  bool tooLong = n > OpenRTXSms::MaxTextBytes;
  _count->setStyleSheet(tooLong ? "color: #e5484d;" : QString());
  _send->setEnabled((n > 0) && (! tooLong) && (! _following));
}

bool
SmsDialog::findRadio(bool quiet) {
  QString ident;
  if (! OpenRTXXModemInterface::findRadio(_port, ident)) {
    if (! quiet)
      QMessageBox::information(this, tr("No Radio Found"),
                               tr("No radio running OpenRTX was found. Switch it on normally (not "
                                  "in bootloader mode, no menu open) and connect it over USB."));
    return false;
  }
  if (OpenRTXXModemInterface::Compatibility::Supported
      != OpenRTXXModemInterface::compatibility(ident)) {
    if (! quiet)
      QMessageBox::information(this, tr("Radio Not Supported"),
                               tr("The radio connected is not supported.\n\nRadio: %1").arg(ident));
    return false;
  }
  if (! ident.split(' ', Qt::SkipEmptyParts).contains("SMS")) {
    if (! quiet)
      QMessageBox::information(this, tr("Firmware Too Old"),
                               tr("The firmware on the radio cannot send messages from qRTX yet. "
                                  "Update it first.\n\nRadio: %1").arg(ident));
    return false;
  }
  return true;
}

OpenRTXXModemInterface *
SmsDialog::open(QString &error) {
  ErrorStack err;
  if (_port.isValid()) {
    auto dev = new OpenRTXXModemInterface(_port, err);
    if (dev->isOpen())
      return dev;
    delete dev;
  }
  // The radio may have come back on another port (cable plugged again, restart).
  if (findRadio(true)) {
    ErrorStack err2;
    auto dev = new OpenRTXXModemInterface(_port, err2);
    if (dev->isOpen())
      return dev;
    delete dev;
    error = err2.format();
    return nullptr;
  }
  error = err.format();
  if (error.isEmpty())
    error = tr("Radio not found.");
  return nullptr;
}

bool
SmsDialog::askState(OpenRTXSms::State &state, QString &error) {
  OpenRTXXModemInterface *dev = open(error);
  if (nullptr == dev)
    return false;
  ErrorStack err;
  bool ok = dev->readSmsState(state, err);
  dev->close();
  delete dev;
  if (! ok)
    error = err.format();
  return ok;
}

void
SmsDialog::send() {
  QString dest = _dest->currentData().toString();
  // A typed callsign has no item data (or the data of an item whose text was changed).
  if (dest.isEmpty() || (_dest->currentText() != _dest->itemText(_dest->currentIndex())))
    dest = _dest->currentText();
  QString call;
  if (! OpenRTXSms::validDestination(dest, &call)) {
    QMessageBox::warning(this, tr("Invalid Destination"),
                         tr("'%1' is no valid destination. Use ALL or a callsign of letters, "
                            "digits, '-', '/' and '.' with at most %2 characters.")
                         .arg(dest).arg(OpenRTXSms::MaxCallLength));
    return;
  }
  QByteArray utf8 = OpenRTXSms::normalizeText(_text->toPlainText());
  if (utf8.isEmpty() || (utf8.size() > OpenRTXSms::MaxTextBytes))
    return;
  if ((! _port.isValid()) && (! findRadio(false)))
    return;

  bool accepted = false; ErrorStack err;
  USBDeviceDescriptor port = _port;
  OpenRTXSms::State before;
  bool ok = runJob(this, tr("Handing the message to the radio..."), [&](const JobProgress &) {
    OpenRTXXModemInterface dev(port, err);
    if (! dev.isOpen())
      return false;
    // State of the previous message, to tell afterwards whether the radio took this one.
    dev.readSmsState(before, ErrorStack());
    bool res = dev.sendSms(call, utf8, accepted, err);
    dev.close();
    return res;
  });

  if ((! ok) && (! accepted)) {
    // The connection may have broken after the radio took "send" but before its answer came.
    // The radio resets the sequence number when it takes a new message, so a pending state or a
    // new sequence number means it has the message.
    OpenRTXSms::State state; QString error;
    if (askState(state, error)
        && (state.pending() || ((0 != state.sequence) && (state.sequence != before.sequence)))) {
      logWarn() << "Reply to the message lost, but the radio has it (" << OpenRTXSms::stateText(state)
                << ").";
      accepted = true;
    }
  }
  if ((! ok) && (! accepted)) {
    // Nothing was queued: the radio got no "send" (or refused it). Keep the text for another try.
    _status->setText(tr("The message was not sent: %1").arg(err.format()));
    QMessageBox::warning(this, tr("Message Not Sent"), err.format());
    return;
  }

  logInfo() << "M17 message to " << call << " handed to the radio (" << utf8.size() << " bytes).";
  _text->clear();
  _last = OpenRTXSms::State();
  _last.kind = OpenRTXSms::State::Kind::Queued;
  _status->setText(tr("Message to %1: %2.")
                   .arg(("all" == call) ? tr("ALL") : call.toUpper(), OpenRTXSms::stateText(_last)));
  _failures = 0;
  _following = true;
  _since.start();
  _check->setEnabled(true);
  _ticks = 0;
  if (! _timer.isActive())
    _timer.start();
  updateCount();
}

void
SmsDialog::tick() {
  _ticks++;
  QString error;

  if (_following) {
    OpenRTXSms::State state;
    if (! askState(state, error)) {
      _failures++;
      _status->setText(tr("Connection to the radio lost (%1). The radio keeps the message and "
                          "sends it anyway; qRTX keeps asking.").arg(error));
      if (_failures >= MaxFailures) {
        _following = false;
        _status->setText(tr("The radio could not be reached for %1 s. The message may still have "
                            "been sent: check the message list or press Check State once the "
                            "radio is connected again.").arg(MaxFailures*PollMs/1000));
        updateCount();
      }
      return;
    }
    _failures = 0;
    bool changed = (state.kind != _last.kind) || (state.sequence != _last.sequence);
    _last = state;
    _status->setText(tr("Last message: %1.").arg(OpenRTXSms::stateText(state)));
    bool done = false;
    if (state.pending()) {
      done = _since.elapsed() > SendTimeoutMs;
      if (done)
        _status->setText(tr("Last message: %1 (still not finished after %2 s).")
                         .arg(OpenRTXSms::stateText(state)).arg(SendTimeoutMs/1000));
    } else if (OpenRTXSms::State::Kind::Sent == state.kind) {
      // Wait a little for an echo (echo service, reflector), then stop following.
      done = _since.elapsed() > EchoWaitMs;
    } else {
      done = true;
    }
    if (done) {
      _following = false;
      updateCount();
    }
    // The state of the message in the list changed with it.
    if (! changed && ((_ticks % InboxTicks) != 0))
      return;
  } else if ((_ticks % InboxTicks) != 0) {
    return;
  }

  OpenRTXXModemInterface *dev = open(error);
  if (nullptr == dev) {
    _inboxState->setText(tr("Radio not reachable: %1").arg(error));
    return;
  }
  updateInbox(*dev, error);
  dev->close();
  delete dev;
  _inboxState->setText(error);
  showInbox();
}

void
SmsDialog::refresh() {
  if ((! _port.isValid()) && (! findRadio(false))) {
    _inboxState->setText(tr("No radio connected."));
    return;
  }
  USBDeviceDescriptor port = _port;
  QString error; bool reached = false;
  bool ok = runJob(this, tr("Reading the messages of the radio..."), [&](const JobProgress &) {
    ErrorStack err;
    OpenRTXXModemInterface dev(port, err);
    if (! dev.isOpen()) {
      error = err.format();
      return false;
    }
    reached = true;
    bool res = updateInbox(dev, error);
    dev.close();
    return res;
  });
  if ((! ok) && (! reached)) {
    // The radio may have changed its port.
    OpenRTXXModemInterface *dev = open(error);
    if (dev) {
      ok = updateInbox(*dev, error);
      dev->close();
      delete dev;
    }
  }
  _inboxState->setText(error);
  showInbox();
  // Keep the list up to date while the dialog is open.
  if (! _timer.isActive())
    _timer.start();
}

static bool
sameMessage(const OpenRTXSms::Info &a, const OpenRTXSms::Info &b) {
  return (a.outgoing == b.outgoing) && (a.sender == b.sender) && (a.recipient == b.recipient)
      && (a.via == b.via) && (a.time == b.time) && (a.length == b.length) && (a.type == b.type);
}

bool
SmsDialog::updateInbox(OpenRTXXModemInterface &dev, QString &error) {
  ErrorStack err;
  QByteArray reply;
  if (! dev.smsQuery("list", reply, err)) {
    if (reply.startsWith("ERR MODE"))
      error = tr("The radio shows its messages only in M17 mode. Select an M17 channel or VFO "
                 "on the radio.");
    else if (reply.startsWith("ERR"))
      error = OpenRTXSms::errorText(reply);
    else
      error = tr("Radio not reachable: %1").arg(err.format());
    return false;
  }
  int count = 0, unread = 0; QList<quint32> seqs;
  if (! OpenRTXSms::parseList(reply, count, unread, seqs)) {
    error = tr("Unexpected answer of the radio: %1").arg(QString::fromLatin1(reply));
    return false;
  }

  QMap<quint32, OpenRTXSms::Info> inbox;
  for (quint32 seq: seqs) {
    OpenRTXSms::Info info;
    ErrorStack ierr;
    if (! dev.readSmsInfo(seq, info, ierr)) {
      // Deleted on the radio meanwhile: skip it, the next list will not have it.
      if (ierr.format().contains(OpenRTXSms::errorText("ERR NOTFOUND")))
        continue;
      error = tr("Reading message %1 failed: %2").arg(seq).arg(ierr.format());
      return false;
    }
    // A message keeps its text: read it only once. The radio numbers its messages anew when it
    // loads the list again (mode change, restart), so a sequence number may then belong to
    // another message: reuse a text only if the whole header still matches.
    if (_inbox.contains(seq) && sameMessage(_inbox[seq], info)
        && (_inbox[seq].text.size() == info.length)) {
      info.text = _inbox[seq].text;
    } else if (info.length > 0) {
      ErrorStack terr;
      if (! dev.readSmsText(info, terr)) {
        if (terr.format().contains(OpenRTXSms::errorText("ERR NOTFOUND")))
          continue;
        error = tr("Reading message %1 failed: %2").arg(seq).arg(terr.format());
        return false;
      }
    }
    inbox.insert(seq, info);
  }

  _inbox = inbox;
  _order.clear();
  for (quint32 seq: seqs)
    if (_inbox.contains(seq))
      _order.append(seq);
  _unread = unread;
  if (0 == count)
    error = tr("No messages on the radio.");
  else
    error = tr("%n message(s) on the radio, %1 unread.", nullptr, count).arg(unread);
  return true;
}

static QString
displayCall(const QString &call) {
  if (call.isEmpty())
    return QString();
  if (0 == call.compare("all", Qt::CaseInsensitive))
    return QObject::tr("ALL");
  return call.toUpper();
}

void
SmsDialog::showInbox() {
  quint32 selected = 0;
  if (auto item = _list->currentItem())
    selected = item->data(0, Qt::UserRole).toUInt();
  _list->clear();
  for (quint32 seq: _order) {
    const OpenRTXSms::Info &info = _inbox[seq];
    auto item = new QTreeWidgetItem(_list);
    item->setData(0, Qt::UserRole, seq);
    item->setText(0, info.time.isValid()
                  ? info.time.toString("dd.MM. HH:mm") : QString("-"));
    QString from = displayCall(info.sender);
    if (! info.via.isEmpty())
      from += QString(" (via %1)").arg(info.via.toUpper());
    item->setText(1, info.outgoing ? tr("me") : from);
    item->setText(2, displayCall(info.recipient));
    QString text = QString::fromUtf8(info.text);
    item->setText(3, text);
    item->setToolTip(3, text);
    QString state = OpenRTXSms::statusText(info.status);
    if (info.unread)
      state = tr("new");
    item->setText(4, state);
    if (info.unread) {
      QFont f = item->font(3); f.setBold(true);
      for (int c=0; c<5; c++)
        item->setFont(c, f);
    }
    if (info.outgoing)
      item->setForeground(1, palette().brush(QPalette::Disabled, QPalette::Text));
    if (seq == selected)
      _list->setCurrentItem(item);
  }
}

void
SmsDialog::replyTo() {
  auto item = _list->currentItem();
  if (nullptr == item)
    return;
  quint32 seq = item->data(0, Qt::UserRole).toUInt();
  if (! _inbox.contains(seq))
    return;
  const OpenRTXSms::Info &info = _inbox[seq];
  // Answer the other station: the sender of a received message, the recipient of a sent one.
  QString call = info.outgoing ? info.recipient : info.sender;
  QString norm;
  if (! OpenRTXSms::validDestination(call, &norm))
    return;
  int idx = _dest->findData(norm);
  if (idx >= 0)
    _dest->setCurrentIndex(idx);
  else
    _dest->setEditText(norm.toUpper());
  _text->setFocus();
}

void
SmsDialog::checkNow() {
  OpenRTXSms::State state; QString error;
  if (! askState(state, error)) {
    QMessageBox::information(this, tr("Radio Not Reachable"),
                             tr("The radio did not answer: %1").arg(error));
    return;
  }
  _failures = 0;
  _last = state;
  _status->setText(tr("Last message: %1.").arg(OpenRTXSms::stateText(state)));
}
