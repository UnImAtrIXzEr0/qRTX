#include "batterygate.hh"
#include "openrtx_xmodem.hh"
#include "logger.hh"
#include <QMessageBox>
#include <QCheckBox>
#include <QPushButton>
#include <QCoreApplication>

static QString tr(const char *text) {
  return QCoreApplication::translate("BatteryGate", text);
}

BatteryCheck::Reading
BatteryGate::read(const USBDeviceDescriptor &port) {
  BatteryCheck::Reading reading;
  ErrorStack err;
  OpenRTXXModemInterface dev(port, err);
  if (dev.isOpen()) {
    if (! dev.readBattery(reading, err))
      logWarn() << "Cannot read the battery: " << err.format();
    dev.close();
  }
  logInfo() << "Battery of the radio: " << BatteryCheck::describe(reading) << ".";
  return reading;
}

/* Message box whose accept button only works once the check box is ticked. */
static bool askWithCheckBox(QWidget *parent, QMessageBox::Icon icon, const QString &title,
                            const QString &text, const QString &info, const QString &checkText,
                            const QString &acceptText) {
  QMessageBox box(icon, title, text, QMessageBox::Cancel, parent);
  box.setInformativeText(info);
  QCheckBox *check = new QCheckBox(checkText, &box);
  box.setCheckBox(check);
  QPushButton *accept = box.addButton(acceptText, QMessageBox::AcceptRole);
  accept->setEnabled(false);
  QObject::connect(check, &QCheckBox::toggled, accept, &QPushButton::setEnabled);
  box.setDefaultButton(QMessageBox::Cancel);
  box.exec();
  return (box.clickedButton() == accept) && check->isChecked();
}

bool
BatteryGate::confirm(QWidget *parent, const BatteryCheck::Reading &reading,
                     const QString &operation) {
  switch (BatteryCheck::judge(reading)) {
  case BatteryCheck::Verdict::Ok:
    return true;

  case BatteryCheck::Verdict::Low: {
    bool go = askWithCheckBox(
          parent, QMessageBox::Warning, tr("Battery Too Low"),
          tr("The battery of the radio is at %1. Charge it first.")
          .arg(BatteryCheck::describe(reading)),
          tr("%1 needs at least %2 % battery. It takes several minutes, and if the radio switches "
             "off in the middle of it the operation fails; while writing firmware the radio is then "
             "left without a working firmware until it is written again.\n\n"
             "Only continue if the radio is on a charger or an external power supply.")
          .arg(operation).arg(BatteryCheck::MinPercent),
          tr("The radio is on a charger or an external power supply"),
          tr("Continue Anyway"));
    logInfo() << operation << ": battery " << BatteryCheck::describe(reading)
              << (go ? ", user continues on external power." : ", stopped.");
    return go;
  }

  case BatteryCheck::Verdict::Unknown:
    return askWithCheckBox(
          parent, QMessageBox::Information, tr("Check the Battery"),
          tr("Make sure the battery is well charged (at least %1 %) before continuing.")
          .arg(BatteryCheck::MinPercent),
          tr("The radio cannot report its battery (older firmware, original firmware or bootloader "
             "mode). %1 takes several minutes and must not be cut off by an empty battery.")
          .arg(operation),
          tr("The battery is charged to at least %1 % or the radio is on external power")
          .arg(BatteryCheck::MinPercent),
          tr("Continue"));
  }
  return false;
}

bool
BatteryGate::check(QWidget *parent, const QString &operation, BatteryCheck::Reading *reading) {
  // Ask the port that answers as OpenRTX: other devices may share its USB ID.
  USBDeviceDescriptor port; QString ident;
  bool found = OpenRTXXModemInterface::findRadio(port, ident, 1000);
  if ((! found) && (! port.isValid()))
    return true;
  BatteryCheck::Reading r = found ? read(port) : BatteryCheck::Reading();
  if (reading)
    *reading = r;
  return confirm(parent, r, operation);
}

QString
BatteryGate::confirmLine(const BatteryCheck::Reading &reading) {
  if (! reading.known)
    return tr("Battery: not reported by the radio, confirmed by you");
  return tr("Battery: %1").arg(BatteryCheck::describe(reading));
}
