#ifndef OPENRTX_MSGTEMPLATES_HH
#define OPENRTX_MSGTEMPLATES_HH

#include <QByteArray>
#include <QString>
#include "errorstack.hh"

class Config;

/** Message templates of an MD-UV3x0 running OpenRTX (see @c openrtx/src/core/msgtemplates.c of
 * the firmware), picked on the radio with "Template" when writing a message.
 *
 * They live in one 4 kB sector of the external flash at 0xFA4000, behind the channels saved on
 * the radio and the saved M17 stations: a magic word ("MT", uint16 0x544D), the CRC-CCITT of the
 * rest of the record (uint16), the number of templates (uint8), then 16 records of 64 bytes,
 * NUL-padded printable ASCII. Without a valid record the radio uses its built-in templates.
 *
 * In qRTX they are the SMS templates of the configuration (page "Message Templates").
 * Placeholders, replaced by the radio: {CALL} own callsign, {DEST} M17 destination of the
 * channel, {QRG} receive frequency, {LOC} own locator.
 *
 * @ingroup ortx */
class OpenRTXMessageTemplates
{
public:
  /** Flash address of the templates. */
  static constexpr unsigned int Address = 0xFA4000;
  /** Size of the area (one sector). */
  static constexpr unsigned int AreaSize = 0x1000;
  /** Maximum number of templates. */
  static constexpr unsigned int Max = 16;
  /** Size of one template, terminator included. */
  static constexpr unsigned int Length = 64;
  /** Magic word of a valid record. */
  static constexpr uint16_t Magic = 0x544D;

  /** Returns @c true if the area holds a valid template record. */
  static bool isValid(const QByteArray &area);

  /** Decodes the area into the SMS templates of @c config, replacing them. Returns the number of
   * templates, or -1 if the area holds no valid record (the configuration is then unchanged). */
  static int decode(const QByteArray &area, Config *config, const ErrorStack &err=ErrorStack());

  /** Encodes the SMS templates of @c config into an area (@c AreaSize bytes). Without templates
   * the area is erased (all 0xff), so that the radio uses its built-in ones. Fails if there are
   * more than @c Max templates. */
  static bool encode(const Config *config, QByteArray &area, const ErrorStack &err=ErrorStack());

  /** Returns the text as the radio stores it: umlauts and sharp s spelled out (ae, oe, ue, ss),
   * other characters outside printable ASCII replaced by '?', cut to @c Length-1 characters. */
  static QString toRadioText(const QString &text);
};

#endif // OPENRTX_MSGTEMPLATES_HH
