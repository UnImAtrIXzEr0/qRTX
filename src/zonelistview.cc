#include "zonelistview.hh"
#include "ui_zonelistview.h"
#include "config.hh"
#include "zonedialog.hh"
#include <QMessageBox>
#include "settings.hh"
#include "openrtx_devmem.hh"
#include "channel.hh"
#include "zone.hh"


ZoneListView::ZoneListView(Config *config, QWidget *parent)
  : QWidget(parent), ui(new Ui::ZoneListView), _config(config)
{
  ui->setupUi(this);

  ui->listView->setModel(new ZoneListWrapper(_config->zones(), ui->listView));
  connect(ui->addZone, SIGNAL(clicked()), this, SLOT(onAddZone()));
  connect(ui->remZone, SIGNAL(clicked()), this, SLOT(onRemZone()));
  connect(ui->listView, SIGNAL(doubleClicked(unsigned)), this, SLOT(onEditZone(unsigned)));
  if (! Settings().showDMRFeatures()) {
    ui->addZone->setText(tr("Add Memory Bank"));
    ui->remZone->setText(tr("Delete Memory Bank"));
  }
}

ZoneListView::~ZoneListView() {
  delete ui;
}

void
ZoneListView::onAddZone() {
  ZoneDialog dialog(_config, this);

  if (QDialog::Accepted != dialog.exec())
    return;

  int row=-1;
  if (ui->listView->hasSelection())
    row = ui->listView->selection().second+1;
  _config->zones()->add(dialog.zone(), row);
}

void
ZoneListView::onRemZone() {
  // Check if there is any zones selected
  if (! ui->listView->hasSelection()) {
    QMessageBox::information(
          nullptr, tr("Cannot delete zone"),
          tr("Cannot delete zone: You have to select a zone first."));
    return;
  }

  // Get selection and ask for deletion
  QPair<int,int> rows = ui->listView->selection();
  int rowcount = rows.second-rows.first+1;
  if (rows.first == rows.second) {
    QString name = _config->zones()->zone(rows.first)->name();
    if (QMessageBox::Yes != QMessageBox::question(
          nullptr, tr("Delete zone?"), tr("Delete zone %1?").arg(name)))
      return;
  } else {
    if (QMessageBox::Yes != QMessageBox::question(
          nullptr, tr("Delete zones?"), tr("Delete %1 zones?").arg(rowcount)))
      return;
  }

  // collect all selected zones
  // need to collect them first as rows change when deleting
  QList<Zone *> lists; lists.reserve(rowcount);
  for(int row=rows.first; row<=rows.second; row++)
    lists.push_back(_config->zones()->zone(row));
  // The device memory bank: its channels that are in no other bank go with it, the radio keeps
  // its saved channels (they are only written while the bank exists).
  QList<Channel *> devmemOnly;
  foreach (Zone *zone, lists) {
    if (! OpenRTXDeviceMemory::isDeviceMemory(zone))
      continue;
    if (QMessageBox::Yes != QMessageBox::question(
          nullptr, tr("Delete Device Memory?"),
          tr("Delete the bank 'Device Memory' from this file? The channels saved on the radio "
             "stay as they are, qRTX does not change them any more until they are read again. "
             "Channels that are only in this bank are deleted here.")))
      return;
    for (int i=0; i<zone->A()->count(); i++) {
      Channel *ch = zone->A()->get(i)->as<Channel>();
      if (ch && OpenRTXDeviceMemory::onlyInDeviceMemory(ch, _config))
        devmemOnly.append(ch);
    }
  }
  // remove
  foreach (Zone *zone, lists)
    _config->zones()->del(zone);
  foreach (Channel *ch, devmemOnly)
    _config->channelList()->del(ch);
}

void
ZoneListView::onEditZone(unsigned row) {
  ZoneDialog dialog(_config, _config->zones()->zone(row), this);
  if (QDialog::Accepted != dialog.exec())
    return;
  dialog.zone();
}
