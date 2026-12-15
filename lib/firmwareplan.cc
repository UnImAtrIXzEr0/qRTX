#include "firmwareplan.hh"
#include "tyt_firmware.hh"
#include "openrtx_xmodem.hh"
#include <QCoreApplication>

static QString tr(const char *text) {
  return QCoreApplication::translate("FirmwarePlan", text);
}

FirmwarePlan::Running
FirmwarePlan::classify(const QString &ortxIdent, bool ortxPort, bool openGD77, bool dfu) {
  QStringList t = ortxIdent.split(' ', Qt::SkipEmptyParts);
  if ((t.size() >= 2) && ("OpenRTX" == t.at(0)))
    return OpenRTXXModemInterface::isSupportedPlatform(t.at(1)) ? Running::OpenRTX
                                                                : Running::OpenRTXOtherRadio;
  if (! t.isEmpty())
    return Running::OpenRTXOtherRadio;
  if (ortxPort)
    return Running::UnknownSerial;
  if (openGD77)
    return Running::OpenGD77;
  if (dfu)
    return Running::VendorOrBootloader;
  return Running::Nothing;
}

QString
FirmwarePlan::runningName(Running r) {
  switch (r) {
  case Running::Nothing: return tr("no radio found");
  case Running::OpenRTX: return tr("OpenRTX");
  case Running::OpenRTXOtherRadio: return tr("OpenRTX for another radio");
  case Running::OpenGD77: return tr("OpenGD77");
  case Running::VendorOrBootloader:
    return tr("original TYT/Retevis firmware, md380tools or bootloader mode");
  case Running::UnknownSerial: return tr("an older OpenRTX or an unknown firmware");
  }
  return QString();
}

bool
FirmwarePlan::cannotBackUp(Running r) {
  // Only OpenRTX sends its own image (ORTX-READ-FW). The TYT bootloader and the vendor firmware
  // do not give the program memory out over USB.
  return Running::OpenRTX != r;
}

QString
FirmwarePlan::firmwareIdent(const QByteArray &data) {
  // USB_ID_STRING in the firmware is one string literal: "OpenRTX <platform> <version> ORTXSEG1
  // <capabilities>", NUL terminated.
  int from = 0;
  while (true) {
    int idx = data.indexOf("OpenRTX ", from);
    if (idx < 0)
      return QString();
    int end = data.indexOf('\0', idx);
    if ((end < 0) || ((end - idx) > 256)) {
      from = idx + 1;
      continue;
    }
    QString s = QString::fromLatin1(data.constData() + idx, end - idx);
    bool printable = true;
    for (QChar c: s)
      if ((c.unicode() < 0x20) || (c.unicode() > 0x7e)) { printable = false; break; }
    if (printable && s.split(' ', Qt::SkipEmptyParts).contains("ORTXSEG1"))
      return s.trimmed();
    from = idx + 1;
  }
}

QString
FirmwarePlan::firmwareIdent(const TyTFirmware &fw) {
  for (const TyTFirmware::Region &r: fw.regions()) {
    QString ident = firmwareIdent(r.data);
    if (! ident.isEmpty())
      return ident;
  }
  return QString();
}

QString
FirmwarePlan::version(const QString &ident) {
  QStringList t = ident.split(' ', Qt::SkipEmptyParts);
  return (t.size() > 2) ? t.at(2) : QString();
}

QString
FirmwarePlan::platform(const QString &ident) {
  QStringList t = ident.split(' ', Qt::SkipEmptyParts);
  return (t.size() > 1) ? t.at(1) : QString();
}

QStringList
FirmwarePlan::capabilities(const QString &ident) {
  QStringList t = ident.split(' ', Qt::SkipEmptyParts);
  int idx = t.indexOf("ORTXSEG1");
  if (idx < 0)
    return QStringList();
  return t.mid(idx+1);
}

QStringList
FirmwarePlan::dataCapabilities() {
  // RTXC: the OpenRTX codeplug in the flash. A firmware without it shows none of the channels.
  return {"RTXC"};
}

FirmwarePlan::Check
FirmwarePlan::compare(const QString &radioIdent, const QString &fwIdent) {
  Check check{Update::Unknown, QStringList()};
  if (fwIdent.isEmpty())
    return check;
  if (platform(fwIdent) != platform(radioIdent)) {
    check.kind = Update::OtherRadio;
    return check;
  }
  QStringList have = capabilities(radioIdent), get = capabilities(fwIdent);
  foreach (QString cap, have)
    if (! get.contains(cap))
      check.missing.append(cap);
  bool data = false;
  foreach (QString cap, check.missing)
    if (dataCapabilities().contains(cap))
      data = true;
  if (data)
    check.kind = Update::LosesData;
  else if (! check.missing.isEmpty())
    check.kind = Update::LosesFunctions;
  else if ((! version(radioIdent).isEmpty()) && (version(radioIdent) == version(fwIdent)))
    check.kind = Update::Reinstall;
  else
    check.kind = Update::Update;
  return check;
}

QString
FirmwarePlan::describe(const Check &check, const QString &radioIdent, const QString &fwIdent) {
  QString from = version(radioIdent), to = version(fwIdent);
  switch (check.kind) {
  case Update::Reinstall:
    return tr("The radio already runs this firmware (%1). Writing it again keeps all data.").arg(from);
  case Update::Update:
    return tr("Update from %1 to %2. The new firmware reads all data on the radio: channels, "
              "saved channels and settings stay.").arg(from, to);
  case Update::LosesFunctions:
    return tr("Update from %1 to %2. The data on the radio stays, but the new firmware lacks "
              "functions qRTX uses with the current one (%3).")
        .arg(from, to, check.missing.join(", "));
  case Update::LosesData:
    return tr("The new firmware %1 cannot read data the radio holds now (%2: the OpenRTX "
              "codeplug with your channels and memory banks). After writing it the radio shows "
              "none of them, set it up again. To go back, write %3 again.")
        .arg(to, check.missing.join(", "), from);
  case Update::OtherRadio:
    return tr("The new firmware is made for '%1', the radio is '%2'.")
        .arg(platform(fwIdent), platform(radioIdent));
  case Update::Unknown:
    return tr("The new firmware does not say which data formats it reads (older OpenRTX). "
              "Channels and settings on the radio may not be shown afterwards.");
  }
  return QString();
}
