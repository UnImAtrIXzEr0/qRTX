#ifndef MESSAGETEMPLATESVIEW_HH
#define MESSAGETEMPLATESVIEW_HH

#include <QWidget>

class Config;
class QListWidget;
class QListWidgetItem;
class QLabel;
class QPushButton;

/** Editor for the message templates of an MD-UV3x0 running OpenRTX (the SMS templates of the
 * configuration, see @c OpenRTXMessageTemplates). Each line is one template; placeholders are
 * replaced by the radio when the template is inserted. */
class MessageTemplatesView: public QWidget
{
  Q_OBJECT

public:
  explicit MessageTemplatesView(Config *config, QWidget *parent=nullptr);

  /** Button that adds a template, to be placed in the page header. */
  QPushButton *addButton() const;

protected slots:
  void reload();
  void onAdd();
  void onRemove();
  void onMoveUp();
  void onMoveDown();
  void onItemChanged(QListWidgetItem *item);
  void updateButtons();

protected:
  Config *_config;
  QListWidget *_list;
  QLabel *_hint;
  QPushButton *_add, *_remove, *_up, *_down;
  /** Set while the list is filled from the configuration. */
  bool _loading = false;
};

#endif // MESSAGETEMPLATESVIEW_HH
