/** @defgroup ortxflash OpenRTX flash transfer
 * Flash backup/restore of radios running the OpenRTX firmware.
 * @ingroup ortx */
#ifndef OPENRTX_XMODEM_HH
#define OPENRTX_XMODEM_HH

#include <QSerialPort>
#include <QList>
#include <QPair>
#include <functional>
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
 * Both transfers wait for the user to start the transfer on the radio.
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
  /** Opens the serial port of the given device. */
  OpenRTXXModemInterface(const USBDeviceDescriptor &descriptor,
                         const ErrorStack &err=ErrorStack(), QObject *parent=nullptr);
  /** Opens the serial port with the given name (e.g., "/dev/ttyACM0"). */
  OpenRTXXModemInterface(const QString &portName,
                         const ErrorStack &err=ErrorStack(), QObject *parent=nullptr);

  /** Returns the USB device info of the radio. */
  static USBDeviceInfo interfaceInfo();

  /** Receives the first @c size bytes of the flash. Waits up to @c startTimeout ms for the user to
   * start the backup on the radio. */
  bool readFlash(QByteArray &image, qint64 size, const Progress &progress=nullptr,
                 int startTimeout=120000, const ErrorStack &err=ErrorStack());

  /** Writes the given segments to the flash. Start addresses and sizes must be multiples of 4kB.
   * Waits up to @c startTimeout ms for the user to start the restore on the radio. */
  bool writeFlash(const QList<Segment> &segments, const Progress &progress=nullptr,
                  int startTimeout=120000, const ErrorStack &err=ErrorStack());

  /** Computes the XMODEM CRC16 (CCITT, init 0). */
  static uint16_t crc16(const char *data, qint64 len);

protected:
  /** Opens the given port. */
  bool openPort(const QString &portName, const ErrorStack &err);
  /** Reads exactly @c len bytes, waiting at most @c timeout ms for each chunk. */
  bool readExact(char *data, qint64 len, int timeout, const ErrorStack &err);
  /** Reads a single byte, returns -1 on timeout. */
  int readByte(int timeout);
  /** Writes all data and waits until it is sent. */
  bool writeAll(const QByteArray &data, const ErrorStack &err);
  /** Discards all pending input. */
  void drain(int timeout);
};

#endif // OPENRTX_XMODEM_HH
