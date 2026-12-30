/** @defgroup ortxflash OpenRTX flash transfer
 * Flash backup/restore of radios running the OpenRTX firmware.
 * @ingroup ortx */
#ifndef OPENRTX_XMODEM_HH
#define OPENRTX_XMODEM_HH

#include <QSerialPort>
#include <QMap>
#include <QList>
#include <QPair>
#include <functional>
#include "batterycheck.hh"
#include "radiostatus.hh"
#include "openrtx_sms.hh"
#include "errorstack.hh"
#include "usbdevice.hh"

/** Implements the flash transfer of the OpenRTX "Backup & Restore" menu over the USB serial port
 * (XMODEM, 1k blocks, CRC16).
 *
 * @li Read (radio menu "Backup"): The radio sends its external flash from address 0. Once the
 *     requested amount of data has been received, the transfer is cancelled (CAN).
 * @li Write (radio menu "Restore"): The first block is a segment header ("ORTXSEG1", number of
 *     segments, start address and length of each segment), followed by the data of all segments.
 *     Only these regions of the flash are erased and written.
 *
 * Both transfers are started by a command line over the serial port ("ORTX-READ",
 * "ORTX-WRITE"). Firmware without these commands ignores them, then the transfer waits for the
 * user to start it in the radio menu.
 *
 * @ingroup ortxflash */
class OpenRTXXModemInterface: public QSerialPort
{
  Q_OBJECT

public:
  /** A flash segment to write: start address and data. */
  typedef QPair<uint32_t, QByteArray> Segment;
  /** Progress callback, receives the progress in percent. */
  typedef std::function<void(int)> Progress;

public:
  /** Time in ms to wait for a port that another program uses at the moment. */
  static constexpr int BusyTimeout = 3000;

  /** Opens the serial port of the given device. If another program uses the port (e.g. a second
   * qRTX asking the radio who it is), tries again for up to @c busyTimeout ms. */
  OpenRTXXModemInterface(const USBDeviceDescriptor &descriptor,
                         const ErrorStack &err=ErrorStack(), QObject *parent=nullptr,
                         int busyTimeout=BusyTimeout);
  /** Opens the serial port with the given name (e.g., "/dev/ttyACM0"). */
  OpenRTXXModemInterface(const QString &portName,
                         const ErrorStack &err=ErrorStack(), QObject *parent=nullptr,
                         int busyTimeout=BusyTimeout);

  /** Returns the USB device info of the radio. */
  static USBDeviceInfo interfaceInfo();
  /** Finds the serial ports with the radio's USB ID (0483:5740). Other STM32 devices (for example
   * a tinySA) use the same ID, so ports that answered as OpenRTX before come first, ports that
   * did not answer come last. */
  static QList<USBDeviceDescriptor> detect(bool saveOnly=true);
  /** Asks every port found by detect() who it is and returns the first one that answers as
   * OpenRTX in @c port and @c ident. Returns false if no port answers; then @c port is the
   * first port found (if any) and @c ident is empty. Blocks up to @c timeout ms per port, plus
   * @c busyTimeout ms if another program uses it. */
  static bool findRadio(USBDeviceDescriptor &port, QString &ident, int timeout=500,
                        int busyTimeout=BusyTimeout);

  /** Longest reply line kept by readLine(); longer lines are cut. The "ORTX-STAT" line has about
   * 250 characters and grows with new keys. */
  static constexpr int MaxLineLength = 1024;

  /** Size of the SPI flash security register block (calibration + hardware info) sent by
   * "ORTX-READ-FULL". */
  static constexpr qint64 SecRegBlockSize = 1024;
  /** Bytes of that block holding the three 256 byte security registers. */
  static constexpr qint64 SecRegSize = 768;

  /** Sets a function polled while the radio sends data (reads and backups). Once it returns
   * @c true the transfer is ended the same way as a partial read and the read fails. Writing to
   * the radio never polls it: a write cannot be cancelled. */
  void setReadCancelled(const std::function<bool()> &cancelled);

  /** Receives the first @c size bytes of the flash. Waits up to @c startTimeout ms for the user to
   * start the backup on the radio. If @c secRegs is given and the firmware supports it ("FULL" in
   * the identification), the security registers (calibration data, hardware info) are read as well
   * and stored there; otherwise @c secRegs is left empty. */
  bool readFlash(QByteArray &image, qint64 size, const Progress &progress=nullptr,
                 int startTimeout=120000, const ErrorStack &err=ErrorStack(),
                 QByteArray *secRegs=nullptr);

  /** Size of the header block in front of a firmware backup ("ORTXFW01"). */
  static constexpr qint64 FirmwareHeaderSize = 1024;
  /** Largest MCU flash a firmware backup can hold (STM32F405: 1 MB). */
  static constexpr qint64 FirmwareMaxSize = 1024*1024;

  /** Reads the MCU flash (bootloader and firmware) of a radio running OpenRTX with the "FW"
   * capability ("ORTX-READ-FW"). Read only. Returns the flash content in @c image, its start
   * address in @c address and the identification string of the firmware in @c ident. */
  bool readFirmware(QByteArray &image, uint32_t &address, QString &ident,
                    const Progress &progress=nullptr, const ErrorStack &err=ErrorStack());

  /** Writes the given segments to the flash. Start addresses and sizes must be multiples of 4kB.
   * Waits up to @c startTimeout ms for the user to start the restore on the radio. */
  /** Reads @c len bytes of the flash from @c address ("ORTX-READ-RANGE", capability "RANGE").
   * Read only; the radio restarts afterwards, like after every transfer. */
  bool readRange(QByteArray &data, uint32_t address, uint32_t len,
                 const Progress &progress=nullptr, const ErrorStack &err=ErrorStack());

  bool writeFlash(const QList<Segment> &segments, const Progress &progress=nullptr,
                  int startTimeout=120000, const ErrorStack &err=ErrorStack());

  /** Asks the radio for its identification ("ORTX?"). Returns the reply line, e.g.
   * "OpenRTX MD-UV3x0 <version> ORTXSEG1", or an empty string if the radio does not answer within
   * @c timeout ms (older firmware). */
  QString identify(int timeout=500);

  /** Reads the radio settings ("ORTX-GET", capability "SET") as key/value pairs. */
  bool readSettings(QMap<QString, QString> &settings, const ErrorStack &err=ErrorStack());
  /** Reads the default values of the settings ("ORTX-DEFAULTS", capability "DEF"). They depend on
   * the firmware and the radio. For "m17_mic_db" this is the gain in dB the value 0 stands for.
   * Older firmware does not report them: returns true and leaves @c defaults empty. */
  bool readDefaults(QMap<QString, QString> &defaults, const ErrorStack &err=ErrorStack());
  /** Reads what the settings are ("ORTX-SETTINGS", capability "TABLE"): "kind,scope,min,max,label" for
   * each key, kind is int, bool or text, scope the mode it matters in (all, fm or m17). Older firmware
   * does not report them: returns true and leaves @c descriptions empty. */
  bool readDescriptions(QMap<QString, QString> &descriptions, const ErrorStack &err=ErrorStack());
  /** Changes one radio setting ("ORTX-SET key=value", capability "SET"). */
  bool writeSetting(const QString &key, const QString &value, const ErrorStack &err=ErrorStack());

  /** OpenRTX platforms (second word of the identification) qRTX works with: "MD-UV3x0"
   * (MD-UV380/390, RT3S), "MD-3x0" (MD-380/390, RT3) and "DM-1701" (Baofeng DM-1701, same flash map, untested). */
  static bool isSupportedPlatform(const QString &platform);
  /** Supported platforms that qRTX was never tested with on a real radio (DM-1701, MD-3x0). They
   * can be used, so that somebody can test them: qRTX says so and saves the flash before each
   * write. */
  static bool isUntestedPlatform(const QString &platform);
  /** Name of a platform for the user, e.g. "MD-UV380/390, RT3S" or "DM-1701 (untested)". */
  static QString platformDisplayName(const QString &platform);
  /** Platform in an identification line, empty if none. */
  static QString platformOf(const QString &ident);

  /** Result of checking the identification of a radio. */
  enum class Compatibility {
    Supported,         ///< OpenRTX on a supported radio with all capabilities qRTX needs.
    NoAnswer,          ///< No identification (vendor firmware, old OpenRTX or another device).
    OtherDevice,       ///< Answers, but is not OpenRTX on a supported radio.
    FirmwareTooOld     ///< OpenRTX on a supported radio, but without the protected write areas.
  };
  /** Checks an identification line ("ORTX?" reply). qRTX only talks to OpenRTX on the MD-UV3x0
   * family (MD-UV380/390, RT3S), the MD-3x0 (MD-380/390, RT3) or the DM-1701 whose firmware protects everything outside the
   * codeplug areas ("ORTXSEG1" with "WL"). */
  static Compatibility compatibility(const QString &ident);
  /** A text for the user explaining @c c. */
  static QString compatibilityText(Compatibility c, const QString &ident);
  /** Asks the radio for its identification and checks it. Every command that changes the radio
   * calls this first; on any other device it fails and nothing is sent. The result is kept for
   * this connection. */
  bool verifyRadio(const ErrorStack &err=ErrorStack());
  /** The identification line verifyRadio() accepted on this connection, empty before that.
   * Capabilities are taken from this one answer, so a later, lost reply cannot change what is
   * done with the radio. */
  const QString &ident() const;
  /** True if the verified radio lists the capability @c cap (e.g. "RTXC", "FULL", "FW"). */
  bool hasCapability(const QString &cap) const;
  /** Reads the battery state ("ORTX-BATT", capability "BATT"). Firmware without it gives an unknown
   * reading and @c true; @c false only if the radio cannot be verified or does not answer. */
  bool readBattery(BatteryCheck::Reading &reading, const ErrorStack &err=ErrorStack());
  /** Reads the live values of the radio ("ORTX-STAT", capability "STAT"), also while it transmits.
   * Fails if the radio cannot be verified, lacks the capability or does not answer. The radio
   * waits for each reply to be read, so poll at most 1-2 times per second. */
  bool readStatus(RadioStatus::Values &values, const ErrorStack &err=ErrorStack());

  /** Sends one "ORTX-SMS <arg>" command (capability "SMS", see @c OpenRTXSms) and returns the
   * reply line ("OK ..." or "ERR ...") in @c reply. Fails on a transfer error, if the radio does
   * not answer within @c timeout ms or lacks the capability; an "ERR" reply is no failure. */
  bool smsCommand(const QString &arg, QByteArray &reply, const ErrorStack &err=ErrorStack(),
                  int timeout=1000);
  /** Like @c smsCommand() for read-only commands, asks again (up to 3 times) on "ERR BUSY" and
   * fails with the explanation on any other "ERR" reply. */
  bool smsQuery(const QString &arg, QByteArray &reply, const ErrorStack &err=ErrorStack());
  /** Hands an M17 SMS to the radio, which sends it on its current channel: "clear", the text in
   * parts ("add"), then "send <dest>". @c utf8 comes from @c OpenRTXSms::normalizeText(), @c dest
   * is "all" or a callsign. @c accepted is set once the radio confirmed "send" (then the message
   * is queued on the radio even if a later step fails). */
  bool sendSms(const QString &dest, const QByteArray &utf8, bool &accepted,
               const ErrorStack &err=ErrorStack());
  /** Reads the state of the last message handed to the radio ("ORTX-SMS state"). */
  bool readSmsState(OpenRTXSms::State &state, const ErrorStack &err=ErrorStack());
  /** Lists the messages on the radio, newest first ("ORTX-SMS list"). Only in M17 mode. */
  bool readSmsList(int &count, int &unread, QList<quint32> &seqs,
                   const ErrorStack &err=ErrorStack());
  /** Reads the header of message @c seq ("ORTX-SMS info"). */
  bool readSmsInfo(quint32 seq, OpenRTXSms::Info &info, const ErrorStack &err=ErrorStack());
  /** Reads the text of @c info ("ORTX-SMS read" in parts) into @c info.text. */
  bool readSmsText(OpenRTXSms::Info &info, const ErrorStack &err=ErrorStack());
  /** Deletes message @c seq from the list of the radio ("ORTX-SMS delete", capability "SMSDEL").
   * One that is gone already counts as deleted. The numbers start anew when the radio loads its
   * list, check with @c readSmsInfo() that it is still the message meant. */
  bool deleteSms(quint32 seq, const ErrorStack &err=ErrorStack());

  /** Asks the radio to switch to the TYT bootloader (firmware update mode, capability "BOOT",
   * command "ORTX-BOOTLOADER"). The radio asks the user on its display first; this waits up to
   * 40 s for the answer. On success the radio erases the first sector of its firmware and
   * restarts in bootloader mode (USB DFU), the serial port goes away. @c cancelled is polled
   * while waiting. Blocks, call it from a worker thread. */
  bool requestBootloader(const std::function<bool()> &cancelled=nullptr,
                         const ErrorStack &err=ErrorStack());
  /** Waits up to @c timeout ms for a supported radio on USB, e.g. after it restarted at the end
   * of a transfer. Every port found is asked. @c cancelled is polled between attempts. Blocks,
   * call it from a worker thread. */
  static bool waitForRadio(USBDeviceDescriptor &port, QString &ident, int timeout=45000,
                           const std::function<bool()> &cancelled=nullptr);
  /** Like @c waitForRadio(), but returns the open and verified connection, or @c nullptr. Use this
   * to go on with a radio that restarted: closing the port and opening it again would leave a gap
   * in which another program can take it. The caller owns the result, it lives in the calling
   * thread. On failure @c err holds the reason if the port could not be opened. @c port, if given,
   * receives the port of the radio. */
  static OpenRTXXModemInterface *connectRadio(int timeout=45000,
                                              const std::function<bool()> &cancelled=nullptr,
                                              const ErrorStack &err=ErrorStack(),
                                              USBDeviceDescriptor *port=nullptr);
  /** True if @c len bytes at @c address lie completely inside the flash areas qRTX may write
   * (TyT/OpenRTX codeplug areas, the former DMR database area and the device memory, never
   * settings or calibration). Mirrors the whitelist of the firmware. */
  static bool isWritableArea(uint32_t address, uint32_t len);
  /** True while a @c Transfer runs, any connection to a radio is open or was closed within the last
   * @c ms milliseconds (a job may be about to reopen it). Used to keep status polls off the
   * port. */
  static bool recentlyBusy(int ms=10000);

  /** Held by a worker thread that polls the radio while the user may start something else.
   *
   * Any connection opened by another thread waits until the poll has ended, and @c giveWay tells
   * the poll to end soon. So a poll never makes Read, Write or a dialog fail with a busy port. */
  class BackgroundAccess
  {
  public:
    BackgroundAccess();
    ~BackgroundAccess();
    BackgroundAccess(const BackgroundAccess &) = delete;
    BackgroundAccess &operator=(const BackgroundAccess &) = delete;
    /** True if the radio is in use or wanted elsewhere. @c own: connections the poll has open. */
    bool giveWay(int own) const;
  };

  /** Held during a read or write of the codeplug, which restarts the radio several times. Status
   * and message polls of this program stay off the port, also while the radio is away. */
  class Transfer
  {
  public:
    Transfer();
    ~Transfer();
    Transfer(const Transfer &) = delete;
    Transfer &operator=(const Transfer &) = delete;
  };

  /** Closes the port. */
  void close() override;
  ~OpenRTXXModemInterface();

  /** Computes the XMODEM CRC16 (CCITT, init 0). */
  static uint16_t crc16(const char *data, qint64 len);

protected:
  /** Opens the given port, waits up to @c busyTimeout ms while another program uses it. */
  bool openPort(const QString &portName, const ErrorStack &err, int busyTimeout);
  /** True if the last attempt to open the port failed because another program uses it, not
   * because the user has no access to it. */
  bool portInUse() const;
  /** Reads exactly @c len bytes, waiting at most @c timeout ms for each chunk. */
  bool readExact(char *data, qint64 len, int timeout, const ErrorStack &err);
  /** Reads a single byte, returns -1 on timeout. */
  int readByte(int timeout);
  /** Writes all data and waits until it is sent. */
  bool writeAll(const QByteArray &data, const ErrorStack &err);
  /** Sends a transfer command and waits for the reply. Returns 1 if the radio started the
   * transfer, 0 if there was no answer (older firmware, start it in the menu) and -1 if the radio
   * refused it (e.g., while transmitting). */
  int requestTransfer(const QByteArray &command, const ErrorStack &err);
  /** Reads a line terminated by LF within @c timeout ms, without CR/LF. Returns false on timeout. */
  bool readLine(QByteArray &line, int timeout);
  /** Receives an XMODEM transfer into @c image. Stops after @c size bytes (cancelling the
   * rest), or at the end of the transfer. With @c exact, a shorter transfer is an error. */
  bool receive(QByteArray &image, qint64 size, bool exact, const Progress &progress,
               int startTimeout, const ErrorStack &err);
  /** Ends a running receive() if the user cancelled it. Call it only when the radio waits for
   * an answer. */
  bool abortReceive(const ErrorStack &err);
  /** Discards all pending input. */
  void drain(int timeout);

protected:
  /** Polled by receive(), see setReadCancelled(). */
  std::function<bool()> _readCancelled;
  /** Set once verifyRadio() succeeded on this connection. */
  bool _verified = false;
  /** Sends @c command and reads "key=value" lines up to "END". Returns false on a timeout. */
  bool readKeyValues(const QByteArray &command, QMap<QString, QString> &values, const ErrorStack &err);
  /** The identification accepted by verifyRadio(). */
  QString _ident;
  /** True while this instance counts as an open connection. */
  bool _counted = false;
};

#endif // OPENRTX_XMODEM_HH
