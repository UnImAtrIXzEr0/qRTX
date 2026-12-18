#ifndef OPENRTX_LASTHEARD_HH
#define OPENRTX_LASTHEARD_HH

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>

/** M17 Last Heard log of an MD-UV3x0 running OpenRTX (see @c openrtx/include/core/lastheard.h
 * of the firmware): one record per received M17 transmission, kept in the external flash.
 *
 * The log takes 4 sectors of 4 kB at 0xFAA000, in the device memory area (which the clean-up
 * leaves alone). Each sector starts with a 48 byte header whose first 4 bytes are the magic word
 * "OLH1"; a sector without it holds no records. 84 records of 48 bytes follow (little endian,
 * callsigns M17 base-40 encoded in 6 bytes, most significant byte first):
 *
 *   0 u32 sequence number, 4 source, 10 destination, 16 reflector, 22 u32 time, 26 u16 power
 *   cycle, 28 u16 duration (0.1 s), 30 i8 mean RSSI (dBm), 31 u8 flags (1: time valid,
 *   2: position valid), 32 i32 latitude, 36 i32 longitude (micro degrees), 40 relay,
 *   46 u16 CRC-CCITT of bytes 0-45.
 *
 * The time is seconds since 2000-01-01 00:00 UTC if the radio had a valid time (GPS or set by
 * hand), else seconds since the radio was switched on.
 *
 * The firmware lists the capability "HEARD" in its "ORTX?" answer when it keeps the log.
 *
 * @ingroup ortx */
class OpenRTXLastHeard
{
public:
  /** Flash address of the log. */
  static constexpr unsigned int Address = 0xFAA000;
  /** Size of a sector. */
  static constexpr unsigned int SectorSize = 0x1000;
  /** Number of sectors. */
  static constexpr unsigned int Sectors = 4;
  /** Size of the whole area. */
  static constexpr unsigned int AreaSize = Sectors*SectorSize;
  /** Size of a record and of the sector header. */
  static constexpr unsigned int RecordSize = 48;
  /** Records per sector, behind the header. */
  static constexpr unsigned int PerSector = SectorSize/RecordSize - 1;
  /** Magic word at the start of a sector of the log ("OLH1"). */
  static constexpr uint32_t Magic = 0x31484C4F;

  /** One received transmission. */
  struct Entry {
    uint32_t sequence = 0;    ///< Order in which the transmissions were written.
    QString source;           ///< Source callsign.
    QString destination;      ///< Destination callsign.
    QString reflector;        ///< Reflector and module, may be empty.
    QString relay;            ///< Hotspot or repeater that relayed it, may be empty.
    bool timeValid = false;   ///< @c time holds the date and time.
    QDateTime time;           ///< Start, UTC, if @c timeValid.
    uint32_t uptime = 0;      ///< Seconds since power on at the start, if not @c timeValid.
    unsigned int powerCycle = 0; ///< Power cycle of the radio.
    double duration = 0;      ///< Seconds.
    int rssi = 0;             ///< Mean signal level, dBm.
    bool positionValid = false; ///< The station sent its position.
    double latitude = 0;      ///< Degrees.
    double longitude = 0;     ///< Degrees.
  };

  /** Decodes the area (@c AreaSize bytes), oldest transmission first. Records with a bad CRC
   * and sectors without the magic word are skipped. */
  static QList<Entry> decode(const QByteArray &area);

  /** Writes the entries as CSV (comma separated, header line, UTC and local time). */
  static QString toCsv(const QList<Entry> &entries);

  /** Returns the content that clears the log: the whole area erased (all 0xff). */
  static QByteArray erased();

  /** Decodes a M17 base-40 callsign of 6 bytes. */
  static QString decodeCallsign(const uint8_t *data);
  /** Encodes a M17 callsign (up to 9 characters) into 6 bytes. */
  static void encodeCallsign(const QString &call, uint8_t *data);
};

#endif // OPENRTX_LASTHEARD_HH
