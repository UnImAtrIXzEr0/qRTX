#ifndef TYT_FIRMWARE_HH
#define TYT_FIRMWARE_HH

#include <QByteArray>
#include <QList>
#include <QString>
#include "errorstack.hh"

/** Firmware files in the TYT container format ("OutSecurityBin"), as taken by the bootloader of
 * the MD-UV380/390 and Retevis RT3S (MD-UV3x0 family), the MD-380/390 and the Baofeng DM-1701.
 *
 * The container holds the firmware XOR encrypted with a radio specific 1 kB key, split into
 * regions of the internal MCU flash. The bootloader decrypts it itself, so the encrypted form is
 * what is sent to the radio.
 *
 * Layout, key and header values follow radio_tool (https://github.com/v0l/radio_tool, GPL-3.0),
 * file rust/crates/firmware/src/tyt.rs, which produces the images OpenRTX ships.
 *
 * @ingroup util */
class TyTFirmware
{
public:
  /** Radio variants, they differ in the "counter magic" of the header, the firmware model and the
   * key. */
  enum class Model {
    UV3x0,      ///< MD-UV380/390, RT3S without GPS ("UV3X0" in radio_tool, used by OpenRTX).
    UV3x0GPS,   ///< MD-UV380/390 with GPS ("UV3X0 GPS" in radio_tool).
    DM1701,     ///< Baofeng DM-1701 ("DM1701" in radio_tool, own key). Untested in qRTX.
    MD380,      ///< MD-380, RT3 ("MD380" in radio_tool, used by OpenRTX for the MD-380 and MD-390).
    MD390       ///< MD-390 ("MD390" in radio_tool, same key).
  };

  /** A firmware region: start address in the MCU flash and its (decrypted) content. */
  struct Region {
    uint32_t address;   ///< Start address.
    QByteArray data;    ///< Decrypted content.
  };

  /** First address the firmware may occupy: the bootloader uses the first 48 kB of flash. */
  static constexpr uint32_t FirmwareStart = 0x0800C000;
  /** End of the MCU flash (1 MB STM32F405). */
  static constexpr uint32_t FlashEnd = 0x08100000;

public:
  /** Empty firmware for the given model. */
  explicit TyTFirmware(Model model=Model::UV3x0);

  /** Parses a firmware file in the TYT container format. */
  static bool parse(const QByteArray &file, TyTFirmware &firmware,
                    const ErrorStack &err=ErrorStack());
  /** Returns @c true if the data starts like a TYT firmware container. */
  static bool isContainer(const QByteArray &file);

  /** Builds a firmware from a raw MCU flash image starting at @c base (e.g. a firmware backup read
   * from a radio running OpenRTX). Only the part from @ref FirmwareStart on is used, never the
   * bootloader; trailing erased bytes (0xFF) are dropped. */
  static bool fromFlashImage(const QByteArray &image, uint32_t base, Model model,
                             TyTFirmware &firmware, const ErrorStack &err=ErrorStack());

  /** Platform name of OpenRTX for this model, as in its USB identification ("MD-UV3x0",
   * "MD-3x0", "DM-1701"). */
  static QString openrtxPlatform(Model model);
  /** Model for an OpenRTX platform name. Sets @c ok to false (and returns UV3x0) if unknown. */
  static Model modelForPlatform(const QString &platform, bool *ok=nullptr);
  /** @c true if firmware for @c model may be written to a radio whose bootloader reports
   * @c bootloaderName. */
  static bool matchesBootloader(Model model, const QString &bootloaderName);

  /** The radio variant. */
  Model model() const;
  /** Human readable name of the radio variant. */
  QString modelName() const;
  /** The regions with decrypted content. */
  const QList<Region> &regions() const;
  /** Total number of firmware bytes. */
  qint64 size() const;

  /** Adds a region, content decrypted. */
  bool addRegion(uint32_t address, const QByteArray &data, const ErrorStack &err=ErrorStack());
  /** Checks that all regions lie inside the firmware area of the flash (not the bootloader) and
   * that the firmware looks like a Cortex-M image (stack pointer in RAM, reset vector in flash). */
  bool check(const ErrorStack &err=ErrorStack()) const;

  /** The encrypted content of the given region, as sent to the radio. */
  QByteArray encryptedRegion(int idx) const;
  /** Serializes the firmware into the TYT container format. */
  QByteArray serialize() const;

protected:
  /** XORs the data with the key of the model (the cipher is symmetric). */
  static void applyCipher(QByteArray &data, Model model);

protected:
  /** The radio variant. */
  Model _model;
  /** The regions. */
  QList<Region> _regions;
};

#endif // TYT_FIRMWARE_HH
