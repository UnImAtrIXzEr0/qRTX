#include "qrtxui.hh"
#include "reflectordirectory.hh"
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
#include "m17destination.hh"
#include <QButtonGroup>
#include <QHBoxLayout>
#include "config.hh"

ContactListView::ContactListView(Config *config, QWidget *parent)
  : QWidget(parent), ui(new Ui::ContactListView), _config(config), _addReflector(nullptr),
    _addStation(nullptr), _filterBar(nullptr), _filter(nullptr), _filterButtons{nullptr, nullptr, nullptr}
{
  ui->setupUi(this);

  connect(ui->contactTableView->header(), SIGNAL(sectionCountChanged(int,int)),
          this, SLOT(loadHeaderState()));
  connect(ui->contactTableView->header(), SIGNAL(sectionResized(int,int,int)),
          this, SLOT(storeHeaderState()));

  ui->contactTableView->setModel(new ContactListWrapper(_config->contacts(), ui->contactTableView));
  ui->contactTableView->setColumnDelegate(0, new ChipDelegate(this));

  _addReflector = new QAction(tr("Add M17 Reflector..."), this);
  _addReflector->setToolTip(tr("Adds an M17 reflector module (M17-XXX M) to the list the radio "
                               "offers as destination."));
  _addStation = new QAction(tr("Add Station..."), this);
  _addStation->setToolTip(tr("Adds a callsign as destination (tab Stations on the radio)."));
  connect(_addStation, &QAction::triggered, this, &ContactListView::onAddStation);
  QMenu *menu = new QMenu();
  menu->addAction(_addReflector);
  menu->addAction(_addStation);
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

  // Filter by type, like the two tabs of Destinations on the radio
  _filterBar = new QWidget();
  auto filterLayout = new QHBoxLayout(_filterBar);
  filterLayout->setContentsMargins(0, 0, 0, 4);
  filterLayout->setSpacing(0);
  _filter = new QButtonGroup(this);
  for (int i=0; i<3; i++) {
    _filterButtons[i] = new QPushButton();
    _filterButtons[i]->setObjectName("segment");
    _filterButtons[i]->setCheckable(true);
    _filter->addButton(_filterButtons[i], i);
    filterLayout->addWidget(_filterButtons[i]);
  }
  filterLayout->addStretch(1);
  _filterButtons[0]->setChecked(true);
  _filterButtons[1]->setToolTip(tr("Reflector modules (M17-XXX M): tab Reflectors under "
                                   "Destinations on the radio, also on F1 held + channel knob."));
  _filterButtons[2]->setToolTip(tr("Callsigns: tab Stations under Destinations on the radio. A "
                                   "private call radio to radio; through a hotspot everyone on the "
                                   "module hears it."));
  ui->verticalLayout->insertWidget(0, _filterBar);
  connect(_filter, &QButtonGroup::idClicked, this, &ContactListView::updateTypeFilter);
  GenericTableWrapper *model = ui->contactTableView->model();
  connect(model, &QAbstractItemModel::rowsInserted, this, &ContactListView::updateTypeFilter);
  connect(model, &QAbstractItemModel::rowsRemoved, this, &ContactListView::updateTypeFilter);
  connect(model, &QAbstractItemModel::modelReset, this, &ContactListView::updateTypeFilter);
  connect(model, &QAbstractItemModel::dataChanged, this, &ContactListView::updateTypeFilter);
  updateTypeFilter();
}

int
ContactListView::destinationType(int row) const {
  if ((row < 0) || (row >= _config->contacts()->count()))
    return 0;
  Contact *contact = _config->contacts()->contact(row);
  if (! contact->is<M17Contact>())
    return 0;
  M17Contact *m17 = contact->as<M17Contact>();
  if (m17->isBroadcast() || M17Destination::isReflector(m17->call())
      || M17Destination::isCommand(m17->call()))
    return 1;
  return 2;
}

void
ContactListView::updateTypeFilter() {
  if (nullptr == _filter)
    return;
  int counts[3] = {0, 0, 0};
  for (int row=0; row<_config->contacts()->count(); row++) {
    counts[0]++;
    int type = destinationType(row);
    if (type)
      counts[type]++;
  }
  _filterButtons[0]->setText(tr("All (%1)").arg(counts[0]));
  _filterButtons[1]->setText(tr("Reflectors (%1)").arg(counts[1]));
  _filterButtons[2]->setText(tr("Stations (%1)").arg(counts[2]));

  int selected = Settings().showDMRFeatures() ? 0 : _filter->checkedId();
  if (selected <= 0) {
    ui->contactTableView->setRowFilter(nullptr);
  } else {
    ui->contactTableView->setRowFilter([this, selected](int row) {
      return destinationType(row) == selected;
    });
  }
}

void
ContactListView::onAddStation() {
  QDialog dialog(this);
  dialog.setWindowTitle(tr("Add Station"));
  auto layout = new QVBoxLayout(&dialog);
  auto info = new QLabel(tr("Callsign of a station, under Destinations > Stations on the radio.\n"
                            "Radio to radio, only that station hears the call. Through a hotspot "
                            "the call reaches the reflector module, but everyone on the module "
                            "hears it (their hotspots send it as ALL)."));
  info->setWordWrap(true);
  layout->addWidget(info);
  auto form = new QFormLayout();
  auto call = new QLineEdit();
  call->setValidator(new QRegularExpressionValidator(QRegularExpression(R"([A-Z0-9\./\-]{1,9})"), call));
  call->setPlaceholderText(tr("e.g. DL1ABC"));
  form->addRow(tr("Callsign"), call);
  layout->addLayout(form);
  auto warning = new QLabel();
  warning->setWordWrap(true);
  warning->setStyleSheet("color: #9a6400;");
  warning->setVisible(false);
  layout->addWidget(warning);
  auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
  layout->addWidget(buttons);
  connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  connect(call, &QLineEdit::textChanged, &dialog, [call, warning, buttons](const QString &text) {
    QString upper = text.toUpper();
    if (upper != text) {
      int pos = call->cursorPosition();
      call->setText(upper);
      call->setCursorPosition(pos);
      return;
    }
    bool reflector = M17Destination::isReflector(upper) || M17Destination::isCommand(upper);
    bool risky = M17Destination::hotspotTakesForReflector(upper);
    warning->setText(reflector ? tr("This is a reflector or command, use the Reflector Directory.")
                               : M17Destination::hotspotWarning());
    warning->setVisible(reflector || risky);
    buttons->button(QDialogButtonBox::Ok)->setEnabled((! upper.isEmpty()) && (! reflector));
  });

  if (QDialog::Accepted != dialog.exec())
    return;

  QString callsign = call->text().trimmed().toUpper();
  for (int i=0; i<_config->contacts()->count(); i++) {
    Contact *contact = _config->contacts()->contact(i);
    if (contact->is<M17Contact>() && (contact->as<M17Contact>()->call() == callsign)) {
      QMessageBox::information(this, tr("Station already listed"),
                               tr("%1 is already in the list.").arg(callsign));
      return;
    }
  }

  auto contact = new M17Contact();
  contact->setName(callsign);
  contact->setCall(callsign);
  int row=-1;
  if (ui->contactTableView->hasSelection())
    row = ui->contactTableView->selection().second+1;
  _config->contacts()->add(contact, row);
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
    if (QMessageBox::Yes != QMessageBox::question(
          nullptr, tr("Delete contact?"), tr("Delete contact %1?").arg(name)))
      return;
  } else {
    if (QMessageBox::Yes != QMessageBox::question(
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
  ui->contactTableView->header()->setStretchLastSection(true);
  updateFeatureVisibility();
}

void
ContactListView::updateFeatureVisibility() {
  bool dmr = Settings().showDMRFeatures();
  ui->actionAdd_DMR_Contact->setVisible(dmr);
  ui->actionAdd_DTMF_Contact->setVisible(dmr);
  ui->actionAdd_M17_Contact->setText(tr("Add M17 Contact"));
  ui->actionAdd_M17_Contact->setVisible(dmr);
  if (_addStation)
    _addStation->setVisible(! dmr);
  ui->addContact->setText(dmr ? tr("Add Contact") : tr("Add Reflector or Station"));
  if (_filterBar)
    _filterBar->setVisible(! dmr);
  updateTypeFilter();
  ui->remContact->setText(dmr ? tr("Delete Contact") : tr("Delete Entry"));
  // M17/FM view: the radio stores only the address (the name is not kept), no ring tone.
  QHeaderView *header = ui->contactTableView->header();
  for (int col: {1, 3, 4})
    header->setSectionHidden(col, ! dmr);
  header->headerDataChanged(Qt::Horizontal, 0, header->count()-1);
}

void
ContactListView::onAddReflector() {
  ReflectorDirectoryDialog dialog(_config, this);
  dialog.exec();
}

void
ContactListView::storeHeaderState() {
  Settings settings;
  settings.setHeaderState("contactList", ui->contactTableView->header()->saveState());
}
