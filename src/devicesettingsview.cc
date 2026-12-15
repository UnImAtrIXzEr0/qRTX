#include "devicesettingsview.hh"
#include "qrtxui.hh"
#include "jobrunner.hh"
#include "settings.hh"
#include "openrtx_xmodem.hh"
#include "errorstack.hh"
#include <QLineEdit>
#include <QComboBox>
#include <QSlider>
#include <QCheckBox>
#include <QLabel>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QScrollArea>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpressionValidator>


static QComboBox *
combo(const QList<QPair<QString, int>> &items) {
  auto box = new QComboBox();
  for (auto item: items)
    box->addItem(item.first, item.second);
  return box;
}

static void
setComboValue(QComboBox *box, const QString &value) {
  int idx = box->findData(value.toInt());
  if (idx >= 0)
    box->setCurrentIndex(idx);
}

static QString
comboValue(QComboBox *box) {
  return QString::number(box->currentData().toInt());
}

static QWidget *
sliderRow(QSlider *slider, QLabel *value) {
  auto w = new QWidget();
  auto l = new QHBoxLayout(w);
  l->setContentsMargins(0, 0, 0, 0);
  l->addWidget(slider, 1);
  value->setMinimumWidth(44);
  value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
  l->addWidget(value);
  return w;
}


DeviceSettingsView::DeviceSettingsView(QWidget *parent)
  : QWidget(parent)
{
  auto outer = new QVBoxLayout(this);
  outer->setContentsMargins(0, 0, 0, 0);
  auto scroll = new QScrollArea();
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);
  scroll->setStyleSheet("QScrollArea { background: transparent; }");
  auto inner = new QWidget();
  inner->setStyleSheet("background: transparent;");
  auto grid = new QGridLayout(inner);
  grid->setContentsMargins(0, 0, 4, 0);
  grid->setSpacing(16);
  scroll->setWidget(inner);
  outer->addWidget(scroll);

  // The cards follow Settings on the radio (Display, Radio, M17, GPS, Time & Date, Accessibility)
  // and use its labels and values, so every field can be found on the radio under the same name.
  // The hint text explains what a field does.
  auto hint = [](QWidget *w, const QString &text) { w->setToolTip(text); return w; };
  auto onOff = [](QCheckBox *box) { box->setText(QString()); return box; };

  // Display
  auto display = new Card(tr("Display"));
  _brightness = new QSlider(Qt::Horizontal); _brightness->setRange(5, 100);
  _brightnessValue = new QLabel();
  connect(_brightness, &QSlider::valueChanged, this, [this](int v) {
    _brightnessValue->setText(QString::number(v)); });
  _standby = new QSlider(Qt::Horizontal); _standby->setRange(0, 100);
  _standbyValue = new QLabel();
  connect(_standby, &QSlider::valueChanged, this, [this](int v) {
    _standbyValue->setText(v ? QString::number(v) : tr("OFF")); });
  _timer = combo({{tr("OFF"), 0}, {tr("5 s"), 1}, {tr("10 s"), 2}, {tr("15 s"), 3}, {tr("20 s"), 4},
                  {tr("25 s"), 5}, {tr("30 s"), 6}, {tr("1 min"), 7}, {tr("2 min"), 8},
                  {tr("3 min"), 9}, {tr("4 min"), 10}, {tr("5 min"), 11}, {tr("15 min"), 12},
                  {tr("30 min"), 13}, {tr("45 min"), 14}, {tr("1 hour"), 15}});
  _battery = combo({{tr("OFF"), 0}, {tr("ON"), 1}});
  display->form()->addRow(tr("Brightness"), hint(sliderRow(_brightness, _brightnessValue),
                          tr("Backlight while the radio is in use.")));
  display->form()->addRow(tr("Standby Level"), hint(sliderRow(_standby, _standbyValue),
                          tr("Backlight after the Standby Timer, OFF switches it off.")));
  display->form()->addRow(tr("Standby Timer"), hint(_timer,
                          tr("Time without a key press before the backlight dims to the Standby Level.")));
  _standbyLed = onOff(new QCheckBox());
  display->form()->addRow(tr("Standby LED"), hint(_standbyLed,
                          tr("Short green LED flash every few seconds while the radio is idle.")));
  // Only firmware that reports "standby_led" has it: the row is shown once a value is known.
  _displayForm = display->form();
  _displayForm->setRowVisible(_standbyLed, false);
  display->form()->addRow(tr("Battery Icon"), hint(_battery,
                          tr("ON shows a battery icon, OFF the charge in percent.")));

  // Radio
  auto radio = new Card(tr("Radio"));
  _step = combo({{tr("12.5 kHz (default)"), 0}, {"1 kHz", 1}, {"5 kHz", 2}, {"6.25 kHz", 3},
                 {"10 kHz", 4}, {"12.5 kHz", 5}, {"15 kHz", 6}, {"20 kHz", 7}, {"25 kHz", 8},
                 {"50 kHz", 9}, {"100 kHz", 10}});
  _autoShift = combo({{"R1 EU", 0}, {"R2 US", 1}, {"R3 VK", 2}, {tr("OFF"), 3}});
  _txTimeout = combo({{tr("OFF"), 0}, {tr("30 s"), 1}, {tr("1 min"), 2}, {tr("2 min"), 3},
                      {tr("3 min"), 4}, {tr("5 min"), 5}, {tr("10 min"), 6}, {tr("15 min"), 7}});
  radio->form()->addRow(tr("Step"), hint(_step, tr("Frequency step of the VFO.")));
  radio->form()->addRow(tr("Auto Shift"), hint(_autoShift,
                        tr("Repeater offset set automatically from the band plan of the IARU "
                           "region (R1 Europe, R2 Americas, R3 Asia/Pacific) when a VFO "
                           "frequency is entered. OFF: offset only by hand.")));
  radio->form()->addRow(tr("TX Timeout"), hint(_txTimeout,
                        tr("Transmitting stops after this time.")));

  // M17
  auto m17 = new Card(tr("M17"));
  _callsign = new QLineEdit();
  _callsign->setMaxLength(9);
  _callsign->setPlaceholderText(tr("e.g. DB2OE"));
  _callsign->setValidator(new QRegularExpressionValidator(QRegularExpression("[A-Za-z0-9/.\\-]{0,9}"), _callsign));
  connect(_callsign, &QLineEdit::textEdited, this, [this](const QString &t) {
    int pos = _callsign->cursorPosition(); _callsign->setText(t.toUpper()); _callsign->setCursorPosition(pos);
  });
  _locator = new QLineEdit();
  _locator->setMaxLength(8);
  _locator->setPlaceholderText(tr("e.g. JO41ab"));
  _locator->setValidator(new QRegularExpressionValidator(QRegularExpression("([A-Ra-r]{2}([0-9]{2}([A-Xa-x]{2}([0-9]{2})?)?)?)?"), _locator));
  _sendLocator = onOff(new QCheckBox());
  _metaText = new QLineEdit();
  _metaText->setMaxLength(52);
  _metaText->setPlaceholderText(tr("e.g. Name, QTH (up to 52 characters)"));
  _metaText->setValidator(new QRegularExpressionValidator(QRegularExpression("[\\x20-\\x7e]{0,52}"), _metaText));
  _micGain = combo({{tr("Default"), 0}, {"4 (12dB)", 1}, {"8 (18dB)", 2}, {"16 (24dB)", 3},
                    {"24 (28dB)", 4}, {"32 (30dB)", 5}});
  _micFilter = onOff(new QCheckBox());
  _canRx = onOff(new QCheckBox());
  m17->form()->addRow(tr("Callsign"), hint(_callsign, tr("Sent with every M17 transmission.")));
  m17->form()->addRow(tr("Locator"), hint(_locator, tr("Maidenhead locator, 4, 6 or 8 characters.")));
  m17->form()->addRow(tr("Send Locator"), hint(_sendLocator,
                      tr("Sends the locator as position with every transmission (radios without GPS).")));
  m17->form()->addRow(tr("Meta Text"), hint(_metaText,
                      tr("Sent with every M17 transmission. Changes the current channel and the "
                         "VFO; memory channels keep the meta text of the codeplug.")));
  m17->form()->addRow(tr("Mic Gain"), hint(_micGain, tr("Microphone gain for M17.")));
  m17->form()->addRow(tr("Mic Filter"), hint(_micFilter,
                      tr("Voice band filter for the microphone (150 Hz to 3.2 kHz).")));
  m17->form()->addRow(tr("CAN RX Check"), hint(_canRx,
                      tr("Only play transmissions with the channel access number (CAN) of the channel.")));

  // GPS
  auto gps = new Card(tr("GPS"), tr("Only on radios with a GPS receiver."));
  _gps = onOff(new QCheckBox());
  _gpsTime = onOff(new QCheckBox());
  gps->form()->addRow(tr("GPS Enabled"), _gps);
  gps->form()->addRow(tr("GPS Set Time"), hint(_gpsTime, tr("Set the clock of the radio from GPS.")));

  // Time & Date
  auto time = new Card(tr("Time & Date"));
  _timeZoneBox = new QComboBox();
  for (int tz=-24; tz<=28; tz++) {
    int minutes = qAbs(tz)*30;
    _timeZoneBox->addItem(QString("UTC%1%2:%3").arg(tz<0 ? "-" : "+").arg(minutes/60)
                          .arg(minutes%60, 2, 10, QChar('0')), tz);
  }
  time->form()->addRow(tr("UTC Timezone"), _timeZoneBox);

  // Accessibility
  auto access = new Card(tr("Accessibility"));
  _voice = combo({{tr("OFF"), 0}, {tr("Beep"), 1}, {"1", 2}, {"2", 3}, {"3", 4}});
  _phonetic = onOff(new QCheckBox());
  _macroLatch = onOff(new QCheckBox());
  access->form()->addRow(tr("Voice"), hint(_voice, tr("Voice prompts: OFF, beeps only, or level 1 to 3.")));
  access->form()->addRow(tr("Phonetic"), hint(_phonetic, tr("Spell letters phonetically (Alpha, Bravo, ...).")));
  access->form()->addRow(tr("Macro Latch"), hint(_macroLatch,
                         tr("The macro menu (MONI) stays open after releasing the key.")));

  grid->addWidget(display, 0, 0);
  grid->addWidget(radio, 0, 1);
  grid->addWidget(m17, 1, 0, 2, 1);
  grid->addWidget(gps, 1, 1);
  grid->addWidget(time, 2, 1);
  grid->addWidget(access, 3, 0);
  grid->setColumnStretch(0, 1);
  grid->setColumnStretch(1, 1);
  grid->setRowStretch(4, 1);

  // Defaults of the firmware, then the last values.
  QMap<QString, QString> values = {
    {"callsign", ""}, {"locator", ""}, {"brightness", "100"}, {"standby", "0"}, {"timer", "6"},
    {"battery_icon", "0"}, {"timezone", "0"}, {"gps", "0"}, {"gps_time", "0"}, {"voice", "0"},
    {"phonetic", "0"}, {"macro_latch", "1"}, {"auto_shift", "0"}, {"step", "0"},
    {"tx_timeout", "0"}, {"m17_can_rx", "0"}, {"m17_mic_gain", "0"}, {"m17_mic_filter", "0"},
    {"m17_send_loc", "0"}, {"meta_text", ""} };
  Settings settings;
  settings.beginGroup("deviceSettings");
  foreach (QString key, settings.childKeys())
    values[key] = settings.value(key).toString();
  settings.endGroup();
  setValues(values);
}


QMap<QString, QString>
DeviceSettingsView::values() const {
  QMap<QString, QString> v = _other;
  v["callsign"] = _callsign->text().trimmed().toUpper();
  v["locator"] = _locator->text().trimmed();
  v["timezone"] = comboValue(_timeZoneBox);
  v["brightness"] = QString::number(_brightness->value());
  v["standby"] = QString::number(_standby->value());
  v["timer"] = comboValue(_timer);
  v["battery_icon"] = comboValue(_battery);
  v["step"] = comboValue(_step);
  v["auto_shift"] = comboValue(_autoShift);
  v["tx_timeout"] = comboValue(_txTimeout);
  v["m17_mic_gain"] = comboValue(_micGain);
  v["m17_mic_filter"] = _micFilter->isChecked() ? "1" : "0";
  v["m17_send_loc"] = _sendLocator->isChecked() ? "1" : "0";
  v["m17_can_rx"] = _canRx->isChecked() ? "1" : "0";
  v["meta_text"] = _metaText->text();
  v["voice"] = comboValue(_voice);
  v["phonetic"] = _phonetic->isChecked() ? "1" : "0";
  v["macro_latch"] = _macroLatch->isChecked() ? "1" : "0";
  v["gps"] = _gps->isChecked() ? "1" : "0";
  v["gps_time"] = _gpsTime->isChecked() ? "1" : "0";
  if (_hasStandbyLed)
    v["standby_led"] = _standbyLed->isChecked() ? "1" : "0";
  return v;
}

void
DeviceSettingsView::setValues(const QMap<QString, QString> &values) {
  for (auto it=values.begin(); it!=values.end(); it++)
    if (! shownKeys().contains(it.key()))
      _other[it.key()] = it.value();

  _callsign->setText(values.value("callsign"));
  _locator->setText(values.value("locator"));
  setComboValue(_timeZoneBox, values.value("timezone", "0"));
  _brightness->setValue(values.value("brightness", "100").toInt());
  _standby->setValue(values.value("standby", "0").toInt());
  emit _brightness->valueChanged(_brightness->value());
  emit _standby->valueChanged(_standby->value());
  setComboValue(_timer, values.value("timer", "6"));
  setComboValue(_battery, values.value("battery_icon", "0"));
  setComboValue(_step, values.value("step", "0"));
  setComboValue(_autoShift, values.value("auto_shift", "0"));
  setComboValue(_txTimeout, values.value("tx_timeout", "0"));
  setComboValue(_micGain, values.value("m17_mic_gain", "0"));
  _micFilter->setChecked("1" == values.value("m17_mic_filter"));
  _sendLocator->setChecked("1" == values.value("m17_send_loc"));
  _canRx->setChecked("1" == values.value("m17_can_rx"));
  _metaText->setText(values.value("meta_text"));
  setComboValue(_voice, values.value("voice", "0"));
  _phonetic->setChecked("1" == values.value("phonetic"));
  _macroLatch->setChecked("1" == values.value("macro_latch", "1"));
  _gps->setChecked("1" == values.value("gps"));
  _gpsTime->setChecked("1" == values.value("gps_time"));
  // Newer firmware only; read from a radio without it, the setting disappears again.
  _hasStandbyLed = values.contains("standby_led");
  _standbyLed->setChecked("0" != values.value("standby_led", "1"));
  _displayForm->setRowVisible(_standbyLed, _hasStandbyLed);
}

void
DeviceSettingsView::store() const {
  Settings settings;
  settings.beginGroup("deviceSettings");
  QMap<QString, QString> v = values();
  for (auto it=v.begin(); it!=v.end(); it++)
    settings.setValue(it.key(), it.value());
  if (! _hasStandbyLed)
    settings.remove("standby_led");
  settings.endGroup();
}

bool
DeviceSettingsView::findRadio(USBDeviceDescriptor &port) {
  QList<USBDeviceDescriptor> ports = OpenRTXXModemInterface::detect();
  if (ports.isEmpty()) {
    QMessageBox::information(this, tr("No Radio Found"),
                             tr("No radio running OpenRTX was found. Switch the radio on normally "
                                "and connect it over USB."));
    return false;
  }
  port = ports.first();
  QString ident;
  {
    ErrorStack err;
    OpenRTXXModemInterface dev(port, err);
    if (dev.isOpen()) {
      ident = dev.identify();
      dev.close();
    }
  }
  if (! ident.split(' ', Qt::SkipEmptyParts).contains("SET")) {
    QMessageBox::warning(this, tr("Firmware Too Old"),
                         tr("The firmware on the radio cannot exchange its settings over USB yet. "
                            "Update the firmware first.\n\nRadio: %1")
                         .arg(ident.isEmpty() ? tr("no answer") : ident));
    return false;
  }
  return true;
}

void
DeviceSettingsView::readFromRadio() {
  USBDeviceDescriptor port;
  if (! findRadio(port))
    return;
  QMap<QString, QString> read; ErrorStack err;
  bool ok = runJob(this, tr("Reading the radio settings..."), [&](const JobProgress &) {
    OpenRTXXModemInterface dev(port, err);
    if (! dev.isOpen())
      return false;
    bool res = dev.readSettings(read, err);
    dev.close();
    return res;
  });
  if (! ok) {
    QMessageBox::critical(this, tr("Cannot Read Settings"), err.format());
    return;
  }
  setValues(read);
  store();
  emit message(tr("Settings read from the radio."));
}

void
DeviceSettingsView::writeToRadio() {
  USBDeviceDescriptor port;
  if (! findRadio(port))
    return;
  store();

  // The page may show values that were never read from this radio (defaults, the last session,
  // another radio). So ask the radio what it holds now and change only what differs, after the
  // user has seen the list.
  QMap<QString, QString> onRadio; ErrorStack err;
  bool ok = runJob(this, tr("Reading the radio settings..."), [&](const JobProgress &) {
    OpenRTXXModemInterface dev(port, err);
    if (! dev.isOpen())
      return false;
    bool res = dev.readSettings(onRadio, err);
    dev.close();
    return res;
  });
  if (! ok) {
    QMessageBox::critical(this, tr("Cannot Write Settings"),
                          tr("The current settings could not be read from the radio, nothing was "
                             "written.\n\n%1").arg(err.format()));
    return;
  }

  QMap<QString, QString> changes = changedValues(values(), onRadio);
  if (changes.isEmpty()) {
    emit message(tr("The radio already has these settings, nothing was written."));
    return;
  }
  QStringList lines;
  for (auto it=changes.begin(); it!=changes.end(); it++)
    lines.append(tr("%1: %2 \u2192 %3").arg(it.key(), onRadio.value(it.key()).isEmpty()
                                            ? tr("(empty)") : onRadio.value(it.key()),
                                            it.value().isEmpty() ? tr("(empty)") : it.value()));
  QMessageBox confirm(QMessageBox::Question, tr("Write Settings"),
                      tr("Change %n setting(s) on the radio?", "", changes.size()),
                      QMessageBox::Cancel, this);
  confirm.setInformativeText(tr("Setting: on the radio now \u2192 new value\n\n%1\n\nAll other "
                                "settings of the radio stay as they are.").arg(lines.join("\n")));
  QPushButton *write = confirm.addButton(tr("Write"), QMessageBox::AcceptRole);
  confirm.setDefaultButton(write);
  confirm.exec();
  if (confirm.clickedButton() != write)
    return;

  QString failedKey;
  ok = runJob(this, tr("Writing the radio settings..."), [&](const JobProgress &progress) {
    OpenRTXXModemInterface dev(port, err);
    if (! dev.isOpen())
      return false;
    int i = 0;
    for (auto it=changes.begin(); it!=changes.end(); it++, i++) {
      progress(100*i/changes.size(), QString());
      if (! dev.writeSetting(it.key(), it.value(), err)) {
        failedKey = it.key();
        dev.close();
        return false;
      }
    }
    dev.close();
    return true;
  });
  if (! ok) {
    QMessageBox::critical(this, tr("Cannot Write Settings"),
                          failedKey.isEmpty() ? err.format()
                          : tr("Writing stopped at '%1'; the settings listed before it were "
                               "changed, the others were not.\n\n%2").arg(failedKey, err.format()));
    return;
  }
  emit message(tr("%n setting(s) written, the radio uses them right away.", "", changes.size()));
}

QMap<QString, QString>
DeviceSettingsView::changedValues(const QMap<QString, QString> &page,
                                  const QMap<QString, QString> &onRadio) {
  QMap<QString, QString> changes;
  for (auto it=page.begin(); it!=page.end(); it++) {
    // Only what the page shows and this firmware knows; an empty callsign means "leave as is".
    if ((! shownKeys().contains(it.key())) || (! onRadio.contains(it.key())))
      continue;
    if (("callsign" == it.key()) && it.value().isEmpty())
      continue;
    if (it.value() != onRadio.value(it.key()))
      changes[it.key()] = it.value();
  }
  return changes;
}

const QStringList &
DeviceSettingsView::shownKeys() {
  static const QStringList shown = {
    "callsign", "locator", "timezone", "brightness", "standby", "timer", "battery_icon", "step",
    "auto_shift", "tx_timeout", "m17_mic_gain", "m17_mic_filter", "m17_send_loc", "m17_can_rx",
    "voice", "phonetic", "macro_latch", "gps", "gps_time", "meta_text", "standby_led" };
  return shown;
}
