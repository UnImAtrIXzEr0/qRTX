#include "configitemwrapper.hh"
#include "openrtx_devmem.hh"
#include "settings.hh"
#include <QFont>
#include <QSize>
#include "m17destination.hh"
#include <cmath>
#include "logger.hh"
#include "settings.hh"
#include "config.hh"
#include <QColor>
#include <QLocale>
#include <QPalette>
#include <QWidget>


/* ********************************************************************************************* *
 * Implementation of GenericListWrapper
 * ********************************************************************************************* */
GenericListWrapper::GenericListWrapper(AbstractConfigObjectList *list, QObject *parent)
  : QAbstractListModel(parent), _list(list)
{
  if (nullptr == _list)
    return;

  connect(_list, SIGNAL(destroyed(QObject*)), this, SLOT(onListDeleted()));
  connect(_list, SIGNAL(elementAdded(int)), this, SLOT(onItemAdded(int)));
  connect(_list, SIGNAL(elementModified(int)), this, SLOT(onItemModified(int)));
  connect(_list, SIGNAL(elementRemoved(int)), this, SLOT(onItemRemoved(int)));
}

int
GenericListWrapper::rowCount(const QModelIndex &index) const {
  Q_UNUSED(index)
  if (nullptr == _list)
    return 0;
  return _list->count();
}

int
GenericListWrapper::columnCount(const QModelIndex &index) const {
  Q_UNUSED(index)
  if (nullptr == _list)
    return 0;
  return 1;
}

Qt::ItemFlags
GenericListWrapper::flags(const QModelIndex &index) const {
  if (index.isValid())
    return QAbstractListModel::flags(index) | Qt::ItemIsDragEnabled;
  return QAbstractListModel::flags(index) | Qt::ItemIsDropEnabled;
}

Qt::DropActions
GenericListWrapper::supportedDropActions() const {
  return Qt::MoveAction;
}

bool
GenericListWrapper::moveRows(const QModelIndex &sourceParent, int sourceRow, int count,
                             const QModelIndex &destinationParent, int destinationChild)
{
  logDebug() << "Move " << count << " rows from " << sourceRow << " to " << destinationChild;

  beginMoveRows(sourceParent, sourceRow, sourceRow+count-1,
                destinationParent, destinationChild);
  bool success = _list->move(sourceRow, count, destinationChild);
  endMoveRows();

  return success;
}


void
GenericListWrapper::onListDeleted() {
  beginResetModel();
  _list = nullptr;
  endResetModel();
}

void
GenericListWrapper::onItemAdded(int idx) {
  beginInsertRows(QModelIndex(), idx, idx);
  endInsertRows();
}

void
GenericListWrapper::onItemRemoved(int idx) {
  beginRemoveRows(QModelIndex(), idx, idx);
  //logDebug() << "Signal removal of item at idx=" << idx;
  endRemoveRows();
}

void
GenericListWrapper::onItemModified(int idx) {
  emit dataChanged(index(idx),index(idx));
}


/* ********************************************************************************************* *
 * Implementation of GenericTableWrapper
 * ********************************************************************************************* */
GenericTableWrapper::GenericTableWrapper(AbstractConfigObjectList *list, QObject *parent)
  : QAbstractTableModel(parent), _list(list), _insertRow(-1)
{
  if (nullptr == _list)
    return;

  connect(_list, SIGNAL(destroyed(QObject*)), this, SLOT(onListDeleted()));
  connect(_list, SIGNAL(elementAdded(int)), this, SLOT(onItemAdded(int)));
  connect(_list, SIGNAL(elementModified(int)), this, SLOT(onItemModified(int)));
  connect(_list, SIGNAL(elementRemoved(int)), this, SLOT(onItemRemoved(int)));
}

int
GenericTableWrapper::rowCount(const QModelIndex &index) const {
  Q_UNUSED(index)
  if (nullptr == _list)
    return 0;
  return _list->count();
}

Qt::ItemFlags
GenericTableWrapper::flags(const QModelIndex &index) const {
  if (index.isValid())
    return QAbstractTableModel::flags(index) | Qt::ItemIsDragEnabled;
  return QAbstractTableModel::flags(index) | Qt::ItemIsDropEnabled;
}

Qt::DropActions
GenericTableWrapper::supportedDropActions() const {
  return Qt::MoveAction;
}

bool
GenericTableWrapper::insertRows(int row, int count, const QModelIndex &parent) {
  Q_UNUSED(parent); Q_UNUSED(count);

  if (-1 == _insertRow) {
    _insertRow = row;
    return true;
  }
  return false;
}

bool
GenericTableWrapper::removeRows(int row, int count, const QModelIndex &parent) {
  Q_UNUSED(parent);

  if (-1 == _insertRow)
    return false;

  bool success = moveRows(QModelIndex(), row, count,
                          QModelIndex(), _insertRow);
  _insertRow = -1;
  return success;
}

bool
GenericTableWrapper::moveRows(const QModelIndex &sourceParent, int sourceRow, int count,
                             const QModelIndex &destinationParent, int destinationChild)
{
  logDebug() << "Move " << count << " rows from " << sourceRow << " to " << destinationChild;

  beginMoveRows(sourceParent, sourceRow, sourceRow+count-1,
                destinationParent, destinationChild);
  bool success = _list->move(sourceRow, count, destinationChild);
  endMoveRows();

  return success;
}

bool
GenericTableWrapper::canDropMimeData(const QMimeData *data, Qt::DropAction action,
                                 int row, int column, const QModelIndex &parent) const
{
  if (0 != column)
    return false;
  return QAbstractTableModel::canDropMimeData(data, action, row, column, parent);
}

void
GenericTableWrapper::onListDeleted() {
  beginResetModel();
  _list = nullptr;
  endResetModel();
}

void
GenericTableWrapper::onItemAdded(int idx) {
  beginInsertRows(QModelIndex(), idx, idx);
  endInsertRows();
}

void
GenericTableWrapper::onItemRemoved(int idx) {
  beginRemoveRows(QModelIndex(), idx, idx);
  //logDebug() << "Signal removal of item at idx=" << idx;
  endRemoveRows();
}

void
GenericTableWrapper::onItemModified(int idx) {
  emit dataChanged(index(idx,0),index(idx,columnCount()-1));
}

QString
GenericTableWrapper::formatExtensions(int idx) const {
  if (idx >= _list->count())
    return QString();

  ConfigObject *item = _list->get(idx);
  QStringList extensions;
  auto metaObj = item->metaObject();
  for (int i=QObject::staticMetaObject.propertyCount(); i<metaObj->propertyCount(); i++) {
    auto prop = metaObj->property(i);
    if (QMetaType::UnknownType == prop.userType())
      continue;
    QMetaType type(prop.userType());
    if (! (QMetaType::PointerToQObject & type.flags()))
      continue;
    const QMetaObject *propType = type.metaObject();
    if (! propType->inherits(&ConfigExtension::staticMetaObject))
      continue;
    if (prop.read(item).isNull())
      continue;
    extensions.append(prop.name());
  }
  return extensions.join(", ");
}



/* ********************************************************************************************* *
 * Implementation of ChannelListWrapper
 * ********************************************************************************************* */
ChannelListWrapper::ChannelListWrapper(ChannelList *list, QObject *parent)
  : GenericTableWrapper(list, parent)
{
  // pass...
}

int
ChannelListWrapper::columnCount(const QModelIndex &index) const {
  Q_UNUSED(index);
  return 23;
}

QVariant
ChannelListWrapper::data(const QModelIndex &index, int role) const {
  if (nullptr == _list)
    return QVariant();

  if ((! index.isValid()) || (index.row()>=_list->count()))
    return QVariant();

  if (Qt::ForegroundRole == role) {
    const QPalette &palette = qobject_cast<QWidget *>(QObject::parent())->palette();
    QColor active   = palette.color(QPalette::Active, QPalette::Text);
    QColor inactive = palette.color(QPalette::Inactive, QPalette::Text);
    bool isDigital = dynamic_cast<ChannelList *>(_list)->channel(index.row())->is<DMRChannel>();
    switch(index.column()) {
    case 0: case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 8: case 9:
      return active;
    case 13:
      return ((isDigital || dynamic_cast<ChannelList *>(_list)->channel(index.row())->is<M17Channel>())
              ? active : inactive);
    case 11: case 12: case 14:
      return (isDigital ? active : inactive);
    case 15:
      return active;
    case 16:
      return (isDigital ? active : inactive);
    case 17: case 18: case 19: case 20:
      return (isDigital ? inactive : active);
    }
  }

  if ((Qt::DisplayRole!=role) && (Qt::EditRole!=role))
    return QVariant();

  Channel *channel = dynamic_cast<ChannelList *>(_list)->channel(index.row());

  switch (index.column()) {
  case 0:
    if (channel->is<DMRChannel>())
      return tr("DMR");
    else if (channel->is<FMChannel>())
      return tr("FM");
    else if (channel->is<AMChannel>())
      return tr("AM");
    else if (channel->is<M17Channel>())
      return tr("M17");
    else
      return channel->metaObject()->className();
  case 1:
    return channel->name();
  case 2:
    return channel->rxFrequency().format(Frequency::Unit::MHz);
  case 3:
    return channel->txFrequency().format(Frequency::Unit::MHz);
  case 4:
    // M17/FM view: power in watts, as the radio shows it.
    if (! Settings().showDMRFeatures()) {
      const Config *cfg = channel->config();
      Channel::Power def = cfg ? cfg->settings()->power() : Channel::Power::High;
      return Channel::formatMilliwatts(channel->effectiveMilliwatts(def));
    }
    if (channel->defaultPower())
      return tr("[Default]");
    switch (channel->power()) {
    case Channel::Power::Max: return tr("Max"); break;
    case Channel::Power::High: return tr("High"); break;
    case Channel::Power::Mid: return tr("Mid"); break;
    case Channel::Power::Low: return tr("Low"); break;
    case Channel::Power::Min: return tr("Min"); break;
    }
    break;
  case 5:
    if (channel->defaultTimeout())
      return tr("[Default]");
    if (channel->timeoutDisabled())
      return tr("Off");
    return channel->timeout().format();
  case 6:
    return channel->rxOnly() ? tr("On") : tr("Off");
  case 7:
    if (DMRChannel *dmr = channel->as<DMRChannel>()) {
      switch (dmr->admit()) {
      case DMRChannel::Admit::Always: return tr("Always"); break;
      case DMRChannel::Admit::Free: return tr("Free"); break;
      case DMRChannel::Admit::ColorCode: return tr("Color"); break;
      }
    } else if (FMChannel *fm = channel->as<FMChannel>()) {
      switch (fm->admit()) {
      case FMChannel::Admit::Always: return tr("Always"); break;
      case FMChannel::Admit::Free: return tr("Free"); break;
      case FMChannel::Admit::Tone: return tr("Tone"); break;
      }
    } else {
      return tr("[None]");
    }
    break;
  case 8:
    if (channel->scanList()) {
      return channel->scanList()->name();
    } else {
      return QString("-");
    }
  case 9: { // Collect zones, the channel is a member of
      QStringList zones;
      for(int i=0;i<channel->config()->zones()->count(); i++) {
        Zone *zone = channel->config()->zones()->zone(i);
        if (zone->contains(channel))
          zones.append(zone->name());
      }
      return zones.join(", ");
    } break;
  case 10:
    if (DMRChannel *digi = channel->as<DMRChannel>()) {
      return digi->colorCode();
    } else if (M17Channel *m17 = channel->as<M17Channel>()) {
            return m17->accessNumber();
    } else if (channel->is<FMChannel>()) {
      return tr("[None]");
    }
    break;
  case 11:
    if (DMRChannel *digi = channel->as<DMRChannel>()) {
      return (DMRChannel::TimeSlot::TS1 == digi->timeSlot()) ? 1 : 2;
    } else {
      return tr("[None]");
    }
    break;
  case 12:
    if (DMRChannel *digi = channel->as<DMRChannel>()) {
      if (digi->groupList()) {
        return digi->groupList()->name();
      } else {
        return QString("-");
      }
    } else {
      return tr("[None]");
    }
    break;
  case 13:
    if (DMRChannel *digi = channel->as<DMRChannel>()) {
      if (digi->contact())
        return digi->contact()->name();
      else
        return QString("-");
    } else if (M17Channel *m17 = channel->as<M17Channel>()) {
      if (m17->contact())
        return m17->contact()->name();
      else
        return QString("-");
    } else {
      return tr("[None]");
    }
    break;
  case 14:
    if (DMRChannel *digi = channel->as<DMRChannel>()) {
      if ((nullptr == digi->radioId()) || (DefaultRadioID::get() == digi->radioId()))
        return tr("[Default]");
      return digi->radioId()->name();
    } else {
      return tr("[None]");
    }
    break;
  case 15:
    if (DMRChannel *digi = channel->as<DMRChannel>()) {
      if (digi->aprs())
        return digi->aprs()->name();
      else
        return QString("-");
    } else if (FMChannel *analog = channel->as<FMChannel>()) {
      if (analog->aprs())
        return analog->aprs()->name();
      else
        return QString("-");
    } else {
      return QString("-");
    }
    break;
  case 16:
    if (DMRChannel *digi = channel->as<DMRChannel>()) {
      if (nullptr == digi->roaming())
        return QString("-");
      else if (DefaultRoamingZone::get() == digi->roaming())
        return tr("[Default]");
      return digi->roaming()->name();
    } else {
      return tr("[None]");
    }
    break;
  case 17:
    if (channel->is<DMRChannel>() || channel->is<M17Channel>()) {
      return tr("[None]");
    } else if (FMChannel *fm = channel->as<FMChannel>()) {
      if (fm->defaultSquelch())
        return tr("[Default]");
      if (fm->squelchDisabled())
        return tr("Open");
      else
        return fm->squelch().value();
    } else if (AMChannel *am = channel->as<AMChannel>()) {
      if (am->defaultSquelch())
        return tr("[Default]");
      if (am->squelchDisabled())
        return tr("Open");
      else
        return am->squelch().value();
    }
    break;
  case 18:
    if (channel->is<DMRChannel>() || channel->is<AMChannel>()) {
      return tr("[None]");
    } else if (FMChannel *analog = channel->as<FMChannel>()) {
      return analog->rxTone().format();
    }
    break;
  case 19:
    if (channel->is<DMRChannel>() || channel->is<AMChannel>()) {
      return tr("[None]");
    } else if (FMChannel *analog = channel->as<FMChannel>()) {
      return analog->txTone().format();
    }
    break;
  case 20:
    if (channel->is<DMRChannel>() || channel->is<AMChannel>()) {
      return tr("[None]");
    } else if (FMChannel *analog = channel->as<FMChannel>()) {
      if (FMChannel::Bandwidth::Wide == analog->bandwidth()) {
        return tr("Wide");
      } else
        return tr("Narrow");
    }
    break;
  case 21: {
      auto exts = formatExtensions(index.row());
      if (exts.isEmpty())
        return tr("[None]");
      return exts;
    }
  case 22: {
      // Repeater offset (TX - RX), as shown on the radio.
      qint64 offset = qint64(channel->txFrequency().inHz()) - qint64(channel->rxFrequency().inHz());
      if (0 == offset)
        return tr("Simplex");
      QString sign = (offset > 0) ? "+" : "-";
      qint64 hz = qAbs(offset);
      if (hz < 1000000)
        return QString("%1%2 kHz").arg(sign).arg(QLocale().toString(double(hz)/1e3, 'g', 6));
      return QString("%1%2 MHz").arg(sign).arg(QLocale().toString(double(hz)/1e6, 'g', 8));
    }
  default:
    break;
  }

  return QVariant();
}

QVariant
ChannelListWrapper::headerData(int section, Qt::Orientation orientation, int role) const {
  if ((Qt::ToolTipRole == role) && (Qt::Horizontal == orientation) && (2 == section)
      && (! Settings().showDMRFeatures()))
    return tr("Receive frequency. The radio transmits on Frequency + Offset.");
  if ((Qt::DisplayRole!=role) || (Qt::Horizontal!=orientation))
    return QVariant();
  // Without DMR features (M17/FM view) zones are banks, the color code column shows the M17
  // channel access number and the contact column the M17 destination.
  bool dmr = Settings().showDMRFeatures();
  switch (section) {
  case 0: return dmr ? tr("Type") : tr("Mode"); // radio menu: Channel Setup > Mode
  case 1: return tr("Name");
  // M17/FM view: "Frequency" and a signed "Offset", as in CHIRP and the Icom CPS.
  case 2: return dmr ? tr("RX Frequency") : tr("Frequency");
  case 3: return tr("TX Frequency");
  case 4: return tr("Power");
  case 5: return tr("Timeout");
  case 6: return tr("RX Only");
  case 7: return tr("Admit");
  case 8: return tr("Scan List");
  case 9: return dmr ? tr("Zones") : tr("Memory Banks");
  case 10: return dmr ? tr("CC / CAN") : tr("CAN");
  case 11: return tr("TS");
  case 12: return tr("RX Group List");
  case 13: return dmr ? tr("TX Contact") : tr("Destination");
  case 14: return tr("DMR ID");
  case 15: return tr("GPS/APRS");
  case 16: return tr("Roaming");
  case 17: return tr("Squelch");
  case 18: return tr("RX Tone");
  case 19: return tr("TX Tone");
  case 20: return tr("Bandwidth");
  case 21: return tr("Extensions");
  case 22: return tr("Offset");
    default:
      break;
  }
  return QVariant();
}


/* ********************************************************************************************* *
 * Implementation of ChannelRefListWrapper
 * ********************************************************************************************* */
ChannelRefListWrapper::ChannelRefListWrapper(ChannelRefList *list, QObject *parent)
  : GenericListWrapper(list, parent)
{
  // pass...
}

QVariant
ChannelRefListWrapper::data(const QModelIndex &index, int role) const {
  if ((! index.isValid()) || (index.row()>=_list->count()))
    return QVariant();
  Channel *ch = _list->get(index.row())->as<Channel>();
  if (Qt::SizeHintRole == role)
    return QSize(0, 32);
  if (Qt::DisplayRole != role)
    return QVariant();
  if (Settings().showDMRFeatures())
    return ch->name();
  // M17/FM view: name, frequency and mode, as on the radio
  QString mode = ch->is<M17Channel>() ? "M17" : (ch->is<FMChannel>() ? "FM" : "");
  return QString("%1   \u2014   %2 MHz  %3").arg(ch->name())
      .arg(ch->rxFrequency().inMHz(), 0, 'f', 4).arg(mode);
}

QVariant
ChannelRefListWrapper::headerData(int section, Qt::Orientation orientation, int role) const {
  if ((0!=section) || (Qt::Horizontal!=orientation) || (Qt::DisplayRole!=role))
    return QVariant();
  return tr("Channel");
}


/* ********************************************************************************************* *
 * Implementation of RoamingChannelListWrapper
 * ********************************************************************************************* */
RoamingChannelListWrapper::RoamingChannelListWrapper(RoamingChannelList *list, QObject *parent)
  : GenericTableWrapper(list, parent)
{
  // pass...
}

int
RoamingChannelListWrapper::columnCount(const QModelIndex &index) const {
  Q_UNUSED(index);
  return 7;
}

QVariant
RoamingChannelListWrapper::data(const QModelIndex &index, int role) const {
  if ((Qt::DisplayRole!=role) || (! index.isValid()) || (index.row() >= _list->count()))
    return QVariant();

  RoamingChannel *ch = _list->get(index.row())->as<RoamingChannel>();

  // Dispatch by column
  switch (index.column()) {
  case 0: return ch->name();
  case 1: return ch->rxFrequency().format(Frequency::Unit::MHz);
  case 2: return ch->txFrequency().format(Frequency::Unit::MHz);
  case 3:
    if (ch->colorCodeOverridden())
      return ch->colorCode();
    return tr("[Selected]");
  case 4:
    if (ch->timeSlotOverridden()) {
      switch(ch->timeSlot()) {
      case DMRChannel::TimeSlot::TS1: return 1;
      case DMRChannel::TimeSlot::TS2: return 2;
      }
    }
    return tr("[Selected]");
  case 5: {
      QStringList zones;
      for(int i=0;i<ch->config()->roamingZones()->count(); i++) {
        RoamingZone *zone = ch->config()->roamingZones()->zone(i);
        if (zone->contains(ch))
          zones.append(zone->name());
      }
      return zones.join(", ");
    } break;

  case 6: {
    auto exts = formatExtensions(index.row());
    if (exts.isEmpty())
      return tr("[None]");
    return exts;
  }

  default: break;
  }

  return QVariant();
}

QVariant
RoamingChannelListWrapper::headerData(int section, Qt::Orientation orientation, int role) const {
  if ((Qt::Horizontal!=orientation) || (Qt::DisplayRole!=role))
    return QVariant();
  switch (section) {
  case 0: return tr("Name");
  case 1: return tr("RX Frequency");
  case 2: return tr("TX Frequency");
  case 3: return tr("CC");
  case 4: return tr("TS");
  case 5: return tr("Zones");
  case 6: return tr("Extensions");
  default: break;
  }
  return QVariant();
}


/* ********************************************************************************************* *
 * Implementation of RoamingChannelRefListWrapper
 * ********************************************************************************************* */
RoamingChannelRefListWrapper::RoamingChannelRefListWrapper(RoamingChannelRefList *list, QObject *parent)
  : GenericListWrapper(list, parent)
{
  // pass...
}

QVariant
RoamingChannelRefListWrapper::data(const QModelIndex &index, int role) const {
  if ((Qt::DisplayRole!=role) || (! index.isValid()) || (index.row() >= _list->count()))
    return QVariant();
  return _list->get(index.row())->as<RoamingChannel>()->name();
}

QVariant
RoamingChannelRefListWrapper::headerData(int section, Qt::Orientation orientation, int role) const {
  if ((0!=section) || (Qt::Horizontal!=orientation) || (Qt::DisplayRole!=role))
    return QVariant();
  return tr("Roaming Channel");
}


/* ********************************************************************************************* *
 * Implementation of ContactListWrapper
 * ********************************************************************************************* */
ContactListWrapper::ContactListWrapper(ContactList *list, QObject *parent)
  : GenericTableWrapper(list, parent)
{
  // pass...
}

int
ContactListWrapper::columnCount(const QModelIndex &index) const {
  Q_UNUSED(index);
  return 5;
}

QVariant
ContactListWrapper::data(const QModelIndex &index, int role) const {
  if ((!index.isValid()) || (index.row()>=_list->count()))
    return QVariant();

  if (Qt::DisplayRole == role) {
    Contact *contact = _list->get(index.row())->as<Contact>();
    if (contact->is<DTMFContact>()) {
      DTMFContact *dtmf = contact->as<DTMFContact>();
      switch (index.column()) {
        case 0:
          return tr("DTMF");
        case 1:
          return dtmf->name();
        case 2:
          return dtmf->number();
        case 3:
          return (dtmf->ring() ? tr("On") : tr("Off"));
        case 4:
          return formatExtensions(index.row());
        default:
          return QVariant();
      }
    } else if (contact->is<DMRContact>()) {
      DMRContact *dmr = contact->as<DMRContact>();
      switch (index.column()) {
      case 0:
        switch (dmr->type()) {
        case DMRContact::PrivateCall: return tr("Private Call");
        case DMRContact::GroupCall: return tr("Group Call");
        case DMRContact::AllCall: return tr("All Call");
        }
      break;
      case 1:
      return dmr->name();
      case 2:
      return dmr->number();
      case 3:
      return (dmr->ring() ? tr("On") : tr("Off"));
      case 4: {
        auto exts = formatExtensions(index.row());
        if (exts.isEmpty())
          return tr("[None]");
        return exts;
      }
      default:
      return QVariant();
      }
    } else if (contact->is<M17Contact>()) {
      M17Contact *m17 = contact->as<M17Contact>();
      switch (index.column()) {
      case 0:
        if (m17->isBroadcast())
          return tr("M17");
        if (M17Destination::isReflector(m17->call()))
          return tr("Reflector");
        if (M17Destination::isCommand(m17->call()))
          return tr("Command");
        return tr("Station");
      case 1:
        return m17->name();
      case 2:
        if (m17->isBroadcast())
          return tr("[Broadcast]");
        return m17->call();
      case 3:
        return (m17->ring() ? tr("On") : tr("Off"));
      default:
        return QVariant();
      }
    }
  } else if ((Qt::ToolTipRole == role) || (Qt::ForegroundRole == role)) {
    // Station addresses a hotspot would take for a reflector
    Contact *contact = _list->get(index.row())->as<Contact>();
    if ((2 == index.column()) && contact->is<M17Contact>()
        && (! contact->as<M17Contact>()->isBroadcast())
        && M17Destination::hotspotTakesForReflector(contact->as<M17Contact>()->call())) {
      if (Qt::ToolTipRole == role)
        return M17Destination::hotspotWarning();
      return QColor("#9a6400");
    }
  }

  return QVariant();
}


QVariant
ContactListWrapper::headerData(int section, Qt::Orientation orientation, int role) const {
  if ((Qt::DisplayRole != role) || (Qt::Horizontal != orientation)) {
    return QVariant();
  }
  if (0 == section) {
    return tr("Type");
  } else if (1 == section) {
    return tr("Name");
  } else if (2 == section) {
    return Settings().showDMRFeatures() ? tr("Number") : tr("Address");
  } else if (3 == section) {
    return tr("RX Tone");
  } else if (4 == section) {
    return tr("Extensions");
  }
  return QVariant();
}


/* ********************************************************************************************* *
 * Implementation of ZoneListWrapper
 * ********************************************************************************************* */
ZoneListWrapper::ZoneListWrapper(ZoneList *list, QObject *parent)
  : GenericListWrapper(list, parent)
{
  // pass...
}

QVariant
ZoneListWrapper::data(const QModelIndex &index, int role) const {
  if ((index.row()>=_list->count()) || (0 != index.column()))
    return QVariant();
  Zone *zone = _list->get(index.row())->as<Zone>();
  int count = zone->A()->count() + zone->B()->count();
  // The channels saved on the radio, as last entry of the bank list on the radio
  bool devmem = OpenRTXDeviceMemory::isDeviceMemory(zone);
  if (Qt::DisplayRole == role) {
    if (Settings().showDMRFeatures())
      return zone->name();
    if (devmem)
      return tr("%1   \u2014   saved on the radio, %2 of %3")
          .arg(zone->name()).arg(count).arg(OpenRTXDeviceMemory::Slots);
    if (1 == count)
      return tr("%1   \u2014   1 channel").arg(zone->name());
    return tr("%1   \u2014   %2 channels").arg(zone->name()).arg(count);
  } else if ((Qt::ToolTipRole == role) && devmem) {
    return tr("Channels saved on the radio with Save Channel. Double-click to edit, delete, or "
              "move them into a memory bank.");
  } else if ((Qt::FontRole == role) && devmem) {
    QFont f; f.setItalic(true);
    return f;
  } else if (Qt::SizeHintRole == role) {
    return QSize(0, 34);
  }
  return QVariant();
}

QVariant
ZoneListWrapper::headerData(int section, Qt::Orientation orientation, int role) const {
  if ((Qt::DisplayRole!=role) || (Qt::Horizontal!=orientation) || (0 != section))
    return QVariant();
  return tr("Zone");
}


/* ********************************************************************************************* *
 * Implementation of PositioningSystemListWrapper
 * ********************************************************************************************* */
PositioningSystemListWrapper::PositioningSystemListWrapper(PositionReportingSystems *list, QObject *parent)
  : GenericTableWrapper(list, parent)
{
  // pass...
}

int
PositioningSystemListWrapper::columnCount(const QModelIndex &idx) const {
  Q_UNUSED(idx);
  return 7;
}

QVariant
PositioningSystemListWrapper::data(const QModelIndex &index, int role) const {
  if ((! index.isValid()) || (index.row()>=_list->count()))
    return QVariant();
  if ((Qt::DisplayRole!=role) && (Qt::EditRole!=role))
    return QVariant();

  PositionReportingSystem *sys = _list->get(index.row())->as<PositionReportingSystem>();

  switch (index.column()) {
  case 0:
    if (sys->is<DMRAPRSSystem>())
      return tr("DMR");
    else if (sys->is<FMAPRSSystem>())
      return tr("APRS");
    else
      return QString("Oops!");

  case 1:
    return sys->name();

  case 2:
    if (sys->is<DMRAPRSSystem>()) {
      if (! sys->as<DMRAPRSSystem>()->hasContact())
        return tr("[None]");
      return sys->as<DMRAPRSSystem>()->contact()->name();
    } else if (sys->is<FMAPRSSystem>())
      return QString("%1-%2").arg(sys->as<FMAPRSSystem>()->destination())
          .arg(sys->as<FMAPRSSystem>()->destSSID());
    break;

  case 3:
    if (Qt::DisplayRole == role)
      return sys->period().format();
    else if (Qt::EditRole == role)
      return QVariant::fromValue(sys->period());
    break;

  case 4:
    if (sys->is<DMRAPRSSystem>()) {
      if (! sys->as<DMRAPRSSystem>()->hasRevertChannel())
        return tr("[Selected]");
      return sys->as<DMRAPRSSystem>()->revertChannel()->name();
    } else if (sys->is<FMAPRSSystem>()) {
      if (! sys->as<FMAPRSSystem>()->hasRevertChannel())
        return tr("[Selected]");
      return sys->as<FMAPRSSystem>()->revertChannel()->name();
    }
  break;

  case 5:
    if (sys->is<DMRAPRSSystem>())
      return tr("[None]");
    else if (sys->is<FMAPRSSystem>())
      return sys->as<FMAPRSSystem>()->message();
  break;

  case 6: {
    auto exts = formatExtensions(index.row());
    if (exts.isEmpty())
      return tr("[None]");
    return exts;
  }

  default:
    break;
  }

  return QVariant();
}

QVariant
PositioningSystemListWrapper::headerData(int section, Qt::Orientation orientation, int role) const {
  if ((Qt::DisplayRole!=role) || (Qt::Horizontal!=orientation))
    return QVariant();
  switch (section) {
  case 0: return tr("Type");
  case 1: return tr("Name");
  case 2: return tr("Destination");
  case 3: return tr("Period");
  case 4: return tr("Channel");
  case 5: return tr("Message");
  case 6: return tr("Extensions");
  default:
    break;
  }
  return QVariant();
}


/* ********************************************************************************************* *
 * Implementation of ScanListsWrapper
 * ********************************************************************************************* */
ScanListsWrapper::ScanListsWrapper(ScanLists *list, QObject *parent)
  : GenericListWrapper(list, parent)
{
  // pass...
}

QVariant
ScanListsWrapper::data(const QModelIndex &index, int role) const {
  if ((Qt::DisplayRole!=role) || (index.row()>=_list->count()) || (0 != index.column()))
    return QVariant();
  return _list->get(index.row())->as<ScanList>()->name();
}

QVariant
ScanListsWrapper::headerData(int section, Qt::Orientation orientation, int role) const {
  if ((Qt::DisplayRole!=role) || (Qt::Horizontal!=orientation) || (0 != section))
    return QVariant();
  return tr("Scan-List");
}


/* ********************************************************************************************* *
 * Implementation of GroupListsWrapper
 * ********************************************************************************************* */
GroupListsWrapper::GroupListsWrapper(RXGroupLists *list, QObject *parent)
  : GenericListWrapper(list, parent)
{
  // pass...
}

QVariant
GroupListsWrapper::data(const QModelIndex &index, int role) const {
  if ((Qt::DisplayRole!=role) || (! index.isValid()) || (index.row()>=_list->count()))
    return QVariant();
  return _list->get(index.row())->as<RXGroupList>()->name();
}

QVariant
GroupListsWrapper::headerData(int section, Qt::Orientation orientation, int role) const {
  if ((0!=section) || (Qt::Horizontal!=orientation) || (Qt::DisplayRole!=role))
    return QVariant();
  return tr("RX Group Lists");
}


/* ********************************************************************************************* *
 * Implementation of GroupListWrapper
 * ********************************************************************************************* */
GroupListWrapper::GroupListWrapper(RXGroupList *list, QObject *parent)
  : GenericListWrapper(list->contacts(), parent)
{
  // pass...
}

QVariant
GroupListWrapper::data(const QModelIndex &index, int role) const {
  if ((Qt::DisplayRole!=role) || (! index.isValid()) || (index.row()>=_list->count()))
    return QVariant();
  return _list->get(index.row())->as<DMRContact>()->name();
}

QVariant
GroupListWrapper::headerData(int section, Qt::Orientation orientation, int role) const {
  if ((0!=section) || (Qt::Horizontal!=orientation) || (Qt::DisplayRole!=role))
    return QVariant();
  return tr("Contact");
}


/* ********************************************************************************************* *
 * Implementation of RoamingListWrapper
 * ********************************************************************************************* */
RoamingListWrapper::RoamingListWrapper(RoamingZoneList *list, QObject *parent)
  : GenericListWrapper(list, parent)
{
  // pass...
}

QVariant
RoamingListWrapper::data(const QModelIndex &index, int role) const {
  if ((Qt::DisplayRole!=role) || (index.row()>=_list->count()) || (0 != index.column()))
    return QVariant();
  RoamingZone *zone = _list->get(index.row())->as<RoamingZone>();
  return tr("%1 (containing %2 channels)").arg(zone->name()).arg(zone->count());
}

QVariant
RoamingListWrapper::headerData(int section, Qt::Orientation orientation, int role) const {
  if ((Qt::DisplayRole!=role) || (Qt::Horizontal!=orientation) || (0 != section))
    return QVariant();
  return tr("Roaming zone");
}


/* ********************************************************************************************* *
 * Implementation of RadioIdListWrapper
 * ********************************************************************************************* */
RadioIdListWrapper::RadioIdListWrapper(RadioIDList *list, QObject *parent)
  : GenericTableWrapper(list, parent)
{
  // pass...
}

int
RadioIdListWrapper::columnCount(const QModelIndex &idx) const {
  Q_UNUSED(idx);
  return 4;
}

QVariant
RadioIdListWrapper::data(const QModelIndex &index, int role) const {
  if ((! index.isValid()) || (index.row()>=_list->count()))
    return QVariant();
  if ((Qt::DisplayRole!=role) && (Qt::EditRole!=role))
    return QVariant();

  DMRRadioID *id = _list->get(index.row())->as<DMRRadioID>();

  switch (index.column()) {
  case 0:
    return ("DMR");
  case 1:
    return id->name();
  case 2:
    return id->number();
  case 3:{
    auto exts = formatExtensions(index.row());
    if (exts.isEmpty())
      return tr("[None]");
    return exts;
  }
  default:
    break;
  }

  return QVariant();
}

QVariant
RadioIdListWrapper::headerData(int section, Qt::Orientation orientation, int role) const {
  if ((Qt::DisplayRole!=role) || (Qt::Horizontal!=orientation))
    return QVariant();
  switch (section) {
  case 0: return tr("Type");
  case 1: return tr("Name");
  case 2: return tr("Number");
  case 3: return tr("Extensions");
  default:
    break;
  }
  return QVariant();
}


