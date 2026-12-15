#include "messagetemplatesview.hh"
#include "config.hh"
#include "smsextension.hh"
#include "openrtx_msgtemplates.hh"
#include <QListWidget>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QSize>


MessageTemplatesView::MessageTemplatesView(Config *config, QWidget *parent)
  : QWidget(parent), _config(config)
{
  auto layout = new QVBoxLayout(this);

  _hint = new QLabel(
        tr("On the radio, <b>Template</b> in a new message inserts one of these texts. "
           "Up to %1 templates of %2 characters. Placeholders: <b>{CALL}</b> own callsign, "
           "<b>{DEST}</b> M17 destination of the channel, <b>{QRG}</b> receive frequency, "
           "<b>{LOC}</b> own locator. Umlauts are written as ae, oe, ue, ss. "
           "Without templates the radio uses its built-in ones. "
           "Double-click a template to edit it.")
        .arg(OpenRTXMessageTemplates::Max).arg(OpenRTXMessageTemplates::Length-1));
  _hint->setWordWrap(true);
  layout->addWidget(_hint);

  _list = new QListWidget();
  _list->setAlternatingRowColors(true);
  layout->addWidget(_list, 1);

  auto buttons = new QHBoxLayout();
  _add = new QPushButton(tr("Add Template"));
  _add->setObjectName("primary");
  _remove = new QPushButton(tr("Remove"));
  _up = new QPushButton(tr("Up"));
  _down = new QPushButton(tr("Down"));
  buttons->addWidget(_remove);
  buttons->addWidget(_up);
  buttons->addWidget(_down);
  buttons->addStretch(1);
  layout->addLayout(buttons);

  connect(_add, &QPushButton::clicked, this, &MessageTemplatesView::onAdd);
  connect(_remove, &QPushButton::clicked, this, &MessageTemplatesView::onRemove);
  connect(_up, &QPushButton::clicked, this, &MessageTemplatesView::onMoveUp);
  connect(_down, &QPushButton::clicked, this, &MessageTemplatesView::onMoveDown);
  connect(_list, &QListWidget::itemChanged, this, &MessageTemplatesView::onItemChanged);
  connect(_list, &QListWidget::currentRowChanged, this, &MessageTemplatesView::updateButtons);

  SMSTemplates *templates = _config->smsExtension()->smsTemplates();
  connect(templates, &ConfigObjectList::elementAdded, this, &MessageTemplatesView::reload);
  connect(templates, &ConfigObjectList::elementRemoved, this, &MessageTemplatesView::reload);
  connect(templates, &ConfigObjectList::elementModified, this, &MessageTemplatesView::reload);
  connect(_config, &Config::modified, this, &MessageTemplatesView::reload);

  reload();
}

QPushButton *
MessageTemplatesView::addButton() const {
  return _add;
}

void
MessageTemplatesView::reload() {
  if (_loading)
    return;
  _loading = true;
  int row = _list->currentRow();
  _list->clear();
  SMSTemplates *templates = _config->smsExtension()->smsTemplates();
  for (int i=0; i<templates->count(); i++) {
    auto item = new QListWidgetItem(templates->message(i)->message());
    item->setFlags(item->flags() | Qt::ItemIsEditable);
    item->setSizeHint(QSize(0, 32));
    if (OpenRTXMessageTemplates::toRadioText(item->text()) != item->text())
      item->setToolTip(tr("On the radio: %1")
                       .arg(OpenRTXMessageTemplates::toRadioText(item->text())));
    _list->addItem(item);
  }
  if (_list->count())
    _list->setCurrentRow(qBound(0, row, _list->count()-1));
  _loading = false;
  updateButtons();
}

void
MessageTemplatesView::onAdd() {
  SMSTemplates *templates = _config->smsExtension()->smsTemplates();
  if (templates->count() >= int(OpenRTXMessageTemplates::Max))
    return;
  auto tmpl = new SMSTemplate();
  tmpl->setName(tr("Template %1").arg(templates->count()+1));
  tmpl->setMessage(tr("QRV on {DEST}"));
  templates->add(tmpl);
  _list->setCurrentRow(_list->count()-1);
  if (QListWidgetItem *item = _list->currentItem())
    _list->editItem(item);
}

void
MessageTemplatesView::onRemove() {
  int row = _list->currentRow();
  SMSTemplates *templates = _config->smsExtension()->smsTemplates();
  if ((row < 0) || (row >= templates->count()))
    return;
  templates->del(templates->message(row));
}

void
MessageTemplatesView::onMoveUp() {
  int row = _list->currentRow();
  if (row <= 0)
    return;
  _config->smsExtension()->smsTemplates()->moveUp(row);
  _list->setCurrentRow(row-1);
}

void
MessageTemplatesView::onMoveDown() {
  int row = _list->currentRow();
  SMSTemplates *templates = _config->smsExtension()->smsTemplates();
  if ((row < 0) || ((row+1) >= templates->count()))
    return;
  templates->moveDown(row);
  _list->setCurrentRow(row+1);
}

void
MessageTemplatesView::onItemChanged(QListWidgetItem *item) {
  if (_loading)
    return;
  int row = _list->row(item);
  SMSTemplates *templates = _config->smsExtension()->smsTemplates();
  if ((row < 0) || (row >= templates->count()))
    return;
  QString text = item->text().left(int(OpenRTXMessageTemplates::Length)-1);
  if (text != templates->message(row)->message())
    templates->message(row)->setMessage(text);
}

void
MessageTemplatesView::updateButtons() {
  int row = _list->currentRow(), count = _list->count();
  _add->setEnabled(count < int(OpenRTXMessageTemplates::Max));
  _remove->setEnabled(row >= 0);
  _up->setEnabled(row > 0);
  _down->setEnabled((row >= 0) && ((row+1) < count));
}
