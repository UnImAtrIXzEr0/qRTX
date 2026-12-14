#ifndef UV390LIMITS_HH
#define UV390LIMITS_HH

#include "radiolimits.hh"

/** Implements the configuration limits for the TyT MD-UV390 and Retevis RT3S.
 * @ingroup uv390 */
class UV390Limits : public RadioLimits
{
  Q_OBJECT

public:
  /** Constructor.
   * @param openRTX If @c true, the limits for a radio running OpenRTX are returned. That is, M17
   *        contacts and channels are allowed in addition. */
  explicit UV390Limits(bool openRTX=false, QObject *parent=nullptr);
};

#endif // UV390LIMITS_HH
