#ifndef REFLECTORDIRECTORY_HH
#define REFLECTORDIRECTORY_HH

#include <QDialog>
#include <QDateTime>
#include <QList>
#include <QStringList>

class Config;
class QLineEdit;
class QTableWidget;
class QComboBox;
class QLabel;
class QPushButton;
class QNetworkAccessManager;

/** One M17 reflector of the public directory. */
struct M17Reflector {
  QString designator;   ///< Three letters/digits, without "M17-".
  QString name;         ///< Name or description.
  QString country;      ///< Two-letter country code, may be empty.
  QStringList modules;  ///< Module letters, empty if unknown.
};

/** The list of public M17 reflectors. Downloaded from DVRef (dvref.com, the directory mrefd
 * reflectors register with); if that fails, from the M17Hosts.txt file the M17 project
 * generates from it for hotspots. Kept in the application data folder. */
class M17ReflectorList
{
public:
  M17ReflectorList();

  bool load();
  bool save() const;
  bool isEmpty() const;
  /** True if the list is older than a week (or missing). */
  bool isOutdated() const;
  const QList<M17Reflector> &reflectors() const;
  QDateTime updated() const;
  QString source() const;

  /** Parses an answer of the DVRef API (v2, mrefd/reflectors). */
  bool parseDVRef(const QByteArray &data);
  /** Parses an M17Hosts.txt file ("# M17-XXX Name, CC url" above "M17-XXX address port"). */
  bool parseHostFile(const QByteArray &data);

  static QString fileName();
  /** Default URL of the DVRef reflector directory. */
  static QString defaultDVRefUrl();
  /** Default URL of the M17Hosts.txt fallback. */
  static QString defaultHostFileUrl();

protected:
  void finish(const QString &source);

protected:
  QList<M17Reflector> _reflectors;
  QDateTime _updated;
  QString _source;
};


/** Shows the public M17 reflectors and adds the chosen ones (with module) to the codeplug as
 * M17 contacts "M17-XXX M", the destination the radio sends to link a hotspot or repeater. */
class ReflectorDirectoryDialog: public QDialog
{
  Q_OBJECT

public:
  ReflectorDirectoryDialog(Config *config, QWidget *parent=nullptr);

public slots:
  void update();

protected slots:
  void filter();
  void onSelectionChanged();
  void addSelected();
  void addManual();

protected:
  void download(bool interactive);
  void fillTable();
  bool add(const QString &designator, const QString &module);
  void showStatus();

protected:
  Config *_config;
  M17ReflectorList _list;
  QNetworkAccessManager *_network;
  QLineEdit *_search, *_manual;
  QTableWidget *_table;
  QComboBox *_module, *_manualModule;
  QLabel *_status, *_count;
  QPushButton *_update, *_add;
};

#endif // REFLECTORDIRECTORY_HH
