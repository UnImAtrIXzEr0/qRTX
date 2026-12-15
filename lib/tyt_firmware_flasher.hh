#ifndef TYT_FIRMWARE_FLASHER_HH
#define TYT_FIRMWARE_FLASHER_HH

#include "dfu_libusb.hh"
#include "tyt_firmware.hh"
#include <functional>

/** Writes firmware to an MD-UV3x0 (MD-UV380/390, RT3S) or a Baofeng DM-1701 (untested) through
 * its TYT bootloader. A firmware is only written to the radio its container is made for.
 *
 * The radio is started in bootloader mode (PTT and the button above it held while switching on)
 * and shows up as USB DFU device 0483:df11. The sequence follows radio_tool
 * (https://github.com/v0l/radio_tool, GPL-3.0, rust/crates/device/src/dfu.rs):
 *  1. vendor command 0x91 0x31 (firmware upgrade),
 *  2. erase every flash sector the firmware touches, and no other,
 *  3. per sector: set the address (0x21), then send 1 kB blocks numbered from 2.
 * The bootloader decrypts the data itself, so the encrypted firmware is sent. Sectors below
 * 0x0800C000 (the bootloader) are never erased or written.
 *
 * @ingroup rif */
class TyTFirmwareFlasher: public DFUDevice
{
  Q_OBJECT

public:
  /** Progress callback: bytes done, bytes total, what is happening. */
  typedef std::function<void(qint64, qint64, const QString &)> Progress;

  /** One erasable flash sector. */
  struct Sector { uint32_t start, size; };

public:
  /** Opens the radio in bootloader mode. */
  explicit TyTFirmwareFlasher(const USBDeviceDescriptor &descr, const ErrorStack &err=ErrorStack(),
                              QObject *parent=nullptr);

  /** Finds radios in bootloader mode (USB 0483:df11). */
  static QList<USBDeviceDescriptor> detect();

  /** Reads the bootloader (first 48 kB of the MCU flash). Read only. Must be the first request
   * after opening the device: after any command the bootloader answers an upload with the last
   * command instead of memory. */
  bool readBootloader(QByteArray &data, const ErrorStack &err=ErrorStack());
  /** Asks the bootloader for the radio model (e.g. "MD-UV380"). The answer is kept: write()
   * refuses any radio whose model is not supported. */
  QString identify(const ErrorStack &err=ErrorStack());
  /** True for the bootloader models of the MD-UV3x0 family (MD-UV380, MD-UV390, Retevis RT3S
   * reports one of these) and the DM-1701. */
  static bool isSupportedModel(const QString &model);

  /** What a firmware image is, judged by its content. */
  enum class FirmwareKind {
    OpenRTXMatching, ///< OpenRTX built for the radio the container is made for (MD-UV3x0, DM-1701).
    OpenRTXOther,   ///< OpenRTX built for another radio: never written.
    Other           ///< No OpenRTX identification, e.g. the original TYT/Retevis firmware.
  };
  static FirmwareKind firmwareKind(const TyTFirmware &firmware);

  /** Writes the firmware. Checks the firmware first and refuses anything outside the firmware
   * area. Do not interrupt: a partial write leaves the radio in bootloader mode, from where the
   * firmware can be written again. */
  bool write(const TyTFirmware &firmware, const Progress &progress=nullptr,
             const ErrorStack &err=ErrorStack());

  /** Restarts the radio. */
  bool reboot(const ErrorStack &err=ErrorStack());

  /** The sectors of the STM32F405 flash that hold the firmware (sector 3 to 11). */
  static QList<Sector> firmwareSectors();

protected:
  /** Sends a DFU download and waits until the radio processed it (dfuDNLOAD-IDLE). */
  bool downloadBlock(unsigned value, const QByteArray &data, const ErrorStack &err);
  /** Sends a command (download to block 0) and waits for it. */
  bool command(const QByteArray &cmd, const ErrorStack &err);

protected:
  /** Model reported by the bootloader, see identify(). */
  QString _model;
};

#endif // TYT_FIRMWARE_FLASHER_HH
