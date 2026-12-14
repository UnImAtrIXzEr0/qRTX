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
};

#endif // OPENRTX_UV390_CODEPLUG_HH
