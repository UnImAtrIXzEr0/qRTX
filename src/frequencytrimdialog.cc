#include "frequencytrimdialog.hh"
#include "jobrunner.hh"
#include "openrtx_xmodem.hh"
#include "errorstack.hh"
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFont>
#include <QFontMetrics>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QMap>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

static const char *TrimKey = "ref_trim";

/* Frequency in MHz, shown with a decimal point. A comma is accepted as well: in a German locale
 * the point would be the thousands separator, and counters and radios show a point. */
class FrequencyBox: public QDoubleSpinBox
{
public:
  FrequencyBox() { setLocale(QLocale::c()); }
  QValidator::State validate(QString &input, int &pos) const override {
    input.replace(',', '.');
    return QDoubleSpinBox::validate(input, pos);
  }
};

double
FrequencyTrimDialog::ppbPerStep(const QString &platform) {
  // 42 Hz at 435 MHz, measured on an MD-UV380. The DM-1701 has the same circuit, not measured.
  if (("MD-UV3x0" == platform) || ("DM-1701" == platform))
    return 96.6;
  // 13.77 Hz at 435 MHz, measured on an MD-380 (UHF).
  if ("MD-3x0" == platform)
    return 31.65;
  return 0;
}

int
FrequencyTrimDialog::newTrim(int stored, double nominalHz, double measuredHz, double ppbPerStep) {
  if ((nominalHz <= 0) || (ppbPerStep <= 0))
    return stored;
  double errorPpb = (measuredHz - nominalHz) / nominalHz * 1e9;
  return qBound(-MaxTrim, stored - qRound(errorPpb / ppbPerStep), MaxTrim);
}

FrequencyTrimDialog::FrequencyTrimDialog(const QString &radio, int stored, double ppbPerStep,
                                         QWidget *parent)
  : QDialog(parent), _stored(stored), _ppbPerStep(ppbPerStep)
{
  setWindowTitle(tr("Frequency Correction"));

  auto intro = new QLabel(
        tr("<b>Only with a measurement.</b> Without a frequency counter, a calibrated SDR or a "
           "similar reference you will most likely make the radio worse. The factory calibration "
           "is not changed, 0 always brings it back."));
  intro->setWordWrap(true);
  auto howTo = new QLabel(
        tr("Let the radio warm up. Transmit an FM carrier into a dummy load or attenuator: on the "
           "radio select Info > Test Page > Test Signal > FM Carrier, go back to the main screen "
           "and press PTT. Read the frequency once it has settled, after about two seconds. Do "
           "not use M17 for this, its carrier has an offset of its own."));
  howTo->setWordWrap(true);

  auto frequency = []() {
    auto box = new FrequencyBox();
    box->setDecimals(6);
    box->setRange(100, 1000);
    box->setSingleStep(0.0001);
    box->setSuffix(tr(" MHz"));
    box->setValue(435);
    return box;
  };
  _nominal = frequency();
  _nominal->setObjectName("nominal");
  _measured = frequency();
  _measured->setObjectName("measured");
  _trim = new QSpinBox();
  _trim->setObjectName("trim");
  _trim->setRange(-MaxTrim, MaxTrim);
  _trim->setValue(stored);
  _trim->setSuffix(tr(" steps"));
  auto reset = new QPushButton(tr("Reset to 0"));
  reset->setObjectName("reset");
  reset->setAutoDefault(false);
  _storedText = new QLabel();
  _error = new QLabel();
  _newText = new QLabel();
  _warning = new QLabel();
  _warning->setWordWrap(true);

  _rxTrim = new QLabel();
  _rxTrim->setObjectName("rxTrim");
  _rxTrim->setWordWrap(true);
  _rxTrim->setVisible(false);

  auto trimRow = new QHBoxLayout();
  trimRow->addWidget(_trim, 1);
  trimRow->addWidget(reset);

  auto form = new QFormLayout();
  form->addRow(tr("Radio"), new QLabel(radio));
  form->addRow(tr("Stored in the Radio"), _storedText);
  form->addRow(tr("Set Frequency"), _nominal);
  form->addRow(tr("Measured Frequency"), _measured);
  form->addRow(tr("Error"), _error);
  form->addRow(tr("New Correction"), trimRow);
  form->addRow(QString(), _newText);

  auto buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
  _write = buttons->addButton(tr("Write to Radio"), QDialogButtonBox::AcceptRole);
  // The style draws the default button in bold, but its size hint does not include that
  QFont bold = _write->font(); bold.setBold(true);
  _write->setMinimumWidth(QFontMetrics(bold).horizontalAdvance(_write->text()) + 48);

  setFixedWidth(580);
  auto layout = new QVBoxLayout(this);
  layout->addWidget(intro);
  layout->addWidget(howTo);
  layout->addLayout(form);
  layout->addWidget(_rxTrim);
  layout->addWidget(_warning);
  layout->addWidget(buttons);

  connect(_nominal, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double f) {
    // A new frequency starts a new measurement
    QSignalBlocker block(_measured);
    _measured->setValue(f);
    calculate();
  });
  connect(_measured, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
          this, &FrequencyTrimDialog::calculate);
  connect(_trim, QOverload<int>::of(&QSpinBox::valueChanged), this, &FrequencyTrimDialog::updateTexts);
  connect(reset, &QPushButton::clicked, this, [this]() { _trim->setValue(0); });
  connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  updateTexts();
}

void
FrequencyTrimDialog::setRxTrim(int vhf, int uhf) {
  _rxTrim->setText(tr("This radio also has a separate receive correction (RX Trim: %1 Hz on 2 m, "
                      "%2 Hz on 70 cm). It adds to this one: if it was set for the same error, "
                      "set it back to 0 (Ctrl+Shift+M shows it in Device Settings).")
                   .arg(vhf).arg(uhf));
  _rxTrim->setVisible((0 != vhf) || (0 != uhf));
  if (isVisible())
    fitHeight();
}

int
FrequencyTrimDialog::trim() const {
  return _trim->value();
}

void
FrequencyTrimDialog::fitHeight() {
  // A dialog does not take the height of wrapped labels into account by itself.
  layout()->activate();
  setMinimumHeight(layout()->totalHeightForWidth(width()));
}

void
FrequencyTrimDialog::showEvent(QShowEvent *event) {
  QDialog::showEvent(event);
  fitHeight();
}

void
FrequencyTrimDialog::keyPressEvent(QKeyEvent *event) {
  if ((Qt::Key_Return == event->key()) || (Qt::Key_Enter == event->key()))
    return;
  QDialog::keyPressEvent(event);
}

void
FrequencyTrimDialog::calculate() {
  _trim->setValue(newTrim(_stored, _nominal->value()*1e6, _measured->value()*1e6, _ppbPerStep));
  updateTexts();
}

QString
FrequencyTrimDialog::describe(int steps) const {
  if (0 == steps)
    return tr("0 (factory calibration)");
  double ppm = steps * _ppbPerStep / 1000;
  int hz = qRound(ppm * _nominal->value());
  QString sign = (steps > 0) ? "+" : "";
  return tr("%1 steps, about %2 ppm, %3 Hz at %4 MHz")
      .arg(sign + QString::number(steps), sign + QString::number(ppm, 'f', 2),
           sign + QString::number(hz), QString::number(_nominal->value(), 'f', 3));
}

void
FrequencyTrimDialog::updateTexts() {
  int error = qRound((_measured->value() - _nominal->value()) * 1e6);
  _error->setText(tr("%1%2 Hz").arg((error > 0) ? "+" : "").arg(error));
  _storedText->setText(describe(_stored));
  _newText->setText(describe(_trim->value()));
  bool unusual = qAbs(_trim->value() * _ppbPerStep / 1000) > UnusualPpm;
  _warning->setText(unusual ? tr("<b>More than %1 ppm is unusual.</b> Check both frequencies for "
                                 "typing errors.").arg(UnusualPpm) : QString());
  _write->setEnabled(_trim->value() != _stored);
  if (isVisible())
    fitHeight();
}

QString
FrequencyTrimDialog::run(const USBDeviceDescriptor &port, const QString &platform,
                         QWidget *parent) {
  double step = ppbPerStep(platform);
  QMap<QString, QString> onRadio; ErrorStack err;
  bool ok = runJob(parent, tr("Reading the radio settings..."), [&](const JobProgress &) {
    OpenRTXXModemInterface dev(port, err);
    if (! dev.isOpen())
      return false;
    bool res = dev.readSettings(onRadio, err);
    dev.close();
    return res;
  });
  if (! ok) {
    QMessageBox::critical(parent, tr("Cannot Read Settings"), err.format());
    return QString();
  }
  bool number = false;
  int stored = onRadio.value(TrimKey).toInt(&number);
  if ((! number) || (step <= 0)) {
    QMessageBox::information(parent, tr("Frequency Correction"),
                             tr("The firmware on this radio has no frequency correction, or its "
                                "step size is not known to qRTX. Update the firmware and qRTX."));
    return QString();
  }

  FrequencyTrimDialog dialog(OpenRTXXModemInterface::platformDisplayName(platform), stored, step,
                             parent);
  dialog.setRxTrim(onRadio.value("rx_trim_vhf").toInt(), onRadio.value("rx_trim_uhf").toInt());
  if (QDialog::Accepted != dialog.exec())
    return QString();

  int value = dialog.trim();
  ok = runJob(parent, tr("Writing the radio settings..."), [&](const JobProgress &) {
    OpenRTXXModemInterface dev(port, err);
    if (! dev.isOpen())
      return false;
    bool res = dev.writeSetting(TrimKey, QString::number(value), err);
    dev.close();
    return res;
  });
  if (! ok) {
    QMessageBox::critical(parent, tr("Cannot Write Settings"), err.format());
    return QString();
  }
  return tr("Frequency correction changed from %1 to %2 steps. Transmitting uses it from the next "
            "transmission, receiving after that or after a channel change.").arg(stored).arg(value);
}
