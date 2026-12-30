#ifndef OPENRTX_RTXC_HH
#define OPENRTX_RTXC_HH

#include <QHash>
#include <QByteArray>
#include <QString>
#include "errorstack.hh"

class Config;
class Channel;
class Contact;

/** Encodes and decodes the native OpenRTX codeplug format (RTXC, version 0.2, see
 * @c openrtx/include/core/cps.h of the firmware) in the flash container used by the MD-UV3x0.
 *
 * The container is stored at 0x110000 (the former TyT channel area, 576 KB) and consists of a
 * 16 byte header: "ORTXCPS1", the length of the RTXC data and its CRC-32 (zlib), both uint32
 * little endian. It is followed by the RTXC data:
 *
 * @li header (88 bytes): magic "RTXC", version, author, description, timestamp, counts,
 * @li contacts (39 bytes each),
 * @li channels (158 bytes each),
 * @li a table of uint32 bank offsets, relative to the end of the table,
 * @li banks: name (32 bytes), channel count (uint16), channel indices (uint32, 0-based).
 *
 * All numbers are little endian. Contact references in channels are 1-based (0 means none), as
 * in the TyT codeplug. The name of an M17 contact holds its address, so the firmware can use it
 * as destination directly. Zones become banks (list A, then the channels of list B not in A).
 *
 * @ingroup ortx */
class OpenRTXRTXC
{
public:
  /** Size of the container header. */
  static constexpr unsigned int ContainerHeaderSize = 16;
  /** Flash address of the container. */
  static constexpr unsigned int FlashAddress = 0x110000;
  /** Size of the flash area of the container. */
  static constexpr unsigned int FlashSize = 0x090000;

  /** RTXC element sizes. */
  enum Sizes {
    HeaderSize = 88, ContactSize = 39, ChannelSize = 158, BankHeaderSize = 34, StringSize = 32
  };

public:
  /** Returns @c true if @c data starts with a valid container (magic, length and CRC). */
  static bool isContainer(const uint8_t *data, size_t size);

  /** Encodes the given configuration as an RTXC codeplug in a container. The result is padded
   * with 0xff to @c size bytes. */
  static bool encode(const Config *config, QByteArray &container, size_t size,
                     const ErrorStack &err=ErrorStack());

  /** Decodes the container at @c data into the (cleared) configuration. */
  static bool decode(const uint8_t *data, size_t size, Config *config,
                     const ErrorStack &err=ErrorStack());

  /** Encodes one channel into @c ChannelSize bytes at @c out (OpenRTX @c channel_t). Contact
   * references use @c contactIndex (1-based); without it, only the M17 destination text is
   * stored. */
  static void encodeChannel(const Channel *channel, const Config *config, uint8_t *out,
                            const QHash<const Contact *, unsigned int> *contactIndex=nullptr);
  /** Decodes one channel (@c ChannelSize bytes). Contact references are resolved with
   * @c contacts (1-based) if given, otherwise by the M17 destination text. A destination
   * that is not in the contacts of @c config is added to them. Returns @c nullptr for an unsupported mode; the channel is not
   * added to @c config. */
  static Channel *decodeChannel(const uint8_t *data, Config *config,
                                QHash<unsigned int, Contact *> *contacts=nullptr,
                                unsigned int index=0);

  /** CRC-32 as used by zlib. */
  static uint32_t crc32(const uint8_t *data, size_t size, uint32_t crc=0);

  /** Encodes an M17 callsign (up to 9 characters, A-Z, 0-9, '-', '/', '.') into 6 bytes, most
   * significant byte first. Returns @c false on invalid characters or length. */
  static bool encodeM17Address(const QString &call, uint8_t *addr);
  /** Decodes 6 bytes into an M17 callsign. */
  static QString decodeM17Address(const uint8_t *addr);
};

#endif // OPENRTX_RTXC_HH
