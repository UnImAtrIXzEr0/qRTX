#include "testreportdialog.hh"
#include "openrtx_xmodem.hh"
#include "jobrunner.hh"
#include "qrtxui.hh"
#include "config.h"
#include "build_info.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGridLayout>
#include <QComboBox>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QDialogButtonBox>
#include <QScrollArea>
#include <QMessageBox>
#include <QFileDialog>
#include <QClipboard>
#include <QGuiApplication>
#include <QSysInfo>
#include <QDateTime>
#include <QFile>
#include <QStandardPaths>

TestReportDialog::TestReportDialog(QWidget *parent)
  : QDialog(parent)
{
  setWindowTitle(tr("Create Test Report"));
  resize(680, 760);

  auto content = new QWidget();
  auto cl = new QVBoxLayout(content);
  cl->setSpacing(14);

  auto intro = new QLabel(
        tr("Tell us how the OpenRTX firmware works on your radio. qRTX asks the radio for its "
           "firmware and hardware info, its settings and live values, you add the model and what "
           "you tried. Copy the report "
           "into a \"Device report\" on the release page, or save it as a file. Nothing is "
           "written to the radio."));
  intro->setWordWrap(true);
  cl->addWidget(intro);

  // Radio
  auto radioCard = new Card(tr("Radio"), tr("Connect the radio, switch it on normally and read "
                                            "its identification."));
  _radioInfo = new QLabel(tr("Not read yet."));
  _radioInfo->setWordWrap(true);
  _radioInfo->setTextInteractionFlags(Qt::TextSelectableByMouse);
  _readHwInfo = new QCheckBox(tr("Include hardware info"));
  _readHwInfo->setToolTip(tr("Reads the hardware info register of the radio. The radio restarts "
                             "after reading. Calibration data is not included."));
  _readHwInfo->setChecked(true);
  _includePersonal = new QCheckBox(tr("Include callsign, locator and M17 text"));
  _includePersonal->setToolTip(tr("Reports are posted publicly. Without this, the settings in the "
                                  "report leave out what identifies you."));
  _includePersonal->setChecked(false);
  auto readButton = new QPushButton(tr("Read from Radio"));
  readButton->setObjectName("primary");
  connect(readButton, &QPushButton::clicked, this, &TestReportDialog::readRadio);
  radioCard->form()->addRow(tr("Firmware"), _radioInfo);
  auto readRow = new QHBoxLayout();
  readRow->addWidget(_readHwInfo);
  readRow->addStretch(1);
  readRow->addWidget(readButton);
  radioCard->form()->addRow(QString(), readRow);
  radioCard->form()->addRow(QString(), _includePersonal);

  _model = new QComboBox();
  _model->setEditable(true);
  _model->addItems({tr("Please select"), "TYT MD-UV380", "TYT MD-UV390", "Retevis RT3S"});
  _gps = new QComboBox();
  _gps->addItems({tr("Unknown"), tr("With GPS"), tr("Without GPS")});
  _band = new QLineEdit();
  _band->setPlaceholderText(tr("e.g. bought 2023 in Germany, label on the back says ..."));
  radioCard->form()->addRow(tr("Model (label)"), _model);
  radioCard->form()->addRow(tr("GPS"), _gps);
  radioCard->form()->addRow(tr("Details"), _band);
  cl->addWidget(radioCard);

  // Checklist
  auto checkCard = new Card(tr("What did you try?"), tr("Leave untested items as they are."));
  QStringList items = {
    tr("Boots, display and backlight"), tr("Keys, volume and channel knob"),
    tr("FM receive (incl. squelch, CTCSS)"), tr("FM transmit (incl. CTCSS, repeater shift)"),
    tr("M17 receive"), tr("M17 transmit (audio quality)"), tr("GPS position"),
    tr("Battery indicator and charging"), tr("Read and write the codeplug with qRTX"),
    tr("Device settings with qRTX") };
  for (const QString &item: items) {
    auto result = new QComboBox();
    result->addItems({tr("Not tested"), tr("Works"), tr("Problem (see notes)")});
    checkCard->form()->addRow(item, result);
    _checks.append({item, result});
  }
  cl->addWidget(checkCard);

  auto notesCard = new Card(tr("Notes"), tr("What went wrong, what you noticed, how to "
                                            "reproduce it."));
  _notes = new QPlainTextEdit();
  _notes->setMinimumHeight(110);
  notesCard->form()->addRow(_notes);
  cl->addWidget(notesCard);
  cl->addStretch(1);

  auto scroll = new QScrollArea();
  scroll->setWidget(content);
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);
  scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

  auto buttons = new QDialogButtonBox(QDialogButtonBox::Close);
  auto copy = buttons->addButton(tr("Copy Report"), QDialogButtonBox::ActionRole);
  auto save = buttons->addButton(tr("Save..."), QDialogButtonBox::ActionRole);
  connect(copy, &QPushButton::clicked, this, &TestReportDialog::copyReport);
  connect(save, &QPushButton::clicked, this, &TestReportDialog::saveReport);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

  auto layout = new QVBoxLayout(this);
  layout->addWidget(scroll, 1);
  layout->addWidget(buttons);
}

bool
TestReportDialog::isPersonalSetting(const QString &key) {
  return ("callsign" == key) || ("locator" == key) || ("meta_text" == key);
}

QString
TestReportDialog::printableText(const QByteArray &data) {
  QStringList runs; QString run;
  for (char c: data) {
    if ((c >= 0x20) && (c < 0x7f)) {
      run.append(QChar(c));
      continue;
    }
    if (run.trimmed().size() >= 3)
      runs.append(run.trimmed());
    run.clear();
  }
  if (run.trimmed().size() >= 3)
    runs.append(run.trimmed());
  return runs.join(" | ");
}

void
TestReportDialog::readRadio() {
  QList<USBDeviceDescriptor> ports = OpenRTXXModemInterface::detect();
  if (ports.isEmpty()) {
    QMessageBox::information(this, tr("No Radio Found"),
                             tr("No radio running OpenRTX was found. Switch it on normally and "
                                "connect it over USB."));
    return;
  }
  USBDeviceDescriptor port = ports.first();
  bool hw = _readHwInfo->isChecked();
  QString ident; QByteArray secRegs;
  QMap<QString, QString> settings; RadioStatus::Values status;
  ErrorStack err;
  bool ok = runJob(this, tr("Reading the radio..."), [&](const JobProgress &progress) {
    OpenRTXXModemInterface dev(port, err);
    if (! dev.isOpen())
      return false;
    // Only reads, and only from a radio that identifies itself as supported.
    if (! dev.verifyRadio(err))
      return false;
    ident = dev.identify();
    // Settings and live values first: reading the hardware info restarts the radio. Both are
    // optional, older firmware does not have them.
    if (dev.hasCapability("SET"))
      dev.readSettings(settings);
    if (dev.hasCapability("STAT"))
      dev.readStatus(status);
    bool res = true;
    if (hw) {
      QByteArray image;
      res = dev.readFlash(image, 4096, [&progress](int p) { progress(p, QString()); }, 10000,
                          err, &secRegs);
    }
    dev.close();
    return res;
  });
  if (! ident.isEmpty()) {
    _ident = ident;
    _settings = settings;
    _status = status;
  }
  // Third security register (0x3000): hardware info. The first two hold the calibration.
  if (secRegs.size() >= OpenRTXXModemInterface::SecRegSize)
    _hwInfo = secRegs.mid(512, 256);
  if (! ok) {
    QMessageBox::warning(this, tr("Cannot Read the Radio"), err.format());
  }
  QString text = _ident.isEmpty() ? tr("Not read.") : _ident;
  if (! _hwInfo.isEmpty())
    text += "\n" + tr("Hardware info: %1").arg(printableText(_hwInfo).isEmpty()
                                                ? tr("(no text)") : printableText(_hwInfo));
  _radioInfo->setText(text);
}

QString
TestReportDialog::report() const {
  QString r;
  r += "## Device report\n\n";
  r += QString("- **Radio (label):** %1\n").arg(0 == _model->currentIndex() ? "?" : _model->currentText());
  r += QString("- **GPS:** %1\n").arg(_gps->currentText());
  if (! _band->text().trimmed().isEmpty())
    r += QString("- **Details:** %1\n").arg(_band->text().trimmed());
  r += QString("- **Firmware:** `%1`\n").arg(_ident.isEmpty() ? QString("not read") : _ident);
  if (! _hwInfo.isEmpty())
    r += QString("- **Hardware info:** `%1`\n").arg(printableText(_hwInfo));
  r += QString("- **qRTX:** %1 (build %2), %3\n").arg(VERSION_STRING).arg(QRTX_BUILD_STRING)
      .arg(QSysInfo::prettyProductName());
  r += QString("- **Date:** %1\n\n").arg(QDateTime::currentDateTime().toString("yyyy-MM-dd"));

  r += "| Function | Result |\n|---|---|\n";
  for (const Check &c: _checks) {
    QString res = c.result->currentText();
    if (1 == c.result->currentIndex()) res = "✅ " + res;
    else if (2 == c.result->currentIndex()) res = "❌ " + res;
    r += QString("| %1 | %2 |\n").arg(c.title, res);
  }
  if (! _status.isEmpty()) {
    r += "\n### Live values\n\n| Value | Reading |\n|---|---|\n";
    for (const auto &kv: _status)
      r += QString("| %1 | %2 |\n").arg(RadioStatus::label(kv.first),
                                         RadioStatus::format(kv.first, kv.second));
  }
  if (! _settings.isEmpty()) {
    bool personal = _includePersonal->isChecked();
    r += "\n<details><summary>Radio settings</summary>\n\n```\n";
    for (auto it=_settings.constBegin(); it!=_settings.constEnd(); it++) {
      if (isPersonalSetting(it.key()) && (! personal))
        r += it.key() + "=(not included)\n";
      else
        r += it.key() + "=" + it.value() + "\n";
    }
    r += "```\n</details>\n";
  }
  QString notes = _notes->toPlainText().trimmed();
  r += "\n### Notes\n\n" + (notes.isEmpty() ? QString("-") : notes) + "\n";
  if (! _hwInfo.isEmpty()) {
    r += "\n<details><summary>Hardware info register (hex)</summary>\n\n```\n";
    for (int i=0; i<_hwInfo.size(); i+=32)
      r += _hwInfo.mid(i, 32).toHex(' ') + "\n";
    r += "```\n</details>\n";
  }
  return r;
}

void
TestReportDialog::copyReport() {
  QGuiApplication::clipboard()->setText(report());
  QMessageBox::information(this, tr("Report Copied"),
                           tr("The report is in the clipboard. Paste it into a new \"Device "
                              "report\" on the release page."));
}

void
TestReportDialog::saveReport() {
  QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
  QString name = QFileDialog::getSaveFileName(
        this, tr("Save Test Report"),
        dir + "/qrtx-test-report-" + QDateTime::currentDateTime().toString("yyyyMMdd") + ".md",
        tr("Markdown (*.md);;Text (*.txt)"));
  if (name.isEmpty())
    return;
  QFile file(name);
  if ((! file.open(QIODevice::WriteOnly | QIODevice::Text))
      || (file.write(report().toUtf8()) < 0)) {
    QMessageBox::critical(this, tr("Cannot Save"), file.errorString());
    return;
  }
}
