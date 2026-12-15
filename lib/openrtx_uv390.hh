#ifndef OPENRTX_UV390_HH
#define OPENRTX_UV390_HH

#include "radio.hh"
#include "openrtx_uv390_codeplug.hh"
#include "openrtx_xmodem.hh"

/** Implements a TyT MD-UV390/MD-UV380 or Retevis RT3S running the OpenRTX firmware.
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

public:
  /** Takes ownership of the interface. */
  explicit OpenRTXUV390(OpenRTXXModemInterface *device=nullptr, QObject *parent=nullptr);
  virtual ~OpenRTXUV390();

  const QString &name() const override;
  const RadioLimits &limits() const override;
  const Codeplug &codeplug() const override;
  Codeplug &codeplug() override;

  /** Returns the default radio information. */
  static RadioInfo defaultRadioInfo();
  /** Directory, where the flash backups are stored. */
  static QString backupDirectory();

  /** If enabled, the next download reads the complete flash (16 MB) and, if the firmware supports
   * it, the calibration and hardware info registers, and saves them as a full device backup
   * ("device-<date>.ortxdev", see @c saveDeviceBackup()). The codeplug is decoded as usual. */
  Q_INVOKABLE void setFullBackup(bool enable);
  /** Writes a full device backup file: a 64 byte header ("ORTXDEV1", format version, size of the
   * register block, size of the flash image, all uint32 little endian), the security registers
   * (may be empty), then the flash image. Returns the file name or an empty string on error. */
  static QString saveDeviceBackup(const QByteArray &secRegs, const QByteArray &flash);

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
  /** Reads the flash, saves a backup and decodes the codeplug. */
  bool download();
  /** Encodes and writes the codeplug. */
  bool upload();
  /** Waits for the radio to restart after a write, reads the written areas back and compares
   * them. */
  bool verifyUpload(const QList<OpenRTXXModemInterface::Segment> &segments);
  /** Loads the codeplug regions from the latest backup, if there is one. */
  bool loadLatestBackup();

protected:
  QString _name;
  OpenRTXXModemInterface *_dev;
  OpenRTXUV390Codeplug _codeplug;
  Codeplug::Flags _codeplugFlags;
  Config *_config;
  bool _fullBackup;
  static RadioLimits *_limits;
};

#endif // OPENRTX_UV390_HH
