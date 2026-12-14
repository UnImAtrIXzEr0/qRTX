#ifndef FIRMWARELIBRARY_HH
#define FIRMWARELIBRARY_HH

#include <QObject>
#include <QDateTime>
#include <QList>

/** Keeps firmware images for the MD-UV3x0 in the application data folder ("firmware"), with an
 * index (index.json) holding name, origin, checksum and date of every image.
 *
 * Firmware is stored in the TYT container format, exactly as it is written to the radio.
 * Bootloader dumps are stored raw; they cannot be written by qRTX (the bootloader is never
 * written), they are kept for a repair with a debug adapter. */
class FirmwareLibrary: public QObject
{
  Q_OBJECT

public:
  /** Kind of an entry. */
  enum class Kind {
    Imported,   ///< A firmware file imported by the user (OpenRTX build, vendor firmware).
    Backup,     ///< Read from a radio running OpenRTX.
    Bootloader  ///< Bootloader read from a radio in bootloader mode (not writable).
  };

  /** One image in the library. */
  struct Entry {
    QString file;       ///< File name inside the library folder.
    QString name;       ///< Display name.
    Kind kind;          ///< Kind of image.
    QString origin;     ///< Where it came from (file path, radio identification).
    QString sha256;     ///< SHA-256 of the file, hex.
    qint64 size;        ///< File size in bytes.
    QDateTime added;    ///< When it was added.
    bool lastGood;      ///< Marked as the last firmware known to work.
  };

public:
  /** Opens the library in the application data folder. */
  explicit FirmwareLibrary(QObject *parent=nullptr);

  /** The library folder. */
  QString directory() const;
  /** All entries, newest first. */
  const QList<Entry> &entries() const;
  /** Full path of an entry's file. */
  QString path(const Entry &entry) const;

  /** Adds an image. An identical image (same checksum and kind) is not stored twice; its entry is
   * returned instead. Returns the index of the entry or -1 on error. */
  int add(const QByteArray &data, const QString &name, Kind kind, const QString &origin,
          QString *error=nullptr);
  /** Reads the image of an entry and checks its checksum. */
  bool read(int idx, QByteArray &data, QString *error=nullptr) const;
  /** Removes an entry and its file. */
  bool remove(int idx);
  /** Marks an entry as the last firmware known to work (and clears the mark on all others). */
  void setLastGood(int idx);

  /** Display name of a kind. */
  static QString kindName(Kind kind);

signals:
  /** Emitted when the library changed. */
  void changed();

protected:
  /** Loads the index. */
  void load();
  /** Saves the index. */
  bool save() const;

protected:
  /** The entries, newest first. */
  QList<Entry> _entries;
};

#endif // FIRMWARELIBRARY_HH
