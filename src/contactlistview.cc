#include "contactlistview.hh"
#include "ui_contactlistview.h"
#include "dmrcontactdialog.hh"
#include "m17contactdialog.hh"
#include "dtmfcontactdialog.hh"
#include "application.hh"
#include "settings.hh"
#include <QMessageBox>
#include <QHeaderView>
#include <QMenu>
#include <QDialog>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include "contact.hh"
#include "config.hh"

ContactListView::ContactListView(Config *config, QWidget *parent)
  : QWidget(parent), ui(new Ui::ContactListView), _config(config)
{
  ui->setupUi(this);

  connect(ui->contactTableView->header(), SIGNAL(sectionCountChanged(int,int)),
          this, SLOT(loadHeaderState()));
  connect(ui->contactTableView->header(), SIGNAL(sectionResized(int,int,int)),
          this, SLOT(storeHeaderState()));

  ui->contactTableView->setModel(new ContactListWrapper(_config->contacts(), ui->contactTableView));

  _addReflector = new QAction(tr("Add M17 Reflector..."), this);
  _addReflector->setToolTip(tr("Adds an M17 reflector module (M17-XXX M) to the list the radio "
                               "offers as destination."));
  QMenu *menu = new QMenu();
  menu->addAction(_addReflector);
  menu->addAction(ui->actionAdd_M17_Contact);
  menu->addAction(ui->actionAdd_DMR_Contact);
  menu->addAction(ui->actionAdd_DTMF_Contact);
  ui->addContact->setMenu(menu);
  connect(_addReflector, &QAction::triggered, this, &ContactListView::onAddReflector);

  connect(ui->actionAdd_DMR_Contact, SIGNAL(triggered(bool)), this, SLOT(onAddDMRContact()));
  connect(ui->actionAdd_M17_Contact, SIGNAL(triggered(bool)), this, SLOT(onAddM17Contact()));
  connect(ui->actionAdd_DTMF_Contact, SIGNAL(triggered(bool)), this, SLOT(onAddDTMFContact()));
  connect(ui->remContact, SIGNAL(clicked()), this, SLOT(onRemContact()));
  connect(ui->contactTableView, SIGNAL(doubleClicked(unsigned)), this, SLOT(onEditContact(unsigned)));
}

ContactListView::~ContactListView() {
  delete ui;
}

void
ContactListView::onAddDMRContact() {
  Application *app = qobject_cast<Application *>(QApplication::instance());
  DMRContactDialog dialog(app->user(), app->talkgroup(), _config);
  if (QDialog::Accepted != dialog.exec())
    return;

  int row=-1;
  if (ui->contactTableView->hasSelection())
    row = ui->contactTableView->selection().second+1;
  _config->contacts()->add(dialog.contact(), row);
}

void
ContactListView::onAddM17Contact() {
  M17ContactDialog dialog(_config);
  if (QDialog::Accepted != dialog.exec())
    return;

  int row=-1;
  if (ui->contactTableView->hasSelection())
    row = ui->contactTableView->selection().second+1;
  _config->contacts()->add(dialog.contact(), row);
}

void
ContactListView::onAddDTMFContact() {
  DTMFContactDialog dialog(_config);
  if (QDialog::Accepted != dialog.exec())
    return;

  int row=-1;
  if (ui->contactTableView->hasSelection())
    row = ui->contactTableView->selection().second+1;
  _config->contacts()->add(dialog.contact(), row);
}

void
ContactListView::onRemContact() {
  // Check if there is any contacts selected
  if (! ui->contactTableView->hasSelection()) {
    QMessageBox::information(
          nullptr, tr("Cannot delete contact"),
          tr("Cannot delete contact: You have to select a contact first."));
    return;
  }

  // Get selection and ask for deletion
  QPair<int,int> rows = ui->contactTableView->selection();
  int numrows = rows.second-rows.first+1;
  if (rows.first == rows.second) {
    QString name = _config->contacts()->contact(rows.first)->name();
    if (QMessageBox::No == QMessageBox::question(
          nullptr, tr("Delete contact?"), tr("Delete contact %1?").arg(name)))
      return;
  } else {
    if (QMessageBox::No == QMessageBox::question(
          nullptr, tr("Delete contacts?"), tr("Delete %1 contacts?").arg(numrows)))
      return;
  }

  // collect all selected contacts
  // need to collect them first as rows change when deleting contacts
  QList<Contact *> contacts; contacts.reserve(numrows);
  for (int i=rows.first; i<=rows.second; i++)
    contacts.push_back(_config->contacts()->contact(i));
  // remove contacts
  foreach (Contact *contact, contacts)
    _config->contacts()->del(contact);
}

void
ContactListView::onEditContact(unsigned row) {
  Application *app = qobject_cast<Application *>(QApplication::instance());
  Contact *contact = _config->contacts()->contact(row);

  if (DMRContact *dmr = contact->as<DMRContact>()) {
    DMRContactDialog dialog(dmr, app->user(), app->talkgroup(), _config);
    if (QDialog::Accepted != dialog.exec())
      return;
    dialog.contact();
  } else if (M17Contact *m17 = contact->as<M17Contact>()) {
    M17ContactDialog dialog(_config, m17);
    if (QDialog::Accepted != dialog.exec())
      return;
    dialog.contact();
  } else if (DTMFContact *dtmf = contact->as<DTMFContact>()) {
    DTMFContactDialog dialog(dtmf, _config);
    if (QDialog::Accepted != dialog.exec())
      return;
    dialog.contact();
  }
}

void
ContactListView::loadHeaderState() {
  Settings settings;
  ui->contactTableView->header()->restoreState(settings.headerState("contactList"));
  updateFeatureVisibility();
}

void
ContactListView::updateFeatureVisibility() {
  bool dmr = Settings().showDMRFeatures();
  ui->actionAdd_DMR_Contact->setVisible(dmr);
  ui->actionAdd_DTMF_Contact->setVisible(dmr);
  ui->actionAdd_M17_Contact->setText(dmr ? tr("Add M17 Contact") : tr("Add M17 Callsign..."));
  ui->addContact->setText(dmr ? tr("Add Contact") : tr("Add Reflector or Callsign"));
  // M17/FM view: the radio stores only the address (the name is not kept), no ring tone.
  QHeaderView *header = ui->contactTableView->header();
  for (int col: {1, 3, 4})
    header->setSectionHidden(col, ! dmr);
  header->headerDataChanged(Qt::Horizontal, 0, header->count()-1);
}

void
ContactListView::onAddReflector() {
  QDialog dialog(this);
  dialog.setWindowTitle(tr("Add M17 Reflector"));
  auto layout = new QVBoxLayout(&dialog);
  auto info = new QLabel(tr("The radio offers every reflector of this list as destination (F1 held "
                            "+ channel knob). Transmitting to it links the hotspot or repeater."));
  info->setWordWrap(true);
  layout->addWidget(info);
  auto form = new QFormLayout();
  auto designator = new QLineEdit();
  designator->setPlaceholderText("DEU");
  designator->setMaxLength(3);
  designator->setValidator(new QRegularExpressionValidator(QRegularExpression("[A-Za-z0-9]{0,3}"), designator));
  auto module = new QComboBox();
  for (char c='A'; c<='Z'; c++)
    module->addItem(QString(QChar(c)));
  auto address = new QLabel();
  form->addRow(tr("Reflector  M17-"), designator);
  form->addRow(tr("Module"), module);
  form->addRow(tr("Destination"), address);
  layout->addLayout(form);
  auto box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  layout->addWidget(box);
  auto update = [=]() {
    QString d = designator->text().toUpper();
    address->setText((3 == d.size()) ? QString("<b>M17-%1 %2</b>").arg(d, module->currentText())
                                     : tr("<i>three letters or digits</i>"));
    box->button(QDialogButtonBox::Ok)->setEnabled(3 == d.size());
  };
  connect(designator, &QLineEdit::textEdited, designator, [designator](const QString &text) {
    int pos = designator->cursorPosition();
    designator->setText(text.toUpper());
    designator->setCursorPosition(pos);
  });
  connect(designator, &QLineEdit::textChanged, &dialog, update);
  connect(module, &QComboBox::currentIndexChanged, &dialog, update);
  connect(box, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
  connect(box, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  update();
  if (QDialog::Accepted != dialog.exec())
    return;

  QString call = QString("M17-%1 %2").arg(designator->text().toUpper(), module->currentText());
  for (int i=0; i<_config->contacts()->count(); i++) {
    M17Contact *c = _config->contacts()->contact(i)->as<M17Contact>();
    if (c && (call == c->call())) {
      QMessageBox::information(this, tr("Already in the List"),
                               tr("%1 is already in the list.").arg(call));
      return;
    }
  }
  int row=-1;
  if (ui->contactTableView->hasSelection())
    row = ui->contactTableView->selection().second+1;
  _config->contacts()->add(new M17Contact(call, false, call), row);
}
void
ContactListView::storeHeaderState() {
  Settings settings;
  settings.setHeaderState("contactList", ui->contactTableView->header()->saveState());
}
