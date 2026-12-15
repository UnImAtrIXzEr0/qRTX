#ifndef M17DESTINATION_HH
#define M17DESTINATION_HH

#include <QString>

/** Helpers for M17 destinations as the OpenRTX radio shows them: reflector modules
 * ("M17-XXX M", tab Reflectors on the radio), gateway commands and stations (callsigns,
 * tab Stations on the radio). */
namespace M17Destination {

/** True for a reflector module address, e.g. "M17-DEU B". The radio uses the same rule. */
inline bool isReflector(const QString &call) {
  return call.startsWith("M17-");
}

/** True for the reflector gateway commands built into the radio. */
inline bool isCommand(const QString &call) {
  return ("UNLINK" == call) || ("INFO" == call) || ("ECHO" == call);
}

/** True for a station address that a hotspot (M17Gateway) takes for a reflector: exactly
 * 9 characters ending in a letter. The gateway then tries to link to it and unlinks from
 * the current reflector, as such a reflector does not exist. */
inline bool hotspotTakesForReflector(const QString &call) {
  QString c = call.trimmed();
  return (! isReflector(c)) && (! isCommand(c)) && (9 == c.size())
      && (c.at(8) >= 'A') && (c.at(8) <= 'Z');
}

inline QString hotspotWarning() {
  return QObject::tr("9 characters ending in a letter: a hotspot takes this for a reflector "
                     "and unlinks from the current one.");
}

}

#endif // M17DESTINATION_HH
