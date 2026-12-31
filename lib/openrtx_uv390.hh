#ifndef OPENRTX_UV390_HH
#define OPENRTX_UV390_HH

#include "radio.hh"
#include "openrtx_uv390_codeplug.hh"
#include "openrtx_xmodem.hh"

/** Implements a TyT MD-UV390/MD-UV380 or Retevis RT3S running the OpenRTX firmware. The Baofeng
 * DM-1701 (OpenRTX platform "DM-1701") has the same flash map, codeplug layout and calibration
 * location and is handled by this class too; it is untested on a real radio.
 *
 * The codeplug is read and written using the "Backup & Restore" menu of the radio. Reading
 * transfers the start of the external flash (up to the end of the codeplug), writing only the
 * codeplug regions. Each read is saved as a backup file (see @c backupDirectory()).
 *
 * @ingroup ortx */
class OpenRTXUV390: public Radio
{
  Q_OBJECT

public:
  /** Size of the flash region read, covers the complete codeplug. */
  static constexpr qint64 ReadSize = 0x1a0000;
  /** Size of the complete external flash, read by a full device backup. */
  static constexpr qint64 FlashSize = 0x1000000;

  /** Device settings as sent by the radio, see @c OpenRTXXModemInterface::readSettings(),
   * @c readDefaults() and @c readDescriptions(). */
  struct DeviceSettings {
    QMap<QString, QString> values, defaults, descriptions;
    /** Why the settings could not be read, empty if they were or if the firmware has none. */
    QString error;
  };

public:
  /** Takes ownership of the interface. */
  explicit OpenRTXUV390(OpenRTXXModemInterface *device=nullptr, QObject *parent=nullptr);
  virtual ~OpenRTXUV390();

  const QString &name() const override;
  const RadioLimits &limits() const override;
  const Codeplug &codeplug() const override;
  Codeplug &codeplug() override;

  /** Sets the OpenRTX platform the radio reported ("MD-UV3x0", "MD-3x0", "DM-1701"); changes
   * the name and the folder of the working copies. */
  void setPlatform(const QString &platform);

  /** Returns the default radio information. */
  static RadioInfo defaultRadioInfo();
  /** Directory where the backups are stored (flash and calibration of each read, full device
   * backups, channels saved on the radio before they were replaced). Set by the user in the
   * preferences (setting "backup/directory"), else @c defaultBackupDirectory(). */
  static QString backupDirectory();
  /** Default backup directory: "qRTX/Backups" in the user's documents folder. */
  static QString defaultBackupDirectory();
  /** Folder of the backups of earlier versions, in the application data folder. Still holds the
   * working copies qRTX compares with (latest read, device memory), never shown to the user as
   * backup folder and never moved or cleaned by qRTX. */
  static QString legacyBackupDirectory();
  /** Settings key of the backup directory. */
  static const char *backupDirectoryKey();

  /** If enabled, the next download reads the complete flash (16 MB) and, if the firmware supports
   * it, the calibration and hardware info registers, and saves them as a full device backup
   * ("device-<date>.ortxdev", see @c saveDeviceBackup()). The codeplug is decoded as usual. */
  Q_INVOKABLE void setFullBackup(bool enable);
  /** Writes a full device backup file: a 64 byte header ("ORTXDEV1", format version, size of the
   * register block, size of the flash image, all uint32 little endian), the security registers
   * (may be empty), then the flash image. Returns the file name or an empty string on error. */
  static QString saveDeviceBackup(const QByteArray &secRegs, const QByteArray &flash);

  /** The device settings read along with the codeplug by the last download. No values if the
   * firmware cannot send them, if that failed, or after a full device backup. */
  const DeviceSettings &deviceSettings() const;

  bool canCancelDownload() const override;

public slots:
  bool startDownload(const TransferFlags &flags, const ErrorStack &err=ErrorStack()) override;
  bool startUpload(Config *config, const Codeplug::Flags &flags = Codeplug::Flags(),
                   const ErrorStack &err=ErrorStack()) override;
  bool startUploadCallsignDB(UserDatabase *db, const CallsignDB::Flags &selection=CallsignDB::Flags(),
                             const ErrorStack &err=ErrorStack()) override;
  bool startUploadSatelliteConfig(SatelliteDatabase *db, const TransferFlags &flags,
                                  const ErrorStack &err) override;

protected:
  void run() override;
  /** Closes the connection, if there is one. */
  void closeDevice();
  /** Reads the device settings. A failure does not stop the download of the codeplug. */
  void readDeviceSettings();
  /** Reads the flash, saves a backup and decodes the codeplug. */
  bool download();
  /** Saves the codeplug part of the flash and the calibration in the backup folder and as working
   * copy. Returns @c true if the flash part was saved. */
  bool saveFlashBackup(const QByteArray &image, const QByteArray &secRegs);
  /** Folder of the working copies (last read codeplug, last known device memory) of this kind of
   * radio. */
  QString workDirectory() const;
  /** Encodes and writes the codeplug. */
  bool upload();
  /** Waits for the radio to restart after a write, reads the written areas back and compares
   * them. */
  bool verifyUpload(const QList<OpenRTXXModemInterface::Segment> &segments);
  /** Loads the codeplug regions from the latest backup, if there is one. */
  bool loadLatestBackup();
  /** Closes the connection, waits for the radio to come back after its restart at the end of a
   * transfer and connects again. */
  bool reconnect(const QString &status, const ErrorStack &err);
  /** Reads the device memory (channels saved on the radio) with a range read and keeps a copy
   * of it as "devmem-latest.bin" in the backup directory. */
  bool readDeviceMemory(QByteArray &area, QByteArray &templates, const ErrorStack &err);
  /** Before the device memory is replaced: fails if the radio holds saved channels that were
   * not read before (saved on the radio after the last read), so they are not lost unseen. */
  /** Reads the device memory from the radio before writing it. Refuses if it changed since the
   * last read. Keeps a dated copy of what was on the radio. @c same is set if the radio already
   * holds @c newArea (nothing to write). */
  bool checkDeviceMemoryUnchanged(const QByteArray &newArea, bool &same);
  /** Keeps a copy of the device memory as last read or written ("devmem-latest.bin"). */
  void saveDeviceMemorySnapshot(const QByteArray &area);

protected:
  QString _name;
  /** OpenRTX platform of the radio, empty if not set. */
  QString _platform;
  OpenRTXXModemInterface *_dev;
  OpenRTXUV390Codeplug _codeplug;
  Codeplug::Flags _codeplugFlags;
  Config *_config;
  bool _fullBackup;
  DeviceSettings _deviceSettings;
  static RadioLimits *_limits;
};

#endif // OPENRTX_UV390_HH
