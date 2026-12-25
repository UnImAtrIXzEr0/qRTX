#ifndef OPENRTX_CLEANUP_HH
#define OPENRTX_CLEANUP_HH

#include <QByteArray>
#include <QList>
#include <QPair>
#include <QString>
#include "errorstack.hh"

/** Plans the removal of data the OpenRTX firmware no longer uses from the SPI flash of an
 * MD-UV3x0 / RT3S, MD-380/390 or DM-1701: the TyT codeplug, TyT data behind the native OpenRTX codeplug (RTXC) and the
 * TyT DMR user database.
 *
 * The plan is made from a complete image of the 16 MB flash (full device backup). Only areas the
 * firmware accepts for writing are touched, and only the parts that still hold data: the areas
 * are split into 64 kB chunks and every chunk that is not erased (all 0xFF) is overwritten with
 * 0xFF. The RTXC codeplug, the channels saved on the radio (device memory, 0xFA0000-0xFAFFFF),
 * the OpenRTX settings (from 0xFFB000), the calibration and the firmware are never part of the
 * plan.
 *
 * @ingroup ortx */
class OpenRTXCleanup
{
public:
  /** One area of the flash that is cleaned. */
  struct Area {
    QString name;       ///< What the area held.
    uint32_t start;     ///< First address cleaned.
    uint32_t end;       ///< End address (exclusive).
    uint32_t used;      ///< Bytes in chunks that still hold data.
  };

  /** Start of the device memory (channels saved on the radio), never cleaned. */
  static constexpr uint32_t DeviceMemoryStart = 0xfa0000;
  /** End of the device memory (exclusive). */
  static constexpr uint32_t DeviceMemoryEnd   = 0xfb0000;

  /** A flash range to overwrite with 0xFF: address and length, 4 kB aligned. */
  typedef QPair<uint32_t, uint32_t> Range;

  /** Size of a flash sector, the unit of an erase. */
  static constexpr uint32_t SectorSize = 0x1000;
  /** Size of the chunks checked for data. */
  static constexpr uint32_t ChunkSize = 0x10000;
  /** Maximum number of ranges in one write (segments the firmware accepts). */
  static constexpr int MaxRanges = 64;

public:
  /** Makes a plan for the given 16 MB flash image. Fails if the image holds no valid RTXC
   * codeplug at 0x110000: without it, removing the TyT codeplug would leave the radio without
   * channels. */
  bool plan(const QByteArray &flash, const ErrorStack &err=ErrorStack());
  /** Same as above, but 4 kB sectors listed in @c keep are taken as erased: sectors that
   * resisted an earlier clean-up (see matchesAfter()) are not planned again on their own. */
  bool plan(const QByteArray &flash, const QList<uint32_t> &keep,
            const ErrorStack &err=ErrorStack());

  /** The areas with the amount of data found. */
  const QList<Area> &areas() const;
  /** The ranges to overwrite, sorted, at most @c MaxRanges. */
  const QList<Range> &ranges() const;
  /** Total number of bytes to overwrite. */
  uint32_t total() const;
  /** End (exclusive, 4 kB aligned) of the OpenRTX codeplug the plan keeps; the flash up to here
   * is what is compared before and after the clean-up. 0 without a plan. */
  uint32_t codeplugEnd() const;
  /** Checks that the start of a flash image read again (at least up to codeplugEnd()) still is
   * the one the plan was made from: same OpenRTX codeplug, same content everywhere else. */
  bool matchesBefore(const QByteArray &before, const QByteArray &again) const;
  /** Checks the start of a flash image read after the clean-up: the OpenRTX codeplug is
   * unchanged and the planned ranges below codeplugEnd() are erased.
   *
   * Some radios hold 4 kB sectors in the TyT area that keep their content after an erase
   * (seen on an MD-UV380: one byte at 0x2F003 stays, before and after every clean-up). If
   * @c unerased is given, a planned sector that is either erased or still exactly as before is
   * accepted, and the unchanged ones are listed there. Any other difference fails. Without
   * @c unerased every planned sector must be erased. */
  bool matchesAfter(const QByteArray &before, const QByteArray &after,
                    QList<uint32_t> *unerased=nullptr) const;

  /** Applies the plan to a flash image (sets the ranges to 0xFF), e.g. to check the result. */
  void apply(QByteArray &flash) const;

protected:
  /** Adds the chunks of [start, end) that hold data. Returns the bytes added. */
  uint32_t addUsed(const QByteArray &flash, uint32_t start, uint32_t end,
                   const QList<uint32_t> &keep);

protected:
  QList<Area> _areas;
  QList<Range> _ranges;
  uint32_t _codeplugEnd = 0;
};

#endif // OPENRTX_CLEANUP_HH
