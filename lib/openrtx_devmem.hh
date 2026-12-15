#ifndef OPENRTX_DEVMEM_HH
#define OPENRTX_DEVMEM_HH

#include <QByteArray>
#include <QString>
#include "errorstack.hh"

class Config;
class Channel;
class Zone;

/** Channels saved on an MD-UV3x0 running OpenRTX with "Save Channel" (device memory, see
 * @c openrtx/src/core/devmem.c of the firmware).
 *
 * They live outside of the codeplug, in the external flash at 0xFA0000: 64 slots in 3 sectors
 * of 4 kB, 25 slots per sector. A slot holds a magic word ("DM", uint16 0x4D44), the CRC-CCITT
 * of the channel (uint16) and the channel itself (OpenRTX @c channel_t, 158 bytes, see
 * @c OpenRTXRTXC::encodeChannel()). A slot whose magic or CRC does not match is empty.
 *
 * In qRTX they are the memory bank "Device Memory". A channel that is only in this bank is not
 * written into the codeplug, only into the device memory. A channel that is also in another bank
 * is in both. Without that bank, the device memory of the radio is left as it is.
 *
 * @ingroup ortx */
class OpenRTXDeviceMemory
{
public:
  /** Flash address of the device memory. */
  static constexpr unsigned int Address = 0xFA0000;
  /** Size of the slot area (3 sectors). The sector behind it holds the saved M17 stations. */
  static constexpr unsigned int AreaSize = 0x3000;
  /** Number of slots. */
  static constexpr unsigned int Slots = 64;
  /** Size of one slot. */
  static constexpr unsigned int RecordSize = 4 + 158;
  /** Flash sector size. */
  static constexpr unsigned int SectorSize = 4096;
  /** Slots per sector. */
  static constexpr unsigned int SlotsPerSector = SectorSize / RecordSize;
  /** Magic word of a used slot. */
  static constexpr uint16_t Magic = 0x4D44;

  /** Name of the memory bank holding the device memory, as on the radio. */
  static QString bankName();

  /** Returns @c true if the zone is the device memory bank. */
  static bool isDeviceMemory(const Zone *zone);
  /** Returns the device memory bank of the configuration, or @c nullptr. */
  static Zone *bank(const Config *config);
  /** Returns @c true if the channel is in the device memory bank and in no other bank. Such a
   * channel is not part of the codeplug. */
  static bool onlyInDeviceMemory(const Channel *channel, const Config *config);

  /** Flash address of a slot. */
  static unsigned int slotAddress(unsigned int slot);

  /** Decodes the device memory area (@c AreaSize bytes). The channels of the used slots are added
   * to the channel list of @c config, in slot order, and to a new memory bank "Device Memory"
   * at the end of the bank list (also when no slot is used). Returns the number of channels. */
  static int decode(const QByteArray &area, Config *config, const ErrorStack &err=ErrorStack());

  /** Encodes the device memory bank of @c config into a device memory area (@c AreaSize bytes):
   * the channels in bank order from slot 1, the remaining slots empty. Fails if there is no
   * device memory bank or it holds more than @c Slots channels. */
  static bool encode(const Config *config, QByteArray &area, const ErrorStack &err=ErrorStack());

  /** Returns @c true if the area has no used slot. */
  static bool isEmpty(const QByteArray &area);
  /** Number of used slots (valid magic and CRC). */
  static unsigned int usedSlots(const QByteArray &area);

  /** CRC-CCITT as used by the firmware (polynomial 0x1021, start 0). */
  static uint16_t crc(const uint8_t *data, size_t size);
};

#endif // OPENRTX_DEVMEM_HH
