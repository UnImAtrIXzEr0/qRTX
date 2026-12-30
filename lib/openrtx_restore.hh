#ifndef OPENRTX_RESTORE_HH
#define OPENRTX_RESTORE_HH

#include <QByteArray>
#include <QList>
#include <QPair>
#include <QString>
#include "errorstack.hh"

/** Plans writing a full device backup (see @c OpenRTXUV390::saveDeviceBackup()) back to the radio.
 *
 * Only the areas the firmware accepts for writing can be restored: codeplugs, DMR database and the
 * channels saved on the radio. The OpenRTX settings, the calibration, the bootloader and the
 * firmware are never part of the plan. Only 4 kB sectors that differ from the radio are written.
 *
 * @ingroup ortx */
class OpenRTXRestore
{
public:
  /** An area of the flash that can be restored. */
  struct Area {
    QString name;          ///< What the area holds.
    uint32_t start;        ///< First address.
    uint32_t end;          ///< End address (exclusive).
    uint32_t different;    ///< Bytes in sectors that differ between the backup and the radio.
  };
  /** A flash range: address and length, 4 kB aligned. */
  typedef QPair<uint32_t, uint32_t> Range;

  /** Size of the flash image in a full device backup. */
  static constexpr uint32_t FlashSize = 0x1000000;
  /** Size of a flash sector, the unit of an erase. */
  static constexpr uint32_t SectorSize = 0x1000;
  /** Maximum number of ranges in one write (segments the firmware accepts). */
  static constexpr int MaxRanges = 64;
  /** End of the saved channels in the device memory. The logs behind them change while the radio
   * runs and are not compared after writing. */
  static constexpr uint32_t ComparedEnd = 0xfa3000;

public:
  /** Reads a full device backup file. Fails if it is damaged or holds no complete flash. */
  static bool readBackup(const QString &filename, QByteArray &secRegs, QByteArray &flash,
                         const ErrorStack &err=ErrorStack());

  /** Compares the backup with the radio. Fails unless both have the same security registers: they
   * hold the calibration, which differs between any two radios. */
  bool plan(const QByteArray &backupRegs, const QByteArray &backup,
            const QByteArray &radioRegs, const QByteArray &radio,
            const ErrorStack &err=ErrorStack());

  /** The areas and how much of each differs. */
  const QList<Area> &areas() const;
  /** The ranges to write for the selected areas (indices into areas()), sorted, at most
   * @c MaxRanges and each within one area. */
  QList<Range> ranges(const QList<int> &selected) const;

  /** Checks the flash read again after writing. Sectors that kept exactly their old content are
   * listed in @c unchanged. Returns @c false if anything else differs from the backup. */
  bool matchesAfter(const QList<Range> &ranges, const QByteArray &after,
                    QList<uint32_t> &unchanged) const;

protected:
  QByteArray _backup, _radio;
  QList<Area> _areas;
};

#endif // OPENRTX_RESTORE_HH
