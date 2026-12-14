#include "firmwarelibrary.hh"
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QCryptographicHash>
#include <QSaveFile>

static QString kindKey(FirmwareLibrary::Kind kind) {
  switch (kind) {
  case FirmwareLibrary::Kind::Imported: return "imported";
  case FirmwareLibrary::Kind::Backup: return "backup";
  case FirmwareLibrary::Kind::Bootloader: return "bootloader";
  }
  return "imported";
}

static FirmwareLibrary::Kind kindFromKey(const QString &key) {
  if ("backup" == key) return FirmwareLibrary::Kind::Backup;
  if ("bootloader" == key) return FirmwareLibrary::Kind::Bootloader;
  return FirmwareLibrary::Kind::Imported;
}

FirmwareLibrary::FirmwareLibrary(QObject *parent)
  : QObject(parent), _entries()
{
  QDir().mkpath(directory());
  load();
}

QString
FirmwareLibrary::directory() const {
  return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath("firmware");
}

const QList<FirmwareLibrary::Entry> &
FirmwareLibrary::entries() const {
  return _entries;
}

QString
FirmwareLibrary::path(const Entry &entry) const {
  return QDir(directory()).filePath(entry.file);
}

QString
FirmwareLibrary::kindName(Kind kind) {
  switch (kind) {
  case Kind::Imported: return tr("Imported");
  case Kind::Backup: return tr("Backup");
  case Kind::Bootloader: return tr("Bootloader");
  }
  return QString();
}

void
FirmwareLibrary::load() {
  _entries.clear();
  QFile file(QDir(directory()).filePath("index.json"));
  if (! file.open(QIODevice::ReadOnly))
    return;
  foreach (QJsonValue val, QJsonDocument::fromJson(file.readAll()).array()) {
    QJsonObject obj = val.toObject();
    Entry e;
    e.file = obj["file"].toString();
    e.name = obj["name"].toString();
    e.kind = kindFromKey(obj["kind"].toString());
    e.origin = obj["origin"].toString();
    e.sha256 = obj["sha256"].toString();
    e.size = obj["size"].toInteger();
    e.added = QDateTime::fromString(obj["added"].toString(), Qt::ISODate);
    e.lastGood = obj["lastGood"].toBool();
    if ((! e.file.isEmpty()) && QFile::exists(path(e)))
      _entries.append(e);
  }
}

bool
FirmwareLibrary::save() const {
  QJsonArray arr;
  foreach (const Entry &e, _entries) {
    QJsonObject obj;
    obj["file"] = e.file; obj["name"] = e.name; obj["kind"] = kindKey(e.kind);
    obj["origin"] = e.origin; obj["sha256"] = e.sha256; obj["size"] = e.size;
    obj["added"] = e.added.toString(Qt::ISODate); obj["lastGood"] = e.lastGood;
    arr.append(obj);
  }
  QSaveFile file(QDir(directory()).filePath("index.json"));
  if (! file.open(QIODevice::WriteOnly))
    return false;
  file.write(QJsonDocument(arr).toJson());
  return file.commit();
}

int
FirmwareLibrary::add(const QByteArray &data, const QString &name, Kind kind,
                     const QString &origin, QString *error)
{
  QString sha = QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
  for (int i=0; i<_entries.size(); i++)
    if ((_entries[i].sha256 == sha) && (_entries[i].kind == kind))
      return i;

  Entry e;
  e.added = QDateTime::currentDateTime();
  e.file = QString("%1-%2-%3.bin").arg(e.added.toString("yyyyMMdd-HHmmss"))
      .arg(kindKey(kind)).arg(sha.left(8));
  e.name = name; e.kind = kind; e.origin = origin; e.sha256 = sha; e.size = data.size();
  e.lastGood = false;

  QSaveFile file(path(e));
  if ((! file.open(QIODevice::WriteOnly)) || (data.size() != file.write(data)) || (! file.commit())) {
    if (error)
      *error = tr("Cannot write '%1': %2").arg(path(e)).arg(file.errorString());
    return -1;
  }
  _entries.prepend(e);
  save();
  emit changed();
  return 0;
}

bool
FirmwareLibrary::read(int idx, QByteArray &data, QString *error) const {
  if ((idx < 0) || (idx >= _entries.size()))
    return false;
  QFile file(path(_entries[idx]));
  if (! file.open(QIODevice::ReadOnly)) {
    if (error) *error = tr("Cannot read '%1': %2").arg(file.fileName()).arg(file.errorString());
    return false;
  }
  data = file.readAll();
  if (QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex() != _entries[idx].sha256) {
    if (error) *error = tr("The file '%1' was changed or damaged (checksum mismatch).").arg(file.fileName());
    return false;
  }
  return true;
}

bool
FirmwareLibrary::remove(int idx) {
  if ((idx < 0) || (idx >= _entries.size()))
    return false;
  QFile::remove(path(_entries[idx]));
  _entries.removeAt(idx);
  save();
  emit changed();
  return true;
}

void
FirmwareLibrary::setLastGood(int idx) {
  for (int i=0; i<_entries.size(); i++)
    _entries[i].lastGood = (i == idx);
  save();
  emit changed();
}
