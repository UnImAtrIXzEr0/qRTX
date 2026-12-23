/** @defgroup dsc Supported devices
 * This module collects all classes are device specific.
 *
 * That is, implementing device specific configurations, aka codeplugs as well as the specific
 * communication with these radios.
 */

#ifndef RADIO_HH
#define RADIO_HH

#include <atomic>
#include <QThread>
#include <QMutex>
#include "radioinfo.hh"
#include "radiointerface.hh"
#include "codeplug.hh"
#include "userdatabase.hh"
#include "callsigndb.hh"
#include "errorstack.hh"
#include "config.hh"

class RadioLimits;


/** Base class for all Radio objects.
 *
 * The radio objects represents a connected radio. This class controlles the communication
 * with the device as well as the conversion between device specific code-plugs and generic
 * configurations.
 *
 * @ingroup rif
 */
class Radio : public QThread
{
	Q_OBJECT

public:
  /** Possible states of the radio object. */
	typedef enum {
    StatusIdle,             ///< Idle, nothing to do.
    StatusDownload,         ///< Downloading codeplug.
    StatusUpload,           ///< Uploading codeplug.
    StatusUploadCallsigns,  ///< Uploading codeplug.
    StatusUploadSatellites, ///< Uploading satellite config.
    StatusError             ///< An error occurred.
  } Status;

public:
  /** Default constructor. */
	explicit Radio(QObject *parent = nullptr);

  virtual ~Radio();

  /** Returns the name of the radio (e.g., device identifier). */
	virtual const QString &name() const = 0;

  /** Returns the limits for this radio.
   *
   * Call @c RadioLimits::verifyConfig to verify a codeplug with respect to a radio.
   *
   * @since Version 0.10.2 */
  virtual const RadioLimits &limits() const = 0;

  /** Returns the codeplug instance. */
  virtual const Codeplug &codeplug() const = 0;
  /** Returns the codeplug instance. */
  virtual Codeplug &codeplug() = 0;

  /** Returns the call-sign DB instance. */
  virtual const CallsignDB *callsignDB() const;
  /** Returns the call-sign DB instance. */
  virtual CallsignDB *callsignDB();

  /** Returns the current status. */
  Status status() const;

  /** Returns the error stack, passed to @c startDownload, @c startUpload or
   * @c startUploadCallsignDB. It contains the error messages from the upload/download process. */
  const ErrorStack &errorStack() const;

public:
  /** Tries to detect the radio connected to the specified interface or constructs the specified
   * radio using the @c RadioInfo passed by @c force. */
  static Radio *detect(const USBDeviceDescriptor &descr, const RadioInfo &force=RadioInfo(),
                       const ErrorStack &err=ErrorStack());

public slots:
  /** Starts the download of the codeplug.
   * Once the download finished, the codeplug can be accessed and decoded using
   * the @c codeplug() method. */
  virtual bool startDownload(const TransferFlags &flags, const ErrorStack &err=ErrorStack()) = 0;

  /** Derives the device-specific codeplug from the generic configuration and uploads that
   * codeplug to the radio. */
  virtual bool startUpload(
      Config *config, const Codeplug::Flags &flags = Codeplug::Flags(),
      const ErrorStack &err=ErrorStack()) = 0;

  /** Assembles the callsign DB from the given one and uploads it to the device. */
  virtual bool startUploadCallsignDB(
      UserDatabase *db, const CallsignDB::Flags &selection=CallsignDB::Flags(),
      const ErrorStack &err=ErrorStack()) = 0;

  /** Assembles the satellite config and writes it to the device. */
  virtual bool startUploadSatelliteConfig(
      SatelliteDatabase *db, const TransferFlags &flags, const ErrorStack &err=ErrorStack()) = 0;

signals:
  /** Gets emitted once the codeplug download has been started. */
	void downloadStarted();
  /** Gets emitted on download progress (e.g., for progress bars). */
	void downloadProgress(int percent);
  /** Gets emitted once the codeplug download has been finished. */
  void downloadFinished(Radio *radio, Codeplug *codeplug);
  /** Gets emitted if there was an error during the codeplug download. */
	void downloadError(Radio *radio);

  /** Gets emitted once the codeplug upload has been started. */
	void uploadStarted();
  /** Gets emitted on upload progress (e.g., for progress bars). */
	void uploadProgress(int percent);
  /** Gets emitted if there was an error during the upload. */
	void uploadError(Radio *radio);
  /** Gets emitted once the codeplug upload has been completed successfully. */
	void uploadComplete(Radio *radio);
  /** Gets emitted when a transfer enters a new step, with a text for the user (e.g. "Writing
   * the codeplug...", "Waiting for the radio to restart..."). */
  void transferStatus(const QString &text);

public:
  /** The last text sent with transferStatus(). A dialog opened after the transfer started
   * (the transfer runs in its own thread) shows it instead of missing the first step. */
  QString lastTransferStatus() const;
  /** Percentage of the last download or upload progress, -1 if none yet. */
  int lastTransferProgress() const;

  /** @c true if a running download can be ended with @c cancelDownload(). Uploads never can. */
  virtual bool canCancelDownload() const;
  /** Asks a running download to stop. It then ends with @c downloadError(). Thread safe. */
  void cancelDownload();
  /** @c true once @c cancelDownload() was called. */
  bool downloadCancelled() const;

protected:
  /** The current state/task. */
  Status _task;
  /** The error stack. */
  ErrorStack _errorStack;

private:
  mutable QMutex _statusLock;
  QString _lastStatus;
  int _lastProgress = -1;
  std::atomic<bool> _downloadCancelled{false};
};

#endif // RADIO_HH
