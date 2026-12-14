#ifndef QRTXUI_HH
#define QRTXUI_HH

#include <QWidget>
#include <QFrame>
#include <QIcon>
#include <QColor>

class QLabel;
class QHBoxLayout;

/** Line icon of the qRTX set (":/qrtx/icons/<name>.svg") in the given colour. With @c active,
 * the icon uses that colour when selected or hovered (QIcon::Active and QIcon::Selected). */
QIcon qrtxIcon(const QString &name, const QColor &color, const QColor &active=QColor());

/** A page of the main window: title, short explanation, an optional counter and actions on the
 * right, then the page content. */
class PageFrame: public QWidget
{
  Q_OBJECT

public:
  PageFrame(const QString &title, const QString &subtitle, QWidget *content,
            QWidget *parent=nullptr);

  QWidget *content() const;
  void setTitle(const QString &title);
  void setSubtitle(const QString &subtitle);
  /** Shows a small counter next to the title, hidden if empty. */
  void setBadge(const QString &text);
  /** Adds a widget (usually a button) to the right of the header. */
  void addHeaderWidget(QWidget *widget);

protected:
  QLabel *_title, *_subtitle, *_badge;
  QHBoxLayout *_headerActions;
  QWidget *_content;
};

/** A white, rounded card with a title, used to group settings. */
class Card: public QFrame
{
  Q_OBJECT

public:
  Card(const QString &title, const QString &hint=QString(), QWidget *parent=nullptr);
  class QFormLayout *form() const;

protected:
  class QFormLayout *_form;
};

#include <QStyledItemDelegate>

/** Draws the text of a cell as a small coloured chip, e.g. the mode of a channel (FM, M17)
 * or the kind of a reflector entry. Unknown texts are drawn in grey. */
class ChipDelegate: public QStyledItemDelegate
{
  Q_OBJECT

public:
  explicit ChipDelegate(QObject *parent=nullptr);
  void paint(QPainter *painter, const QStyleOptionViewItem &option,
             const QModelIndex &index) const override;
  QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
};

#endif // QRTXUI_HH
