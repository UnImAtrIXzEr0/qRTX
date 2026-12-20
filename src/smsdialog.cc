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

SmsDialog::SmsDialog(Config *config, QWidget *parent)
  : QDialog(parent)
{
  setWindowTitle(tr("M17 Message"));
  resize(720, 520);

  auto layout = new QVBoxLayout(this);
  auto intro = new QLabel(
        tr("The radio sends the message on its current M17 channel or VFO with its own callsign as "
           "sender, like a message written on the radio. It also appears in the radio's message "
           "list. Switch the radio on normally, select an M17 channel and connect it over USB."));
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
  layout->addLayout(form);

  auto buttons = new QHBoxLayout();
  _send = new QPushButton(tr("Send"));
  _send->setDefault(true);
  _check = new QPushButton(tr("Check State"));
  _check->setToolTip(tr("Ask the radio again what became of the last message."));
  _check->setEnabled(false);
  buttons->addWidget(_send);
  buttons->addStretch(1);
  buttons->addWidget(_check);
  layout->addLayout(buttons);

  _list = new QTreeWidget();
  _list->setRootIsDecorated(false);
  _list->setAlternatingRowColors(true);
  _list->setHeaderLabels({ tr("Time"), tr("To"), tr("Message"), tr("State") });
  _list->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
  _list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  _list->header()->setSectionResizeMode(2, QHeaderView::Stretch);
  _list->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
  layout->addWidget(_list, 1);

  _status = new QLabel(tr("No message sent yet."));
  _status->setWordWrap(true);
  layout->addWidget(_status);

  auto close = new QDialogButtonBox(QDialogButtonBox::Close);
  layout->addWidget(close);

  _timer.setInterval(PollMs);
  connect(&_timer, &QTimer::timeout, this, &SmsDialog::poll);
  connect(_send, &QPushButton::clicked, this, &SmsDialog::send);
  connect(_check, &QPushButton::clicked, this, &SmsDialog::checkNow);
  connect(_text, &QPlainTextEdit::textChanged, this, &SmsDialog::updateCount);
  connect(close, &QDialogButtonBox::rejected, this, &QDialog::reject);
  updateCount();
}

void
SmsDialog::updateCount() {
  int n = OpenRTXSms::normalizeText(_text->toPlainText()).size();
  _count->setText(tr("%1 of %2 bytes").arg(n).arg(OpenRTXSms::MaxTextBytes));
  bool tooLong = n > OpenRTXSms::MaxTextBytes;
  _count->setStyleSheet(tooLong ? "color: #e5484d;" : QString());
  _send->setEnabled((n > 0) && (! tooLong) && (! _timer.isActive()));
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
  if (! findRadio(false))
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

  auto item = new QTreeWidgetItem(_list);
  item->setText(0, QDateTime::currentDateTime().toString("HH:mm:ss"));
  item->setText(1, ("all" == call) ? tr("ALL") : call.toUpper());
  item->setText(2, QString::fromUtf8(utf8));
  item->setToolTip(2, QString::fromUtf8(utf8));
  _list->scrollToItem(item);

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
    item->setText(3, tr("Not sent"));
    _status->setText(tr("The message was not sent: %1").arg(err.format()));
    QMessageBox::warning(this, tr("Message Not Sent"), err.format());
    return;
  }

  logInfo() << "M17 message to " << call << " handed to the radio (" << utf8.size() << " bytes).";
  _text->clear();
  _current = item;
  _last = OpenRTXSms::State();
  _last.kind = OpenRTXSms::State::Kind::Queued;
  setLastState(OpenRTXSms::stateText(_last));
  _failures = 0;
  _since.start();
  _check->setEnabled(true);
  _timer.start();
  updateCount();
}

bool
SmsDialog::askState(OpenRTXSms::State &state, QString &error) {
  ErrorStack err;
  if (_port.isValid()) {
    OpenRTXXModemInterface dev(_port, err);
    if (dev.isOpen()) {
      bool ok = dev.readSmsState(state, err);
      dev.close();
      if (ok)
        return true;
    }
  }
  // The radio may have come back on another port (cable plugged again, restart).
  if (findRadio(true)) {
    ErrorStack err2;
    OpenRTXXModemInterface dev(_port, err2);
    if (dev.isOpen()) {
      bool ok = dev.readSmsState(state, err2);
      dev.close();
      if (ok)
        return true;
      error = err2.format();
      return false;
    }
  }
  error = err.format();
  if (error.isEmpty())
    error = tr("Radio not found.");
  return false;
}

void
SmsDialog::poll() {
  OpenRTXSms::State state; QString error;
  if (! askState(state, error)) {
    _failures++;
    _status->setText(tr("Connection to the radio lost (%1). The radio keeps the message and sends "
                        "it anyway; qRTX keeps asking.").arg(error));
    if (_failures >= MaxFailures) {
      _timer.stop();
      setLastState(tr("Unknown (radio not reachable)"));
      _status->setText(tr("The radio could not be reached for %1 s. The message may still have "
                          "been sent: check the message list on the radio or press Check State "
                          "once the radio is connected again.").arg(MaxFailures*PollMs/1000));
      updateCount();
    }
    return;
  }
  _failures = 0;
  _last = state;
  setLastState(OpenRTXSms::stateText(state));
  bool done = false;
  if (state.pending()) {
    done = _since.elapsed() > SendTimeoutMs;
    if (done)
      setLastState(tr("%1 (still not finished after %2 s)").arg(OpenRTXSms::stateText(state))
                   .arg(SendTimeoutMs/1000));
  } else if (OpenRTXSms::State::Kind::Sent == state.kind) {
    // Wait a little for an echo (echo service, reflector), then stop.
    done = _since.elapsed() > EchoWaitMs;
  } else {
    done = true;
  }
  if (done) {
    _timer.stop();
    _status->setText(tr("Last message: %1.").arg(_current ? _current->text(3) : QString()));
    updateCount();
  }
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
  setLastState(OpenRTXSms::stateText(state));
  _status->setText(tr("Last message: %1.").arg(OpenRTXSms::stateText(state)));
}

void
SmsDialog::setLastState(const QString &text) {
  if (_current)
    _current->setText(3, text);
}
