#include "m17chatview.hh"
#include "config.hh"
#include "contact.hh"
#include "logger.hh"
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollBar>
#include <QStandardPaths>
#include <QStyledItemDelegate>
#include <QTextLayout>
#include <QVBoxLayout>
#include <QtConcurrent>

typedef OpenRTXChatLink::Result Result;

/** How often the radio is asked: while a message is being sent, while the page is visible and
 * while another page is. */
static constexpr int SendingMs = 1000, VisibleMs = 4000, HiddenMs = 15000;
/** Every message header is read again after this time. */
static constexpr int FullMs = 60000;
/** How long the state is asked after sending, the echo service may return the message. */
static constexpr int EchoMs = 30000;
/** Give up following a message that the radio never finishes. */
static constexpr int GiveUpMs = 120000;
/** Failed polls in a row before the page says so, a single one may be a hiccup. */
static constexpr int MaxFailures = 2;

/** Item data of both lists. */
enum Role {
  KindRole = Qt::UserRole, IdRole, KeyRole, TextRole, MetaRole, SenderRole, OutgoingRole, FailedRole,
  TimeRole, UnreadRole
};
/** Kinds of rows between the messages. */
enum Kind { MessageRow, DayRow, NewRow };


/* ********************************************************************************************* *
 * Painting
 * ********************************************************************************************* */
static const QColor Accent("#c8161d"), Ink("#1b2229"), Muted("#66727f"), Line("#d7dde3"),
  OwnBubble("#d8e6f3");

/** Lays out @c text in @c width and returns the space it needs. */
static QSizeF
layoutText(QTextLayout &layout, const QString &text, const QFont &font, qreal width) {
  QString t = text;
  t.replace('\n', QChar::LineSeparator);
  QTextOption option;
  option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
  layout.setText(t);
  layout.setFont(font);
  layout.setTextOption(option);
  qreal y = 0, w = 0;
  layout.beginLayout();
  while (true) {
    QTextLine line = layout.createLine();
    if (! line.isValid())
      break;
    line.setLineWidth(width);
    line.setPosition(QPointF(0, y));
    y += line.height();
    w = qMax(w, line.naturalTextWidth());
  }
  layout.endLayout();
  return QSizeF(qCeil(w), qCeil(y));
}

static QFont
scaled(const QFont &font, qreal factor, bool bold=false) {
  QFont f = font;
  f.setPointSizeF(font.pointSizeF()*factor);
  f.setBold(bold);
  return f;
}

namespace {
/** Draws a message as a bubble, own ones on the right, and the rows between the messages. */
class BubbleDelegate: public QStyledItemDelegate
{
public:
  using QStyledItemDelegate::QStyledItemDelegate;

  static constexpr int Pad = 10, Gap = 4, Side = 14;

  struct Geometry { QSizeF sender, text, meta, bubble; };

  static Geometry measure(const QModelIndex &index, const QFont &font, int width, QTextLayout &text) {
    Geometry g;
    const qreal max = qBound(160., width*0.72, 560.) - 2*Pad;
    g.text = layoutText(text, index.data(TextRole).toString(), font, max);
    QTextLayout meta;
    g.meta = layoutText(meta, index.data(MetaRole).toString(), scaled(font, 0.8), max);
    if (! index.data(SenderRole).toString().isEmpty()) {
      QFontMetricsF fm(scaled(font, 0.85, true));
      g.sender = QSizeF(qMin(max, fm.horizontalAdvance(index.data(SenderRole).toString())+2),
                        fm.height() + 2);
    }
    g.bubble = QSizeF(qMax(qMax(g.text.width(), g.meta.width()), g.sender.width()) + 2*Pad,
                      g.sender.height() + g.text.height() + 3 + g.meta.height() + 2*7);
    return g;
  }

  /** Width of the list, item rectangles are not known yet when it asks for sizes. */
  static int listWidth(const QStyleOptionViewItem &option) {
    auto view = qobject_cast<const QAbstractItemView *>(option.widget);
    return view ? view->viewport()->width() : option.rect.width();
  }

  QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override {
    const int width = listWidth(option);
    if (MessageRow != index.data(KindRole).toInt())
      return QSize(width, QFontMetrics(option.font).height() + 18);
    QTextLayout text;
    return QSize(width, qCeil(measure(index, option.font, width, text).bubble.height()) + 2*Gap);
  }

  void paint(QPainter *p, const QStyleOptionViewItem &option,
             const QModelIndex &index) const override {
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    const QRectF row = option.rect;
    const int kind = index.data(KindRole).toInt();

    if (MessageRow != kind) {
      const bool fresh = (NewRow == kind);
      const QString label = index.data(TextRole).toString();
      p->setFont(scaled(option.font, 0.85, true));
      const qreal w = p->fontMetrics().horizontalAdvance(label) + 24;
      const qreal y = row.center().y();
      p->setPen(QPen(fresh ? Accent : Line, 1));
      p->drawLine(QPointF(row.left()+Side, y), QPointF(row.center().x()-w/2, y));
      p->drawLine(QPointF(row.center().x()+w/2, y), QPointF(row.right()-Side, y));
      p->setPen(fresh ? Accent : Muted);
      p->drawText(row, Qt::AlignCenter, label);
      p->restore();
      return;
    }

    QTextLayout text;
    const Geometry g = measure(index, option.font, qRound(row.width()), text);
    const bool own = index.data(OutgoingRole).toBool(), failed = index.data(FailedRole).toBool();
    QRectF bubble(QPointF(own ? row.right()-Side-g.bubble.width() : row.left()+Side,
                          row.top()+Gap), g.bubble);
    p->setPen(QPen(failed ? Accent : (own ? OwnBubble.darker(108) : Line), 1));
    p->setBrush(own ? OwnBubble : QColor(Qt::white));
    p->drawRoundedRect(bubble.adjusted(0.5, 0.5, -0.5, -0.5), 10, 10);

    QPointF pos = bubble.topLeft() + QPointF(Pad, 7);
    if (! g.sender.isEmpty()) {
      p->setFont(scaled(option.font, 0.85, true));
      p->setPen(Accent);
      p->drawText(QRectF(pos, g.sender), Qt::AlignLeft|Qt::AlignTop,
                  index.data(SenderRole).toString());
      pos.ry() += g.sender.height();
    }
    p->setPen(Ink);
    text.draw(p, pos);
    pos.ry() += g.text.height() + 3;

    QTextLayout meta;
    layoutText(meta, index.data(MetaRole).toString(), scaled(option.font, 0.8), g.bubble.width()-2*Pad);
    p->setPen(failed ? Accent : Muted);
    // Own messages have their state at the right edge, like the bubble itself.
    meta.draw(p, QPointF(own ? bubble.right()-Pad-g.meta.width() : pos.x(), pos.y()));
    p->restore();
  }
};

/** Draws a conversation: name, time, the newest message and the number of unread ones. */
class ConversationDelegate: public QStyledItemDelegate
{
public:
  using QStyledItemDelegate::QStyledItemDelegate;

  QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const override {
    return QSize(100, 2*QFontMetrics(option.font).height() + 24);
  }

  void paint(QPainter *p, const QStyleOptionViewItem &option,
             const QModelIndex &index) const override {
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    if (option.state & QStyle::State_Selected) {
      p->fillRect(option.rect, option.palette.color(QPalette::Highlight));
      p->fillRect(QRect(option.rect.topLeft(), QSize(3, option.rect.height())), Accent);
    } else if (option.state & QStyle::State_MouseOver) {
      p->fillRect(option.rect, option.palette.color(QPalette::AlternateBase));
    }
    p->setPen(QColor("#edf0f3"));
    p->drawLine(option.rect.bottomLeft(), option.rect.bottomRight());

    const int unread = index.data(UnreadRole).toInt();
    QRect area = option.rect.adjusted(14, 9, -12, -9);
    const int half = area.height()/2;
    QRect top(area.left(), area.top(), area.width(), half);
    QRect bottom(area.left(), area.top()+half, area.width(), half);

    p->setFont(scaled(option.font, 0.8));
    p->setPen(unread ? Accent : Muted);
    const QString time = index.data(TimeRole).toString();
    p->drawText(top, Qt::AlignRight|Qt::AlignVCenter, time);
    top.setRight(top.right() - p->fontMetrics().horizontalAdvance(time) - 8);

    p->setFont(scaled(option.font, 1.0, true));
    p->setPen(Ink);
    p->drawText(top, Qt::AlignLeft|Qt::AlignVCenter,
                p->fontMetrics().elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight,
                                            top.width()));
    if (unread) {
      p->setFont(scaled(option.font, 0.8, true));
      const QString count = QString::number(unread);
      const int h = p->fontMetrics().height() + 2;
      const int w = qMax(h, p->fontMetrics().horizontalAdvance(count) + 10);
      QRect badge(bottom.right()-w+1, bottom.center().y()-h/2+1, w, h);
      p->setPen(Qt::NoPen);
      p->setBrush(Accent);
      p->drawRoundedRect(badge, h/2., h/2.);
      p->setPen(Qt::white);
      p->drawText(badge, Qt::AlignCenter, count);
      bottom.setRight(badge.left() - 8);
    }
    p->setFont(scaled(option.font, 0.9, unread > 0));
    p->setPen(unread ? Ink : Muted);
    p->drawText(bottom, Qt::AlignLeft|Qt::AlignVCenter,
                p->fontMetrics().elidedText(index.data(TextRole).toString(), Qt::ElideRight,
                                            bottom.width()));
    p->restore();
  }
};
}


/* ********************************************************************************************* *
 * Texts
 * ********************************************************************************************* */
static QString
conversationTitle(const QString &key) {
  if ("ALL" == key)
    return M17ChatView::tr("ALL (broadcast)");
  if ("ECHO" == key)
    return M17ChatView::tr("ECHO (test service)");
  return key.isEmpty() ? M17ChatView::tr("Unknown station") : key;
}

static QString
dayText(const QDate &day) {
  const QDate today = QDate::currentDate();
  if (day == today)
    return M17ChatView::tr("Today");
  if (day == today.addDays(-1))
    return M17ChatView::tr("Yesterday");
  return QLocale().toString(day, "ddd, d MMM yyyy");
}

static QString
shortTime(const QDateTime &time) {
  if (time.date() == QDate::currentDate())
    return time.toString("HH:mm");
  return time.toString("dd.MM.");
}

static QString
statusText(const OpenRTXChat::Message &m) {
  if ("queued" == m.status)
    return M17ChatView::tr("Waiting for the radio");
  if ("unknown" == m.status)
    return M17ChatView::tr("Not known whether it was sent");
  if (("failed" == m.status) && (! m.reason.isEmpty()))
    return m.reason;
  return OpenRTXSms::statusText(m.status);
}

static QString
metaText(const OpenRTXChat::Message &m) {
  QStringList parts;
  // Without a clock on the radio, the time of this computer is only when qRTX saw the message.
  parts.append(m.time.isValid() || m.local
               ? m.shownTime().toString("HH:mm") : M17ChatView::tr("no time"));
  if (m.outgoing)
    parts.append(statusText(m));
  else if (! m.via.isEmpty())
    parts.append(M17ChatView::tr("via %1").arg(m.via.toUpper()));
  return parts.join(QString::fromUtf8("  \u00b7  "));
}


/* ********************************************************************************************* *
 * View
 * ********************************************************************************************* */
M17ChatView::M17ChatView(Config *config, QWidget *parent)
  : QWidget(parent), _config(config)
{
  auto layout = new QHBoxLayout(this);
  layout->setSpacing(14);

  _conversations = new QListWidget();
  _conversations->setObjectName("conversations");
  _conversations->setItemDelegate(new ConversationDelegate(_conversations));
  _conversations->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  _conversations->setMouseTracking(true);
  _conversations->setFixedWidth(250);
  layout->addWidget(_conversations);

  auto right = new QVBoxLayout();
  right->setSpacing(8);
  layout->addLayout(right, 1);

  auto head = new QHBoxLayout();
  auto names = new QVBoxLayout();
  names->setSpacing(0);
  _title = new QLabel();
  _title->setObjectName("cardTitle");
  _title->setTextFormat(Qt::PlainText);
  _subtitle = new QLabel();
  _subtitle->setObjectName("cardHint");
  _subtitle->setTextFormat(Qt::PlainText);
  names->addWidget(_title);
  names->addWidget(_subtitle);
  head->addLayout(names, 1);
  _remove = new QPushButton(tr("Delete"));
  _remove->setToolTip(tr("Delete this conversation or all messages, on this computer and on the "
                         "radio. For a single message, right-click it."));
  auto removeMenu = new QMenu(_remove);
  _removeConversation = removeMenu->addAction(tr("This Conversation..."), this,
                                              &M17ChatView::removeConversation);
  _removeAll = removeMenu->addAction(tr("All Messages..."), this, &M17ChatView::removeAll);
  _remove->setMenu(removeMenu);
  head->addWidget(_remove);
  right->addLayout(head);

  _messages = new QListWidget();
  _messages->setObjectName("messages");
  _messages->setItemDelegate(new BubbleDelegate(_messages));
  _messages->setSelectionMode(QAbstractItemView::NoSelection);
  _messages->setFocusPolicy(Qt::NoFocus);
  _messages->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  _messages->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
  // The width of the bubbles depends on that of the list.
  _messages->setResizeMode(QListView::Adjust);
  _messages->setContextMenuPolicy(Qt::CustomContextMenu);
  right->addWidget(_messages, 1);

  _radio = new QLabel();
  _radio->setObjectName("chatNotice");
  _radio->setWordWrap(true);
  _radio->setTextFormat(Qt::PlainText);
  right->addWidget(_radio);

  auto input = new QHBoxLayout();
  _text = new QPlainTextEdit();
  _text->setObjectName("chatInput");
  _text->setTabChangesFocus(true);
  _text->setFixedHeight(3*QFontMetrics(_text->font()).lineSpacing() + 16);
  _text->installEventFilter(this);
  input->addWidget(_text, 1);
  _send = new QPushButton(tr("Send"));
  _send->setObjectName("primary");
  input->addWidget(_send, 0, Qt::AlignBottom);
  right->addLayout(input);

  auto foot = new QHBoxLayout();
  _hint = new QLabel(tr("Enter sends on the current M17 channel. \"Sent\" means transmitted, stations do not "
                        "confirm reception."));
  _hint->setObjectName("cardHint");
  _hint->setWordWrap(true);
  foot->addWidget(_hint, 1);
  _count = new QLabel();
  _count->setObjectName("cardHint");
  foot->addWidget(_count, 0, Qt::AlignTop);
  right->addLayout(foot);

  connect(_conversations, &QListWidget::currentItemChanged, this, &M17ChatView::conversationSelected);
  connect(_messages, &QListWidget::customContextMenuRequested, this, &M17ChatView::messageMenu);
  connect(_send, &QPushButton::clicked, this, &M17ChatView::send);
  connect(_text, &QPlainTextEdit::textChanged, this, &M17ChatView::updateInput);
  connect(&_poll, &QFutureWatcherBase::finished, this, &M17ChatView::polled);
  connect(&_sending, &QFutureWatcherBase::finished, this, &M17ChatView::sent);
  connect(&_removing, &QFutureWatcherBase::finished, this, &M17ChatView::removed);
  connect(&_timer, &QTimer::timeout, this, &M17ChatView::tick);

  load();
  const QList<OpenRTXChat::Conversation> known = _chat.conversations();
  _startKey = known.isEmpty();
  _key = _startKey ? QString("ALL") : known.first().key;
  showAll();
  showRadio();
  _timer.start(500);
}

M17ChatView::~M17ChatView() {
  // The workers use nothing of this view, but the program must not end in the middle of a command.
  _poll.waitForFinished();
  _sending.waitForFinished();
  _removing.waitForFinished();
}

QString
M17ChatView::historyFile() {
  return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
      + "/m17-messages.json";
}

void
M17ChatView::load() {
  QFile file(historyFile());
  if (! file.exists())
    return;
  if (file.open(QIODevice::ReadOnly) && _chat.fromJson(file.readAll()))
    return;
  file.close();
  // Never overwrite a history that cannot be read: put it aside and start a new one.
  const QString aside = historyFile() + "."
      + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss") + ".bad";
  _canSave = QFile::rename(historyFile(), aside);
  logError() << "Cannot read the M17 message history " << historyFile()
             << (_canSave ? ", moved to " + aside : QString(", new messages are not saved")) << ".";
}

void
M17ChatView::save() {
  if (! _canSave)
    return;
  QDir().mkpath(QFileInfo(historyFile()).path());
  QSaveFile file(historyFile());
  if ((! file.open(QIODevice::WriteOnly)) || (file.write(_chat.toJson()) < 0) || (! file.commit()))
    logError() << "Cannot save the M17 message history: " << file.errorString() << ".";
}

int
M17ChatView::unread() const {
  return _chat.unread();
}

void
M17ChatView::setRadio(const QString &port, const QString &ident) {
  const QStringList words = ident.split(' ', Qt::SkipEmptyParts);
  const bool canSms = words.contains("SMS"), canDelete = words.contains("SMSDEL");
  if ((port == _port) && (canSms == _canSms) && (canDelete == _canDelete))
    return;
  _port = port;
  _canSms = canSms;
  _canDelete = canDelete;
  _cache = OpenRTXChatLink::Cache();
  _result = Result::GaveWay;
  _failures = 0;
  _outdated = _poll.isRunning();
  _sincePoll.invalidate();
  showRadio();
  updateInput();
}

bool
M17ChatView::watching() const {
  return isVisible() && window()->isActiveWindow();
}

void
M17ChatView::showEvent(QShowEvent *event) {
  QWidget::showEvent(event);
  _sincePoll.invalidate();   // read at once
  // Messages that came in while another page was open are marked as new.
  findFirstNew();
  showMessages();
  _text->setFocus();
  // The list had no size while it was hidden.
  QTimer::singleShot(0, this, [this]() { _messages->scrollToBottom(); });
}

bool
M17ChatView::eventFilter(QObject *object, QEvent *event) {
  if ((object == _text) && (QEvent::KeyPress == event->type())) {
    auto key = static_cast<QKeyEvent *>(event);
    if (((Qt::Key_Return == key->key()) || (Qt::Key_Enter == key->key()))
        && (! (key->modifiers() & Qt::ShiftModifier))) {
      // Holding the key must not send again.
      if (! key->isAutoRepeat())
        send();
      return true;
    }
  }
  return QWidget::eventFilter(object, event);
}

/* ---- Radio ------------------------------------------------------------------------------- */
void
M17ChatView::tick() {
  // The user returned to the window: the open conversation counts as seen now.
  if (watching() && _chat.markSeen(_key)) {
    save();
    showConversations();
    emit unreadChanged(_chat.unread());
  }

  if (_follow) {
    const OpenRTXChat::Message *m = _chat.message(_follow);
    if ((nullptr == m) || (! (m->pending() || ("sent" == m->status)))
        || (("sent" == m->status) && (("ECHO" != _sendKey) || (_sinceSend.elapsed() > EchoMs)))) {
      _follow = 0;
    } else if (_sinceSend.elapsed() > GiveUpMs) {
      _chat.setStatus(_follow, "unknown");
      _follow = 0;
      save();
      showAll();
    }
    if (0 == _follow)
      updateInput();
  }

  const int interval = _follow ? SendingMs : (isVisible() ? VisibleMs : HiddenMs);
  if ((! _sincePoll.isValid()) || (_sincePoll.elapsed() >= interval))
    startPoll();
}

void
M17ChatView::startPoll() {
  // A modal window may be about to use the radio.
  if (_port.isEmpty() || (! _canSms) || _poll.isRunning() || _sending.isRunning()
      || _removing.isRunning() || QApplication::activeModalWidget())
    return;
  if ((! _sinceFull.isValid()) || (_sinceFull.elapsed() > FullMs))
    _cache.valid = false;
  if (! _cache.valid)
    _sinceFull.start();
  const QString port = _port;
  const OpenRTXChatLink::Cache cache = _cache;
  const bool state = (0 != _follow);
  _poll.setFuture(QtConcurrent::run([port, cache, state]() {
    return OpenRTXChatLink::poll(port, cache, state);
  }));
}

void
M17ChatView::polled() {
  const OpenRTXChatLink::Poll res = _poll.result();
  _sincePoll.start();
  if (_outdated) {
    _outdated = false;
    _sincePoll.invalidate();
    return;
  }
  if (Result::GaveWay == res.result)
    return;

  if (res.haveState)
    applyState(res.state);
  _error = res.error;
  if (Result::Failed == res.result) {
    _failures++;
    _cache.valid = false;   // the radio may have restarted
    if (_failures >= MaxFailures)
      _result = res.result;
  } else {
    _failures = 0;
    _result = res.result;
  }

  bool changed = res.haveState;
  if (Result::Ok == res.result) {
    _cache = res.cache;
    changed |= _chat.merge(_cache.list(), QDateTime::currentDateTime());
  } else if (Result::NotM17 == res.result) {
    _cache = OpenRTXChatLink::Cache();
  }
  if (changed) {
    // Without a history the page starts with ALL. Go on to the newest conversation, else an answer
    // to it is easily broadcast by mistake.
    if (_startKey) {
      const QList<OpenRTXChat::Conversation> found = _chat.conversations();
      if ((! found.isEmpty()) && _text->toPlainText().isEmpty())
        openConversation(found.first().key);
      _startKey = false;
    }
    if (watching())
      _chat.markSeen(_key);
    save();
    showAll();
    emit unreadChanged(_chat.unread());
  }
  showRadio();
  updateInput();
}

void
M17ChatView::applyState(const OpenRTXSms::State &state) {
  typedef OpenRTXSms::State::Kind Kind;
  switch (state.kind) {
  case Kind::Queued: _chat.setStatus(_follow, "queued"); break;
  case Kind::Sending: _chat.setStatus(_follow, "sending"); break;
  case Kind::Sent: _chat.setStatus(_follow, "sent"); break;
  case Kind::Echoed: _chat.setStatus(_follow, "echoed"); break;
  case Kind::Failed: _chat.setStatus(_follow, "failed", OpenRTXSms::stateText(state)); break;
  // The radio forgot the message, it was restarted.
  case Kind::Idle: _chat.setStatus(_follow, "unknown"); break;
  case Kind::Unknown: break;
  }
}

void
M17ChatView::send() {
  if (! _send->isEnabled())
    return;
  QString dest;
  const QByteArray utf8 = OpenRTXSms::normalizeText(_text->toPlainText());
  if (utf8.isEmpty() || (! OpenRTXSms::validDestination(_key, &dest)))
    return;
  _sendKey = _key;
  _sendText = QString::fromUtf8(utf8);
  _error.clear();
  const QString port = _port;
  _sending.setFuture(QtConcurrent::run([port, dest, utf8]() {
    return OpenRTXChatLink::send(port, dest, utf8);
  }));
  updateInput();
}

void
M17ChatView::sent() {
  const OpenRTXChatLink::Sent res = _sending.result();
  if (! res.accepted) {
    // The text stays in the field for another try.
    logWarn() << "M17 message not sent: " << res.error;
    updateInput();
    QMessageBox::warning(this, tr("Message Not Sent"), res.error);
    return;
  }

  logInfo() << "M17 message to " << _sendKey << " handed to the radio.";
  _follow = _chat.addOutgoing(_sendKey, _sendText, QDateTime::currentDateTime());
  _sinceSend.start();
  _sincePoll.invalidate();
  _drafts.remove(_sendKey);
  if (_key == _sendKey)
    _text->clear();
  _firstNew = 0;
  save();
  showAll();
  _messages->scrollToBottom();
  updateInput();
}

void
M17ChatView::showRadio() {
  QString text;
  if (_port.isEmpty())
    text = tr("No radio connected. The history stays readable.");
  else if (! _canSms)
    text = tr("The firmware of the radio cannot exchange messages with qRTX yet. Update it first.");
  else if (Result::NotM17 == _result)
    text = tr("The radio is not in M17 mode. It receives, shows and sends messages only on an M17 "
              "channel or VFO.");
  else if (Result::Failed == _result)
    text = tr("The radio does not answer. qRTX keeps asking.");
  _radio->setText(text);
  _radio->setToolTip((Result::Failed == _result) ? _error.trimmed() : QString());
  _radio->setVisible(! text.isEmpty());
}

void
M17ChatView::updateInput() {
  const int bytes = OpenRTXSms::normalizeText(_text->toPlainText()).size();
  const bool tooLong = bytes > OpenRTXSms::MaxTextBytes;
  _count->setText(tr("%1 of %2 bytes").arg(bytes).arg(OpenRTXSms::MaxTextBytes));
  _count->setStyleSheet(tooLong ? "color: #c8161d; font-weight: 600;" : QString());

  const OpenRTXChat::Message *last = _follow ? _chat.message(_follow) : nullptr;
  _remove->setEnabled((! _removing.isRunning()) && (! _sending.isRunning())
                      && (_removeConversation->isEnabled() || _removeAll->isEnabled()));
  const bool busy = _sending.isRunning() || _removing.isRunning() || (last && last->pending());
  const bool validKey = OpenRTXSms::validDestination(_key);
  const bool ready = (! _port.isEmpty()) && _canSms;
  _send->setEnabled(ready && validKey && (! busy) && (bytes > 0) && (! tooLong));
  _send->setText(busy ? tr("Sending...") : ("ALL" == _key) ? tr("Send to ALL") : tr("Send"));
  // While the text goes over, changing it would lose the change.
  _text->setReadOnly(_sending.isRunning());
  _text->setEnabled(validKey);
  _text->setPlaceholderText(
        ! validKey ? tr("qRTX cannot send to this address.")
                   : "ALL" == _key ? tr("Message to everyone on the channel")
                                   : tr("Message to %1").arg(_key));
}

/* ---- Lists ------------------------------------------------------------------------------- */
QString
M17ChatView::contactName(const QString &key) const {
  if (nullptr == _config)
    return QString();
  for (int i=0; i<_config->contacts()->count(); i++) {
    auto contact = _config->contacts()->contact(i);
    if (! contact->is<M17Contact>())
      continue;
    M17Contact *m17 = contact->as<M17Contact>();
    if ((! m17->isBroadcast()) && (OpenRTXChat::station(m17->call()) == key)
        && (0 != m17->name().compare(key, Qt::CaseInsensitive)))
      return m17->name();
  }
  return QString();
}

void
M17ChatView::showAll() {
  showConversations();
  showMessages();
}

void
M17ChatView::showConversations() {
  QList<OpenRTXChat::Conversation> list = _chat.conversations();
  auto add = [&list](const QString &key, int pos) {
    for (const OpenRTXChat::Conversation &c: list)
      if (c.key == key)
        return;
    OpenRTXChat::Conversation c;
    c.key = key;
    list.insert(pos, c);
  };
  for (const QString &key: _started)
    add(key, 0);
  // Always there, so that the first message needs no "New Message".
  add("ALL", list.size());
  add("ECHO", list.size());

  const QSignalBlocker block(_conversations);
  const int scroll = _conversations->verticalScrollBar()->value();
  _conversations->clear();
  for (const OpenRTXChat::Conversation &c: list) {
    auto item = new QListWidgetItem(conversationTitle(c.key), _conversations);
    item->setData(KeyRole, c.key);
    item->setData(UnreadRole, c.unread);
    QString text = tr("No messages yet");
    if (c.last.id) {
      text = c.last.text.simplified();
      if (c.last.outgoing)
        text = tr("You: %1").arg(text);
      else if ("ALL" == c.key)
        text = OpenRTXChat::station(c.last.sender) + ": " + text;
      item->setData(TimeRole, shortTime(c.last.shownTime()));
    }
    item->setData(TextRole, text);
    if (c.key == _key)
      _conversations->setCurrentItem(item);
  }
  _conversations->verticalScrollBar()->setValue(scroll);
}

void
M17ChatView::showMessages() {
  _title->setText(conversationTitle(_key));
  QString about = contactName(_key);
  if ("ALL" == _key)
    about = tr("Messages to everyone. Answers here go to everyone too.");
  else if ("ECHO" == _key)
    about = tr("Hotspots and reflectors with an echo service send the message back.");
  _subtitle->setText(about);
  _subtitle->setVisible(! about.isEmpty());

  const QList<OpenRTXChat::Message> messages = _chat.messages(_key);
  _removeConversation->setEnabled(! messages.isEmpty());
  // Also for messages deleted here before that are still on the radio
  _removeAll->setEnabled(! _chat.removable().isEmpty());

  // Stay at the newest message, but do not pull the user away from older ones.
  QScrollBar *bar = _messages->verticalScrollBar();
  const bool atEnd = bar->value() >= bar->maximum() - 4;
  const int scroll = bar->value();
  _messages->clear();
  auto divider = [this](Kind kind, const QString &text) {
    auto item = new QListWidgetItem(_messages);
    item->setData(KindRole, kind);
    item->setData(TextRole, text);
  };
  QDate day;
  for (const OpenRTXChat::Message &m: messages) {
    const QDate d = m.shownTime().date();
    if (d != day) {
      day = d;
      divider(DayRow, dayText(d));
    }
    if (m.id == _firstNew)
      divider(NewRow, tr("New"));
    auto item = new QListWidgetItem(_messages);
    item->setData(KindRole, MessageRow);
    item->setData(IdRole, m.id);
    item->setData(TextRole, m.text);
    item->setData(MetaRole, metaText(m));
    item->setData(OutgoingRole, m.outgoing);
    item->setData(FailedRole, "failed" == m.status);
    // In a conversation with one station it is clear who wrote.
    if ((! m.outgoing) && (OpenRTXChat::station(m.sender) != _key))
      item->setData(SenderRole, m.sender.simplified().toUpper());
    // Screen readers, the bubble itself is painted.
    item->setData(Qt::AccessibleTextRole,
                  QString("%1: %2 (%3)").arg(m.outgoing ? tr("You") : m.sender.toUpper(), m.text,
                                             metaText(m)));
  }
  if (atEnd)
    _messages->scrollToBottom();
  else
    bar->setValue(scroll);
}

void
M17ChatView::conversationSelected() {
  auto item = _conversations->currentItem();
  if (item && (item->data(KeyRole).toString() != _key))
    openConversation(item->data(KeyRole).toString());
}

void
M17ChatView::findFirstNew() {
  _firstNew = 0;
  for (const OpenRTXChat::Message &m: _chat.messages(_key)) {
    if (! m.seen) {
      _firstNew = m.id;
      return;
    }
  }
}

void
M17ChatView::openConversation(const QString &key) {
  _drafts.insert(_key, _text->toPlainText());
  _startKey = false;
  _key = key;
  findFirstNew();
  if (_chat.markSeen(key))
    save();
  showAll();
  _messages->scrollToBottom();
  _text->setPlainText(_drafts.value(key));
  _text->moveCursor(QTextCursor::End);
  updateInput();
  _text->setFocus();
  emit unreadChanged(_chat.unread());
}

void
M17ChatView::newMessage() {
  QDialog dialog(this);
  dialog.setWindowTitle(tr("New Message"));
  auto layout = new QFormLayout(&dialog);
  auto dest = new QComboBox();
  dest->setEditable(true);
  dest->setMinimumWidth(280);
  for (int i=0; _config && (i<_config->contacts()->count()); i++) {
    auto contact = _config->contacts()->contact(i);
    if (! contact->is<M17Contact>())
      continue;
    M17Contact *m17 = contact->as<M17Contact>();
    if (m17->isBroadcast() || (! OpenRTXSms::validDestination(m17->call())))
      continue;
    const QString call = m17->call().toUpper();
    dest->addItem(call == m17->name().toUpper() ? call : QString("%1 (%2)").arg(call, m17->name()),
                  call);
  }
  dest->setCurrentIndex(-1);
  dest->lineEdit()->setPlaceholderText(tr("Callsign"));
  dest->setToolTip(tr("A station of the codeplug or any callsign (letters, digits, '-', '/' and "
                      "'.', at most %1 characters).").arg(OpenRTXSms::MaxCallLength));
  layout->addRow(tr("To"), dest);
  auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
  layout->addRow(buttons);
  connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  auto callsign = [dest]() {
    // A typed callsign has no item data.
    const int item = dest->findText(dest->currentText());
    QString call = (item >= 0) ? dest->itemData(item).toString() : dest->currentText();
    return OpenRTXSms::validDestination(call, &call) ? call.toUpper() : QString();
  };
  auto check = [buttons, callsign]() {
    buttons->button(QDialogButtonBox::Ok)->setEnabled(! callsign().isEmpty());
  };
  connect(dest, &QComboBox::currentTextChanged, &dialog, check);
  check();
  if (QDialog::Accepted != dialog.exec())
    return;

  const QString key = callsign();
  if (! _started.contains(key))
    _started.append(key);
  openConversation(key);
}

void
M17ChatView::messageMenu(const QPoint &pos) {
  auto item = _messages->itemAt(pos);
  if ((nullptr == item) || (MessageRow != item->data(KindRole).toInt()))
    return;
  const OpenRTXChat::Message *found = _chat.message(item->data(IdRole).toUInt());
  if (nullptr == found)
    return;
  const OpenRTXChat::Message m = *found;

  QMenu menu;
  connect(menu.addAction(tr("Copy Text")), &QAction::triggered, this, [m]() {
    QApplication::clipboard()->setText(m.text);
  });
  if (m.outgoing) {
    // Only into the field: the user presses Send.
    QAction *again = menu.addAction(tr("Write Again"));
    again->setEnabled(! _text->isReadOnly());
    connect(again, &QAction::triggered, this, [this, m]() {
      _text->setPlainText(m.text);
      _text->moveCursor(QTextCursor::End);
      _text->setFocus();
    });
  } else {
    const QString sender = OpenRTXChat::station(m.sender);
    if ((sender != _key) && OpenRTXSms::validDestination(sender)) {
      connect(menu.addAction(tr("Message to %1").arg(sender)), &QAction::triggered, this,
              [this, sender]() {
        if (! _started.contains(sender))
          _started.append(sender);
        openConversation(sender);
      });
    }
  }
  menu.addSeparator();
  QAction *remove = menu.addAction(tr("Delete Message..."));
  remove->setEnabled((! m.pending()) && (! _removing.isRunning()) && (! _sending.isRunning()));
  connect(remove, &QAction::triggered, this, [this, m]() {
    QString text = m.text.simplified();
    if (text.size() > 60)
      text = text.left(57) + "...";
    askRemove(tr("Delete Message"), tr("Delete the message \"%1\"?").arg(text), {m.id});
  });
  menu.exec(_messages->viewport()->mapToGlobal(pos));
}

void
M17ChatView::removeConversation() {
  askRemove(tr("Delete Conversation"),
            tr("Delete all messages of the conversation \"%1\"?").arg(conversationTitle(_key)),
            _chat.removable(_key));
}

void
M17ChatView::removeAll() {
  askRemove(tr("Delete All Messages"), tr("Delete all messages of all conversations?"),
            _chat.removable());
}

void
M17ChatView::askRemove(const QString &title, const QString &question, const QList<quint32> &ids) {
  // Those the radio has by its list read last. One that arrived since then stays.
  QList<OpenRTXSms::Info> onRadio;
  int left = 0;
  for (quint32 id: ids) {
    const OpenRTXChat::Message *m = _chat.message(id);
    if ((nullptr == m) || (! m->onRadio))
      continue;
    left++;
    if (_cache.messages.contains(m->sequence))
      onRadio.append(_cache.messages.value(m->sequence));
  }
  const bool canDelete = (! _port.isEmpty()) && _canDelete && (Result::Ok == _result)
      && (onRadio.size() == left);

  QMessageBox box(QMessageBox::Question, title, question + " " + tr("This cannot be undone."),
                  QMessageBox::Yes|QMessageBox::Cancel, this);
  box.setDefaultButton(QMessageBox::Cancel);
  box.setTextFormat(Qt::PlainText);   // The text of a message is no HTML
  auto also = new QCheckBox(tr("Also delete on the radio (%1 there)").arg(left));
  also->setObjectName("alsoOnRadio");
  also->setChecked(canDelete);
  if (left)
    box.setCheckBox(also);
  else
    also->setParent(&box);
  if (left && (! canDelete)) {
    also->setEnabled(false);
    QString why;
    if (_port.isEmpty())
      why = tr("No radio is connected.");
    else if (! _canDelete)
      why = tr("The firmware of the radio cannot delete messages from qRTX yet. Update it first.");
    else if (Result::NotM17 == _result)
      why = tr("The radio is not in M17 mode.");
    else
      why = tr("The messages of the radio have not been read yet. Try again in a moment.");
    box.setInformativeText(why + " " + tr("The radio keeps its messages, they do not come back "
                                          "here."));
  }
  if (QMessageBox::Yes != box.exec())
    return;

  if ((0 == left) || (! also->isChecked())) {
    removeHere(ids);
    return;
  }
  _removeIds.clear();
  for (quint32 id: ids) {
    const OpenRTXChat::Message *m = _chat.message(id);
    _removeIds.insert(id, (m && m->onRadio) ? m->sequence : 0);
  }
  const QString port = _port;
  _removing.setFuture(QtConcurrent::run([port, onRadio]() {
    return OpenRTXChatLink::remove(port, onRadio);
  }));
  updateInput();
}

void
M17ChatView::removed() {
  const OpenRTXChatLink::Removed res = _removing.result();
  // What the radio could not delete stays here too, for another try.
  QList<quint32> done;
  for (auto it=_removeIds.constBegin(); it!=_removeIds.constEnd(); it++) {
    if ((0 == it.value()) || res.gone.contains(it.value()))
      done.append(it.key());
  }
  const int kept = _removeIds.size() - done.size();
  _removeIds.clear();
  _sincePoll.invalidate();
  removeHere(done);
  updateInput();
  if (kept > 0) {
    logWarn() << "Messages not deleted on the radio: " << res.error;
    QMessageBox::warning(this, tr("Messages Not Deleted"),
                         tr("Messages kept, because the radio did not delete them: %1")
                         .arg(kept) + "\n\n" + res.error);
  }
}

void
M17ChatView::removeHere(const QList<quint32> &ids) {
  if (_chat.remove(ids))
    save();
  if (_chat.messages(_key).isEmpty()) {
    _started.removeAll(_key);
    const QList<OpenRTXChat::Conversation> left = _chat.conversations();
    openConversation(left.isEmpty() ? QString("ALL") : left.first().key);
    return;
  }
  showAll();
  updateInput();
  emit unreadChanged(_chat.unread());
}
