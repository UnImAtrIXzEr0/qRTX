#include "qrtxui.hh"
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QPixmap>
#include <QLabel>
#include <QFrame>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QApplication>
#include <QStyle>


static QPixmap
renderIcon(const QImage &mask, const QColor &color, int size) {
  QImage img = mask.convertToFormat(QImage::Format_ARGB32_Premultiplied)
      .scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
  QPainter p(&img);
  p.setCompositionMode(QPainter::CompositionMode_SourceIn);
  p.fillRect(img.rect(), color);
  p.end();
  return QPixmap::fromImage(img);
}

QIcon
qrtxIcon(const QString &name, const QColor &color, const QColor &active) {
  // The icons are drawn as SVG (shared/branding/icons) and committed as 48 px masks, so no SVG
  // support is needed at runtime.
  QImage mask(QString(":/qrtx/icons/%1.png").arg(name));
  if (mask.isNull())
    return QIcon();
  QIcon icon;
  QColor disabled = color; disabled.setAlphaF(0.4);
  foreach (int size, QList<int>({16, 20, 24, 32, 48})) {
    icon.addPixmap(renderIcon(mask, color, size), QIcon::Normal);
    icon.addPixmap(renderIcon(mask, disabled, size), QIcon::Disabled);
    if (active.isValid()) {
      icon.addPixmap(renderIcon(mask, active, size), QIcon::Active);
      icon.addPixmap(renderIcon(mask, active, size), QIcon::Selected);
    }
  }
  return icon;
}


PageFrame::PageFrame(const QString &title, const QString &subtitle, QWidget *content,
                     QWidget *parent)
  : QWidget(parent), _content(content)
{
  auto layout = new QVBoxLayout(this);
  layout->setContentsMargins(24, 18, 24, 12);
  layout->setSpacing(14);

  auto header = new QWidget();
  header->setObjectName("pageHeader");
  auto headerLayout = new QHBoxLayout(header);
  headerLayout->setContentsMargins(0, 0, 0, 0);
  auto texts = new QVBoxLayout();
  texts->setSpacing(2);
  auto titleRow = new QHBoxLayout();
  titleRow->setSpacing(10);
  _title = new QLabel(title); _title->setObjectName("pageTitle");
  _badge = new QLabel(); _badge->setObjectName("pageBadge"); _badge->hide();
  titleRow->addWidget(_title);
  titleRow->addWidget(_badge, 0, Qt::AlignVCenter);
  titleRow->addStretch(1);
  texts->addLayout(titleRow);
  _subtitle = new QLabel(subtitle); _subtitle->setObjectName("pageSubtitle");
  _subtitle->setWordWrap(true);
  texts->addWidget(_subtitle);
  headerLayout->addLayout(texts, 1);
  _headerActions = new QHBoxLayout();
  _headerActions->setSpacing(8);
  headerLayout->addLayout(_headerActions);

  layout->addWidget(header);
  layout->addWidget(content, 1);
  // The list views come with their own margins, the page provides them.
  if (content->layout())
    content->layout()->setContentsMargins(0, 0, 0, 0);
  foreach (QWidget *w, content->findChildren<QWidget *>()) {
    if ((w->inherits("ConfigObjectTableView") || w->inherits("ConfigObjectListView")) && w->layout())
      w->layout()->setContentsMargins(0, 0, 0, 0);
  }
}

QWidget *
PageFrame::content() const {
  return _content;
}

void
PageFrame::setTitle(const QString &title) {
  _title->setText(title);
}

void
PageFrame::setSubtitle(const QString &subtitle) {
  _subtitle->setText(subtitle);
}

void
PageFrame::setBadge(const QString &text) {
  _badge->setText(text);
  _badge->setVisible(! text.isEmpty());
}

void
PageFrame::addHeaderWidget(QWidget *widget) {
  _headerActions->addWidget(widget, 0, Qt::AlignBottom);
}


Card::Card(const QString &title, const QString &hint, QWidget *parent)
  : QFrame(parent)
{
  setObjectName("card");
  auto layout = new QVBoxLayout(this);
  layout->setContentsMargins(18, 14, 18, 16);
  layout->setSpacing(10);
  auto label = new QLabel(title); label->setObjectName("cardTitle");
  layout->addWidget(label);
  if (! hint.isEmpty()) {
    auto h = new QLabel(hint); h->setObjectName("cardHint"); h->setWordWrap(true);
    layout->addWidget(h);
  }
  _form = new QFormLayout();
  _form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
  _form->setHorizontalSpacing(18);
  _form->setVerticalSpacing(10);
  _form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  layout->addLayout(_form);
  layout->addStretch(1);
}

QFormLayout *
Card::form() const {
  return _form;
}


ChipDelegate::ChipDelegate(QObject *parent)
  : QStyledItemDelegate(parent)
{
}

static void
chipColors(const QString &text, QColor &fg, QColor &bg) {
  QString t = text.toUpper();
  if ("M17" == t || "REFLECTOR" == t) {
    fg = QColor("#b3121a"); bg = QColor("#fbe4e5");
  } else if ("FM" == t || "CALLSIGN" == t || "STATION" == t) {
    fg = QColor("#0b6e60"); bg = QColor("#d9f1ea");
  } else if ("DMR" == t) {
    fg = QColor("#8a5a00"); bg = QColor("#fbeed2");
  } else if ("AM" == t || "COMMAND" == t) {
    fg = QColor("#3d4fa1"); bg = QColor("#e3e8fb");
  } else {
    fg = QColor("#4a5561"); bg = QColor("#e8ecf0");
  }
}

void
ChipDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
                    const QModelIndex &index) const {
  QStyleOptionViewItem opt = option;
  initStyleOption(&opt, index);
  QString text = opt.text;
  // Background and selection as usual, then the chip instead of the text.
  QStyle *style = opt.widget ? opt.widget->style() : QApplication::style();
  style->drawPrimitive(QStyle::PE_PanelItemViewItem, &opt, painter, opt.widget);
  if (text.isEmpty())
    return;
  QColor fg, bg; chipColors(text, fg, bg);
  QFont f = opt.font; f.setBold(true); f.setPointSizeF(f.pointSizeF()*0.85);
  QFontMetrics fm(f);
  int w = fm.horizontalAdvance(text) + 16, h = fm.height() + 6;
  QRect r(opt.rect.left() + 6, opt.rect.center().y() - h/2 + 1, w, h);
  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);
  painter->setPen(Qt::NoPen);
  painter->setBrush(bg);
  painter->drawRoundedRect(r, h/2.0, h/2.0);
  painter->setFont(f);
  painter->setPen(fg);
  painter->drawText(r, Qt::AlignCenter, text);
  painter->restore();
}

QSize
ChipDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const {
  QSize s = QStyledItemDelegate::sizeHint(option, index);
  return QSize(s.width() + 20, qMax(s.height(), option.fontMetrics.height() + 14));
}
