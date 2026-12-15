#include "reflectordirectory.hh"
#include "config.hh"
#include "contact.hh"
#include "settings.hh"
#include "qrtxui.hh"
#include "logger.hh"
#include <QApplication>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QRegularExpression>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QEventLoop>
#include <QLineEdit>
#include <QTableWidget>
#include <QHeaderView>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QRegularExpressionValidator>
#include <QTimer>
#include <algorithm>

/* Sources of the reflector list. DVRef is the directory mrefd reflectors register with, the
 * M17 project generates M17Hosts.txt from it every hour (for WPSD hotspots). The URLs can be
 * changed in the settings file (m17Reflectors/dvrefUrl, m17Reflectors/hostFileUrl). */
static const char *DVRefUrl = "https://dvref.com/api/v2/mrefd/reflectors/?include_description=true";
static const char *HostFileUrl =
    "https://raw.githubusercontent.com/M17-Project/WPSD_CustomBinaries-Source/HEAD/M17Gateway/M17Hosts.txt";
static const int TimeoutMs = 20000;

QString
M17ReflectorList::defaultDVRefUrl() {
  return DVRefUrl;
}

QString
M17ReflectorList::defaultHostFileUrl() {
  return HostFileUrl;
}


/* ********************************************************************************************* *
 * M17ReflectorList
 * ********************************************************************************************* */
M17ReflectorList::M17ReflectorList()
  : _reflectors(), _updated(), _source()
{
}

QString
M17ReflectorList::fileName() {
  QDir data(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
  data.mkpath(".");
  return data.absoluteFilePath("m17-reflectors.json");
}

bool
M17ReflectorList::load() {
  QFile file(fileName());
  if (! file.open(QIODevice::ReadOnly))
    return false;
  QJsonObject doc = QJsonDocument::fromJson(file.readAll()).object();
  _reflectors.clear();
  foreach (QJsonValue v, doc.value("reflectors").toArray()) {
    QJsonObject o = v.toObject();
    M17Reflector r;
    r.designator = o.value("designator").toString();
    r.name = o.value("name").toString();
    r.country = o.value("country").toString();
    foreach (QJsonValue m, o.value("modules").toArray())
      r.modules.append(m.toString());
    if (3 == r.designator.size())
      _reflectors.append(r);
  }
  _updated = QDateTime::fromString(doc.value("updated").toString(), Qt::ISODate);
  _source = doc.value("source").toString();
  return ! _reflectors.isEmpty();
}

bool
M17ReflectorList::save() const {
  QJsonArray list;
  foreach (M17Reflector r, _reflectors) {
    QJsonObject o;
    o.insert("designator", r.designator);
    o.insert("name", r.name);
    o.insert("country", r.country);
    o.insert("modules", QJsonArray::fromStringList(r.modules));
    list.append(o);
  }
  QJsonObject doc;
  doc.insert("updated", _updated.toString(Qt::ISODate));
  doc.insert("source", _source);
  doc.insert("reflectors", list);
  QFile file(fileName());
  if (! file.open(QIODevice::WriteOnly))
    return false;
  file.write(QJsonDocument(doc).toJson());
  return true;
}

bool
M17ReflectorList::isEmpty() const {
  return _reflectors.isEmpty();
}

bool
M17ReflectorList::isOutdated() const {
  return (! _updated.isValid()) || (_updated.daysTo(QDateTime::currentDateTimeUtc()) >= 7);
}

const QList<M17Reflector> &
M17ReflectorList::reflectors() const {
  return _reflectors;
}

QDateTime
M17ReflectorList::updated() const {
  return _updated;
}

QString
M17ReflectorList::source() const {
  return _source;
}

static QString
jsonText(const QJsonValue &v) {
  if (v.isString())
    return v.toString().simplified();
  if (v.isDouble())
    return QString::number(v.toInt());
  return QString();
}

bool
M17ReflectorList::parseDVRef(const QByteArray &data) {
  QJsonParseError err;
  QJsonDocument doc = QJsonDocument::fromJson(data, &err);
  if (QJsonParseError::NoError != err.error)
    return false;
  // {"status": "success", "data": {"reflectors": [...]}}; also accepts a bare list.
  QJsonArray list;
  if (doc.isArray())
    list = doc.array();
  else
    list = doc.object().value("data").toObject().value("reflectors").toArray();
  QList<M17Reflector> result;
  foreach (QJsonValue v, list) {
    QJsonObject o = v.toObject();
    M17Reflector r;
    r.designator = jsonText(o.value("designator")).toUpper();
    r.designator.remove(QRegularExpression("^M17-"));
    if (! QRegularExpression("^[A-Z0-9]{3}$").match(r.designator).hasMatch())
      continue;
    r.name = jsonText(o.value("description"));
    if (r.name.isEmpty())
      r.name = jsonText(o.value("name"));
    if (r.name.isEmpty())
      r.name = jsonText(o.value("sponsor"));
    r.country = jsonText(o.value("country")).toUpper();
    if (2 != r.country.size())
      r.country.clear();
    foreach (QJsonValue m, o.value("modules").toArray()) {
      QString l = jsonText(m).toUpper();
      if ((1 == l.size()) && l[0].isLetter())
        r.modules.append(l);
    }
    std::sort(r.modules.begin(), r.modules.end());
    result.append(r);
  }
  if (result.isEmpty())
    return false;
  _reflectors = result;
  finish("DVRef (dvref.com)");
  return true;
}

bool
M17ReflectorList::parseHostFile(const QByteArray &data) {
  QRegularExpression comment("^#\\s*M17-([A-Z0-9]{3})\\s+(.*)$");
  QRegularExpression host("^M17-([A-Z0-9]{3})\\s+\\S+\\s+\\d+");
  QHash<QString, M17Reflector> byDesignator;
  QStringList order;
  foreach (QByteArray raw, data.split('\n')) {
    QString line = QString::fromUtf8(raw).trimmed();
    QRegularExpressionMatch m = comment.match(line);
    if (m.hasMatch()) {
      M17Reflector r;
      r.designator = m.captured(1);
      // "Name, CC https://..."
      QString rest = m.captured(2);
      rest.remove(QRegularExpression("\\s*https?://\\S+\\s*$"));
      QRegularExpressionMatch cc = QRegularExpression("^(.*),\\s*([A-Z]{2})$").match(rest);
      if (cc.hasMatch()) {
        r.name = cc.captured(1).simplified();
        r.country = cc.captured(2);
      } else {
        r.name = rest.simplified();
      }
      if (! byDesignator.contains(r.designator))
        order.append(r.designator);
      byDesignator[r.designator] = r;
      continue;
    }
    m = host.match(line);
    if (m.hasMatch() && (! byDesignator.contains(m.captured(1)))) {
      M17Reflector r; r.designator = m.captured(1);
      byDesignator[r.designator] = r;
      order.append(r.designator);
    }
  }
  if (order.isEmpty())
    return false;
  _reflectors.clear();
  foreach (QString d, order)
    _reflectors.append(byDesignator[d]);
  finish("M17Hosts.txt (M17 project)");
  return true;
}

void
M17ReflectorList::finish(const QString &source) {
  std::sort(_reflectors.begin(), _reflectors.end(), [](const M17Reflector &a, const M17Reflector &b) {
    return a.designator < b.designator; });
  _updated = QDateTime::currentDateTimeUtc();
  _source = source;
}


/* ********************************************************************************************* *
 * ReflectorDirectoryDialog
 * ********************************************************************************************* */
static bool
fetch(QNetworkAccessManager *network, const QUrl &url, QByteArray &data, QString &error,
      bool json) {
  QNetworkRequest request(url);
  request.setHeader(QNetworkRequest::UserAgentHeader,
                    QString("qRTX/%1").arg(QApplication::applicationVersion()));
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);
  if (json) {
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("X-DVRef-Contact", "https://github.com/UnImAtrIXzEr0/qRTX");
  }
  request.setTransferTimeout(TimeoutMs);
  QApplication::setOverrideCursor(Qt::WaitCursor);
  QNetworkReply *reply = network->get(request);
  QEventLoop loop;
  QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
  loop.exec(QEventLoop::ExcludeUserInputEvents);
  QApplication::restoreOverrideCursor();
  data = reply->readAll();
  bool ok = (QNetworkReply::NoError == reply->error());
  if (! ok)
    error = reply->errorString();
  reply->deleteLater();
  return ok;
}

ReflectorDirectoryDialog::ReflectorDirectoryDialog(Config *config, QWidget *parent)
  : QDialog(parent), _config(config), _list(), _network(new QNetworkAccessManager(this))
{
  setWindowTitle(tr("M17 Reflectors"));
  resize(760, 560);

  auto layout = new QVBoxLayout(this);
  layout->setContentsMargins(20, 18, 20, 16);
  layout->setSpacing(12);

  auto title = new QLabel(tr("Add M17 Reflectors")); title->setObjectName("pageTitle");
  auto info = new QLabel(tr("Pick a reflector and its module, then double-click or press Add. The "
                            "radio offers every entry as destination (F1 held + channel knob), "
                            "transmitting to it links your hotspot or repeater."));
  info->setObjectName("pageSubtitle"); info->setWordWrap(true);
  layout->addWidget(title);
  layout->addWidget(info);

  auto top = new QHBoxLayout();
  _search = new QLineEdit();
  _search->setPlaceholderText(tr("Search designator, name or country..."));
  _search->addAction(qrtxIcon("search", QColor("#8a96a3")), QLineEdit::LeadingPosition);
  _search->setClearButtonEnabled(true);
  _update = new QPushButton(qrtxIcon("read", QColor("#3c4853")), tr("Update List"));
  top->addWidget(_search, 1);
  top->addWidget(_update);
  layout->addLayout(top);

  _table = new QTableWidget(0, 4);
  _table->setHorizontalHeaderLabels({tr("Reflector"), tr("Name"), tr("Country"), tr("Modules")});
  _table->verticalHeader()->hide();
  _table->setSelectionBehavior(QAbstractItemView::SelectRows);
  _table->setSelectionMode(QAbstractItemView::ExtendedSelection);
  _table->setEditTriggers(QAbstractItemView::NoEditTriggers);
  _table->setAlternatingRowColors(true);
  _table->setShowGrid(false);
  _table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
  _table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
  _table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
  _table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
  _table->setSortingEnabled(true);
  layout->addWidget(_table, 1);

  auto status = new QHBoxLayout();
  _status = new QLabel(); _status->setObjectName("cardHint");
  _count = new QLabel(); _count->setObjectName("cardHint");
  status->addWidget(_status, 1);
  status->addWidget(_count);
  layout->addLayout(status);

  // Add the selection with a module
  auto addRow = new QHBoxLayout();
  addRow->addWidget(new QLabel(tr("Module")));
  _module = new QComboBox();
  _module->setMinimumWidth(80);
  addRow->addWidget(_module);
  addRow->addStretch(1);
  // Manual entry, e.g. for a reflector that is not listed (yet).
  addRow->addWidget(new QLabel(tr("Or enter  M17-")));
  _manual = new QLineEdit();
  _manual->setMaxLength(3);
  _manual->setFixedWidth(64);
  _manual->setPlaceholderText("DEU");
  _manual->setValidator(new QRegularExpressionValidator(QRegularExpression("[A-Za-z0-9]{0,3}"), _manual));
  _manualModule = new QComboBox();
  for (char c='A'; c<='Z'; c++)
    _manualModule->addItem(QString(QChar(c)));
  auto addManual = new QPushButton(tr("Add"));
  addRow->addWidget(_manual);
  addRow->addWidget(_manualModule);
  addRow->addWidget(addManual);
  layout->addLayout(addRow);

  auto buttons = new QHBoxLayout();
  buttons->addStretch(1);
  auto close = new QPushButton(tr("Close"));
  _add = new QPushButton(qrtxIcon("plus", Qt::white), tr("Add Selected"));
  _add->setObjectName("primary");
  buttons->addWidget(close);
  buttons->addWidget(_add);
  layout->addLayout(buttons);

  connect(_search, &QLineEdit::textChanged, this, &ReflectorDirectoryDialog::filter);
  connect(_update, &QPushButton::clicked, this, &ReflectorDirectoryDialog::update);
  connect(_table, &QTableWidget::itemSelectionChanged, this, &ReflectorDirectoryDialog::onSelectionChanged);
  connect(_table, &QTableWidget::itemDoubleClicked, this, &ReflectorDirectoryDialog::addSelected);
  connect(_add, &QPushButton::clicked, this, &ReflectorDirectoryDialog::addSelected);
  connect(addManual, &QPushButton::clicked, this, &ReflectorDirectoryDialog::addManual);
  connect(_manual, &QLineEdit::returnPressed, this, &ReflectorDirectoryDialog::addManual);
  connect(_manual, &QLineEdit::textEdited, _manual, [this](const QString &t) {
    int pos = _manual->cursorPosition(); _manual->setText(t.toUpper()); _manual->setCursorPosition(pos);
  });
  connect(close, &QPushButton::clicked, this, &QDialog::accept);

  _list.load();
  fillTable();
  onSelectionChanged();
  showStatus();
  _search->setFocus();
  // Keep the list current: update it automatically once a week.
  if (_list.isOutdated())
    QTimer::singleShot(200, this, [this]() { download(false); });
}

void
ReflectorDirectoryDialog::showStatus() {
  if (_list.isEmpty()) {
    _status->setText(tr("No reflector list yet. Press Update List (needs internet), or enter a "
                        "reflector below."));
    return;
  }
  _status->setText(tr("%1 reflectors from %2, updated %3.")
                   .arg(_list.reflectors().size()).arg(_list.source())
                   .arg(QLocale().toString(_list.updated().toLocalTime(), QLocale::ShortFormat)));
}

void
ReflectorDirectoryDialog::update() {
  download(true);
}

void
ReflectorDirectoryDialog::download(bool interactive) {
  Settings settings;
  QString dvref = settings.value("m17Reflectors/dvrefUrl", DVRefUrl).toString();
  QString hosts = settings.value("m17Reflectors/hostFileUrl", HostFileUrl).toString();
  QByteArray data; QString error1, error2;
  bool ok = fetch(_network, QUrl(dvref), data, error1, true) && _list.parseDVRef(data);
  if (! ok) {
    logInfo() << "DVRef reflector list not available (" << error1 << "), trying " << hosts << ".";
    ok = fetch(_network, QUrl(hosts), data, error2, false) && _list.parseHostFile(data);
  }
  if ((! ok) && (! interactive)) {
    _status->setText(tr("The reflector list could not be updated (offline?). %1").arg(_status->text()));
    return;
  }
  if (! ok) {
    QMessageBox::warning(this, tr("Cannot Update the List"),
                         tr("The reflector list could not be downloaded.\n\nDVRef: %1\nM17Hosts.txt: %2")
                         .arg(error1.isEmpty() ? tr("unexpected answer") : error1)
                         .arg(error2.isEmpty() ? tr("unexpected answer") : error2));
    return;
  }
  _list.save();
  fillTable();
  showStatus();
}

void
ReflectorDirectoryDialog::fillTable() {
  _table->setSortingEnabled(false);
  _table->setRowCount(0);
  foreach (M17Reflector r, _list.reflectors()) {
    int row = _table->rowCount();
    _table->insertRow(row);
    auto d = new QTableWidgetItem("M17-" + r.designator);
    QFont f = d->font(); f.setBold(true); d->setFont(f);
    d->setData(Qt::UserRole, r.designator);
    d->setData(Qt::UserRole+1, r.modules);
    _table->setItem(row, 0, d);
    _table->setItem(row, 1, new QTableWidgetItem(r.name));
    _table->setItem(row, 2, new QTableWidgetItem(r.country));
    _table->setItem(row, 3, new QTableWidgetItem(r.modules.join(" ")));
  }
  _table->setSortingEnabled(true);
  _table->sortItems(0);
  filter();
}

void
ReflectorDirectoryDialog::filter() {
  QString q = _search->text().trimmed();
  int shown = 0;
  for (int row=0; row<_table->rowCount(); row++) {
    bool match = q.isEmpty();
    for (int col=0; (! match) && (col<3); col++)
      match = _table->item(row, col)->text().contains(q, Qt::CaseInsensitive);
    _table->setRowHidden(row, ! match);
    if (match) shown++;
  }
  _count->setText(q.isEmpty() ? QString() : tr("%1 shown").arg(shown));
}

void
ReflectorDirectoryDialog::onSelectionChanged() {
  // Modules offered: those of the selected reflector, A to Z if unknown or several selected.
  QStringList modules;
  QList<QTableWidgetItem *> sel = _table->selectedItems();
  QSet<int> rows;
  foreach (QTableWidgetItem *item, sel)
    rows.insert(item->row());
  if (1 == rows.size())
    modules = _table->item(*rows.begin(), 0)->data(Qt::UserRole+1).toStringList();
  if (modules.isEmpty())
    for (char c='A'; c<='Z'; c++)
      modules.append(QString(QChar(c)));
  QString current = _module->currentText();
  _module->clear();
  _module->addItems(modules);
  if (modules.contains(current))
    _module->setCurrentText(current);
  _add->setEnabled(! rows.isEmpty());
}

bool
ReflectorDirectoryDialog::add(const QString &designator, const QString &module) {
  QString call = QString("M17-%1 %2").arg(designator, module);
  int m17 = 0;
  for (int i=0; i<_config->contacts()->count(); i++) {
    M17Contact *c = _config->contacts()->contact(i)->as<M17Contact>();
    if (! c)
      continue;
    m17++;
    if (call == c->call()) {
      _status->setText(tr("%1 is already in the list.").arg(call));
      return false;
    }
  }
  if (m17 >= 64) {
    QMessageBox::information(this, tr("List Full"),
                             tr("The radio offers up to 64 M17 destinations, the list is full."));
    return false;
  }
  _config->contacts()->add(new M17Contact(call, false, call));
  _status->setText(tr("Added %1.").arg(call));
  return true;
}

void
ReflectorDirectoryDialog::addSelected() {
  QSet<int> rows;
  foreach (QTableWidgetItem *item, _table->selectedItems())
    rows.insert(item->row());
  QList<int> sorted = rows.values();
  std::sort(sorted.begin(), sorted.end());
  QStringList added;
  foreach (int row, sorted) {
    QString d = _table->item(row, 0)->data(Qt::UserRole).toString();
    if (add(d, _module->currentText()))
      added.append(QString("M17-%1 %2").arg(d, _module->currentText()));
  }
  if (added.size() > 1)
    _status->setText(tr("Added %1.").arg(added.join(", ")));
}

void
ReflectorDirectoryDialog::addManual() {
  QString d = _manual->text().trimmed().toUpper();
  if (3 != d.size()) {
    _status->setText(tr("A reflector has three letters or digits, e.g. DEU."));
    return;
  }
  if (add(d, _manualModule->currentText()))
    _manual->clear();
}
