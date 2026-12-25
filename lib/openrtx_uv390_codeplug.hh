#ifndef OPENRTX_UV390_CODEPLUG_HH
#define OPENRTX_UV390_CODEPLUG_HH

#include "uv390_codeplug.hh"

class M17Channel;
class M17Contact;

/** Implements the codeplug of a TyT MD-UV390/MD-UV380 or Retevis RT3S running the OpenRTX
 * firmware.
 *
 * OpenRTX reads the vendor codeplug from the external flash. This codeplug is the vendor
 * (@c UV390Codeplug) codeplug with two extensions, the stock firmware never uses:
 *
 * @li An M17 contact is stored as a contact with a call type of @c 0x10 (5-bit type field).
 *     Its name holds the M17 destination address, e.g., "M17-DEU B" (max. 9 characters). The
 *     DMR ID is unused.
 * @li An M17 channel is stored as a channel with mode @c 3. The color-code field holds the channel
 *     access number (CAN, 0-15) and the contact index refers to the default destination (an M17
 *     contact, 0 for broadcast).
 *
 * M17 contacts are stored after all DMR contacts.
 *
 * If the firmware supports it, the channel area at 0x110000 holds a native OpenRTX codeplug
 * instead (see @c OpenRTXRTXC). Decoding detects it, encoding writes it if enabled with
 * @c setRTXC().
 *
 * @ingroup uv390 */
class OpenRTXUV390Codeplug : public UV390Codeplug
{
  Q_OBJECT

public:
  /** Contact call type marking an M17 contact. */
  static constexpr uint8_t M17ContactType = 0x10;
  /** Channel mode marking an M17 channel. */
  static constexpr uint8_t M17ChannelMode = 3;

public:
  /** Constructor. */
  explicit OpenRTXUV390Codeplug(QObject *parent = nullptr);

  Config *preprocess(Config *config, const ErrorStack &err=ErrorStack()) const override;

  /** Decodes the native OpenRTX codeplug if present, otherwise the TyT codeplug. */
  bool decode(Config *config, const ErrorStack &err=ErrorStack()) override;
  /** Encodes the native OpenRTX codeplug if enabled, otherwise the TyT codeplug. */
  bool encode(Config *config, const Flags &flags = Flags(), const ErrorStack &err=ErrorStack()) override;

  /** Returns @c true if the channel area holds a valid native OpenRTX codeplug. */
  bool hasRTXC() const;
  /** If enabled, @c encode() writes a native OpenRTX codeplug into the channel area. */
  void setRTXC(bool enable);
  /** Returns @c true if @c encode() writes a native OpenRTX codeplug. */
  bool rtxcEnabled() const;
  /** If enabled, the image comes from an MD-380/390: without a native OpenRTX codeplug, @c decode()
   * reads the TyT codeplug in the layout of that radio (@c MD390Codeplug). Such a TyT codeplug is
   * never written, @c encode() then needs @c setRTXC(). */
  void setMD3x0(bool enable);
  /** Sets the device memory area as read from the radio (see @c OpenRTXDeviceMemory). If set,
   * @c decode() adds the memory bank "Device Memory". An empty array means not read. */
  void setDeviceMemory(const QByteArray &area);
  /** The device memory area as read from the radio, empty if not read. */
  const QByteArray &deviceMemory() const;
  /** Returns @c true if the last @c encode() produced a device memory area to write: the
   * configuration has the bank "Device Memory". */
  bool writesDeviceMemory() const;
  /** The device memory area produced by the last @c encode(). */
  const QByteArray &encodedDeviceMemory() const;
  /** Sets the message template area as read from the radio (see @c OpenRTXMessageTemplates). If
   * it holds templates, @c decode() puts them into the SMS templates. Empty means not read. */
  void setMessageTemplates(const QByteArray &area);
  /** Returns @c true if the last @c encode() produced a message template area that differs from
   * the one read from the radio (or none was read): it has to be written. */
  bool writesMessageTemplates() const;
  /** The message template area produced by the last @c encode(). */
  const QByteArray &encodedMessageTemplates() const;

  bool index(Config *config, Context &ctx, const ErrorStack &err=ErrorStack()) const override;

  bool encodeContacts(const Flags &flags, Context &ctx, const ErrorStack &err=ErrorStack()) override;
  bool createContacts(Context &ctx, const ErrorStack &err=ErrorStack()) override;

  bool encodeChannels(const Flags &flags, Context &ctx, const ErrorStack &err=ErrorStack()) override;
  bool createChannels(Context &ctx, const ErrorStack &err=ErrorStack()) override;
  bool linkChannels(Context &ctx, const ErrorStack &err=ErrorStack()) override;
  bool linkScanLists(Context &ctx, const ErrorStack &err=ErrorStack()) override;

  /** Returns @c true if the contact element at the given address is an M17 contact. */
  bool isM17Contact(unsigned int idx) const;
  /** Returns @c true if the channel element at the given index is an M17 channel. */
  bool isM17Channel(unsigned int idx) const;

protected:
  /** Encodes an M17 channel into the given channel element. */
  void encodeM17Channel(ChannelElement &el, const M17Channel *chan, Context &ctx) const;
  /** Decodes an M17 channel from the given channel element. */
  M17Channel *decodeM17Channel(const ChannelElement &el) const;

protected:
  /** If @c true, encode a native OpenRTX codeplug. */
  bool _rtxc;
  /** If @c true, the TyT codeplug has the layout of the MD-380/390. */
  bool _md3x0;
  /** Device memory area read from the radio. */
  QByteArray _deviceMemory;
  /** Device memory area to write, produced by @c encode(). */
  QByteArray _encodedDeviceMemory;
  /** Message template area read from the radio. */
  QByteArray _messageTemplates;
  /** Message template area to write, produced by @c encode(). */
  QByteArray _encodedMessageTemplates;
};

#endif // OPENRTX_UV390_CODEPLUG_HH
