#include "zonedialog.hh"

#include "settings.hh"
#include "config.hh"
#include "zone.hh"
#include "channel.hh"
#include "channelselectiondialog.hh"
#include "settings.hh"
#include <QMessageBox>
#include <QTabBar>
#include <QInputDialog>
#include <QPushButton>
#include "openrtx_devmem.hh"
#include "fmchanneldialog.hh"
#include "m17channeldialog.hh"
#include "dmrchanneldialog.hh"
#include "amchanneldialog.hh"


/* ********************************************************************************************* *
 * Implementation of ZoneDialog
 * ********************************************************************************************* */
ZoneDialog::ZoneDialog(Config *config, Zone *zone, QWidget *parent)
  : QDialog(parent), _config(config), _myZone(new Zone(this)), _zone(zone), _deviceMemory(false)
{
  setWindowTitle(tr("Edit Zone"));
  if (_zone)
    _myZone->copy(*_zone);

  construct();
}

ZoneDialog::ZoneDialog(Config *config, QWidget *parent)
  : QDialog(parent), _config(config), _myZone(new Zone(this)), _zone(nullptr), _deviceMemory(false)
{
  setWindowTitle(tr("Create Zone"));
  construct();
}

void
ZoneDialog::construct() {
  setupUi(this);
  Settings settings;

  if (settings.hideZoneNote())
    zoneHint->setVisible(false);

  zoneName->setText(_myZone->name());
  listAView->setModel(new ChannelRefListWrapper(_myZone->A()));
  listBView->setModel(new ChannelRefListWrapper(_myZone->B()));

  extensionView->setObjectName("zoneExtension");
  extensionView->setObject(_myZone, _config);

  connect(addChannelA, SIGNAL(clicked()), this, SLOT(onAddChannelA()));
  connect(remChannelA, SIGNAL(clicked()), this, SLOT(onRemChannelA()));
  connect(addChannelB, SIGNAL(clicked()), this, SLOT(onAddChannelB()));
  connect(remChannelB, SIGNAL(clicked()), this, SLOT(onRemChannelB()));
  connect(buttonBox, SIGNAL(accepted()), this, SLOT(accept()));
  connect(buttonBox, SIGNAL(rejected()), this, SLOT(reject()));
  connect(zoneHint, SIGNAL(linkActivated(QString)), this, SLOT(onHideZoneHint()));

  // OpenRTX: a memory bank is one list of channels (lists A and B are written one after the
  // other), so the M17/FM view shows a single list unless B already holds channels.
  if (! settings.showDMRFeatures()) {
    setWindowTitle(_zone ? tr("Edit Memory Bank") : tr("Create Memory Bank"));
    zoneHint->setVisible(false);
    groupBox->setTitle(tr("Channels"));
    groupBox_2->setVisible(_myZone->B()->count() > 0);
    tabWidget->tabBar()->hide();
    addChannelA->setText(tr("Add Channels..."));
  }

  connect(listAView, SIGNAL(doubleClicked(unsigned)), this, SLOT(onEditChannelA(unsigned)));

  // Channels saved on the radio: fixed name, explained, can be moved or copied into banks.
  _deviceMemory = OpenRTXDeviceMemory::isDeviceMemory(_myZone);
  if (_deviceMemory) {
    setWindowTitle(tr("Device Memory"));
    zoneName->setReadOnly(true);
    zoneHint->disconnect(this);
    zoneHint->setText(
          tr("Channels saved on the radio with Menu > Save Channel, up to %1. They are not part "
             "of the codeplug: on the radio they are under Memory Banks > Device Memory. Edit "
             "them here (double-click), delete them, or move or copy them into a memory bank to "
             "keep them in the codeplug. Writing to the radio stores this list in the device "
             "memory.").arg(OpenRTXDeviceMemory::Slots));
    zoneHint->setVisible(true);
    groupBox->setTitle(tr("Saved channels"));
    remChannelA->setText(tr("Delete"));
    auto move = new QPushButton(tr("Move to Bank..."));
    move->setToolTip(tr("Move the selected channels into a memory bank of the codeplug."));
    connect(move, SIGNAL(clicked()), this, SLOT(onMoveToBank()));
    auto copy = new QPushButton(tr("Copy to Bank..."));
    copy->setToolTip(tr("Also put the selected channels into a memory bank of the codeplug, "
                        "they stay saved on the radio."));
    connect(copy, SIGNAL(clicked()), this, SLOT(onCopyToBank()));
    horizontalLayout_4->addWidget(move);
    horizontalLayout_4->addWidget(copy);
  }

  restoreGeometry(Settings().windowState(objectName()));
  if (width() < 520)
    resize(520, qMax(height(), 480));
}

ZoneDialog::~ZoneDialog() {
  Settings().setWindowState(objectName(), saveGeometry());
}

void
ZoneDialog::onAddChannelA() {
  MultiChannelSelectionDialog dia(_config->channelList(), false, false, _myZone->A());
  if (QDialog::Accepted != dia.exec())
    return;

  QList<Channel *> channels = dia.channel();
  foreach (Channel *channel, channels) {
    if (0 <= _myZone->A()->indexOf(channel))
      continue;
    _myZone->A()->add(channel);
  }
}

void
ZoneDialog::onRemChannelA() {
  if (! listAView->hasSelection()) {
    QMessageBox::information(nullptr, tr("Cannot remove channel"),
                             tr("Select at least one channel first."));
    return;
  }
  QPair<int, int> selection = listAView->selection();
  QList<Channel *> channels;
  for (int i=selection.first; i<=selection.second; i++)
    channels.push_back(_myZone->A()->get(i)->as<Channel>());
  foreach (Channel *channel, channels) {
    _myZone->A()->del(channel);
  }
}


void
ZoneDialog::onAddChannelB() {
  MultiChannelSelectionDialog dia(_config->channelList(), false, false, _myZone->B());
  if (QDialog::Accepted != dia.exec())
    return;

  QList<Channel *> channels = dia.channel();
  foreach (Channel *channel, channels) {
    if (0 <= _myZone->B()->indexOf(channel))
      continue;
    _myZone->B()->add(channel);
  }
}

void
ZoneDialog::onRemChannelB() {
  if (! listBView->hasSelection()) {
    QMessageBox::information(nullptr, tr("Cannot remove channel"),
                             tr("Select at least one channel first."));
    return;
  }
  QPair<int, int> selection = listBView->selection();
  QList<Channel *> channels;
  for (int i=selection.first; i<=selection.second; i++)
    channels.push_back(_myZone->B()->get(i)->as<Channel>());
  foreach (Channel *channel, channels) {
    _myZone->B()->del(channel);
  }
}

void
ZoneDialog::onHideZoneHint() {
  zoneHint->setVisible(false);
  Settings settings;
  settings.setHideZoneNote(true);
}

QList<Channel *>
ZoneDialog::selectedChannelsA() {
  QList<Channel *> channels;
  if (! listAView->hasSelection())
    return channels;
  QPair<int, int> selection = listAView->selection();
  for (int i=selection.first; i<=selection.second; i++)
    channels.push_back(_myZone->A()->get(i)->as<Channel>());
  return channels;
}

Zone *
ZoneDialog::selectTargetBank(const QString &title) {
  QStringList names; QList<Zone *> banks;
  for (int i=0; i<_config->zones()->count(); i++) {
    Zone *zone = _config->zones()->zone(i);
    if ((zone == _zone) || OpenRTXDeviceMemory::isDeviceMemory(zone))
      continue;
    names.append(zone->name()); banks.append(zone);
  }
  if (banks.isEmpty()) {
    QMessageBox::information(this, title,
                             tr("There is no memory bank yet. Create one under Memory Banks "
                                "first."));
    return nullptr;
  }
  QInputDialog dialog(this);
  dialog.setWindowTitle(title);
  dialog.setLabelText(tr("Memory bank of the codeplug:"));
  dialog.setComboBoxItems(names);
  dialog.setComboBoxEditable(false);
  dialog.setMinimumWidth(380);
  dialog.resize(400, dialog.sizeHint().height());
  if (QDialog::Accepted != dialog.exec())
    return nullptr;
  int idx = names.indexOf(dialog.textValue());
  return (0 <= idx) ? banks.at(idx) : nullptr;
}

void
ZoneDialog::onMoveToBank() {
  QList<Channel *> channels = selectedChannelsA();
  if (channels.isEmpty()) {
    QMessageBox::information(this, tr("Move to Bank"), tr("Select at least one channel first."));
    return;
  }
  Zone *target = selectTargetBank(tr("Move to Bank"));
  if (nullptr == target)
    return;
  for (Channel *channel : channels) {
    _pendingAdds.append({channel, target});
    _myZone->A()->del(channel);
  }
}

void
ZoneDialog::onCopyToBank() {
  QList<Channel *> channels = selectedChannelsA();
  if (channels.isEmpty()) {
    QMessageBox::information(this, tr("Copy to Bank"), tr("Select at least one channel first."));
    return;
  }
  Zone *target = selectTargetBank(tr("Copy to Bank"));
  if (nullptr == target)
    return;
  for (Channel *channel : channels)
    _pendingAdds.append({channel, target});
}

void
ZoneDialog::onEditChannelA(unsigned row) {
  ConfigObject *obj = _myZone->A()->get(row);
  Channel *channel = obj ? obj->as<Channel>() : nullptr;
  if (nullptr == channel)
    return;
  if (channel->is<FMChannel>()) {
    FMChannelDialog dialog(_config, this);
    dialog.setChannel(channel->as<FMChannel>());
    dialog.exec();
  } else if (channel->is<M17Channel>()) {
    M17ChannelDialog dialog(_config, this);
    dialog.setChannel(channel->as<M17Channel>());
    dialog.exec();
  } else if (channel->is<DMRChannel>()) {
    DMRChannelDialog dialog(_config, this);
    dialog.setChannel(channel->as<DMRChannel>());
    dialog.exec();
  } else if (channel->is<AMChannel>()) {
    AMChannelDialog dialog(_config, this);
    dialog.setChannel(channel->as<AMChannel>());
    dialog.exec();
  }
}

void
ZoneDialog::accept() {
  if (_deviceMemory && (_myZone->A()->count() > int(OpenRTXDeviceMemory::Slots))) {
    QMessageBox::warning(this, tr("Device Memory"),
                         tr("The radio can save %1 channels, this list has %2. Delete or move "
                            "some first.").arg(OpenRTXDeviceMemory::Slots)
                         .arg(_myZone->A()->count()));
    return;
  }
  QDialog::accept();
}

Zone *
ZoneDialog::zone() {
  _myZone->setName(zoneName->text());

  // Moved and copied channels go into their banks
  for (const auto &add : _pendingAdds) {
    if (_config->zones()->indexOf(add.second) < 0)
      continue;
    if (! add.second->A()->has(add.first))
      add.second->A()->add(add.first);
  }
  _pendingAdds.clear();

  // Channels deleted from the device memory that are in no other bank are deleted
  QList<Channel *> removed;
  if (_deviceMemory && _zone) {
    for (int i=0; i<_zone->A()->count(); i++) {
      Channel *ch = _zone->A()->get(i)->as<Channel>();
      if (ch && (! _myZone->A()->has(ch)))
        removed.append(ch);
    }
  }

  Zone *zone = _myZone;
  if (_zone) {
    _zone->copy(*_myZone);
    zone = _zone;
  } else {
    _myZone->setParent(nullptr);
  }

  for (Channel *ch : removed) {
    bool inOtherBank = false;
    for (int i=0; i<_config->zones()->count(); i++)
      inOtherBank |= _config->zones()->zone(i)->contains(ch);
    if (! inOtherBank)
      _config->channelList()->del(ch);
  }

  return zone;
}
