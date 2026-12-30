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
#include <QSpinBox>
#include <QLabel>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QScrollArea>
#include <QMessageBox>
#include <QPushButton>
#include <QFileDialog>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QDateTime>
#include "settingsprofile.hh"
#include "frequencytrimdialog.hh"
#include <QRegularExpressionValidator>
#include <QShortcut>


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

/** Value of the widget of a setting, as the radio stores it. */
static QString
widgetValue(QWidget *w) {
  if (auto box = qobject_cast<QCheckBox *>(w))
    return box->isChecked() ? "1" : "0";
  if (auto box = qobject_cast<QComboBox *>(w))
    return comboValue(box);
  if (auto spin = qobject_cast<QSpinBox *>(w))
    return QString::number(spin->value());
  if (auto edit = qobject_cast<QLineEdit *>(w))
    return edit->text();
  return QString();
}

static void
setWidgetValue(QWidget *w, const QString &value) {
  if (auto box = qobject_cast<QCheckBox *>(w))
    box->setChecked("0" != value);
  else if (auto box = qobject_cast<QComboBox *>(w))
    setComboValue(box, value);
  else if (auto spin = qobject_cast<QSpinBox *>(w))
    spin->setValue(value.toInt());
  else if (auto edit = qobject_cast<QLineEdit *>(w))
    edit->setText(value);
}

/** Settings with a microphone gain. */
static bool
isMicGain(const QString &key) {
  return ("fm_mic_att_nfm" == key) || ("fm_mic_att_fm" == key) || ("m17_mic_db" == key);
}

/** A microphone gain relative to the default, as on the radio. */
static QString
relativeGain(const QString &key, int def, int value) {
  int db = ("m17_mic_db" == key) ? (value ? value-def : 0) : def-value;
  return QString("%1%2 dB").arg(db>0 ? "+" : "").arg(db);
}

/** Fills the box of a microphone gain and selects @c value. FM gains are attenuations in dB, the M17
 * gain is in dB with 0 for the default.
 *
 * Firmware that reports its defaults shows the gains relative to them: 0 dB is the default, up to
 * 6 dB more or less. A value out of this range is listed as well. For older firmware, without
 * @c defaultValue, the items are the values of its menu. @c lowest is the lowest attenuation the radio
 * can use, empty if it did not report one. */
static void
fillMicGain(QComboBox *box, const QString &key, const QString &defaultValue, const QString &lowest,
            const QString &value) {
  const bool m17 = ("m17_mic_db" == key);
  const int range = 6, min = m17 ? 6 : lowest.toInt(), max = m17 ? 42 : 15;
  box->clear();

  if (defaultValue.isEmpty()) {
    if (m17)
      box->addItem(DeviceSettingsView::tr("Default"), 0);
    for (int v=min; v<=max; v++)
      box->addItem(QString("%1 dB").arg(m17 ? v : -v), v);
    setComboValue(box, value);
    return;
  }

  const int def = defaultValue.toInt(), current = value.toInt();
  auto add = [box, &key, def](int index, int v) {
    box->insertItem(index, relativeGain(key, def, v), v);
  };
  for (int db=range; db>=-range; db--) {
    int v = m17 ? def+db : def-db;
    if (0 == db)
      add(box->count(), m17 ? 0 : def);
    else if ((v >= min) && (v <= max))
      add(box->count(), v);
  }
  if (0 > box->findData(current))
    add((m17 ? current > def : current < def) ? 0 : box->count(), current);
  setComboValue(box, value);
}

/** Marks the item with the default value, an empty value removes the mark. */
static void
markDefault(QComboBox *box, const QString &value) {
  const int LabelRole = Qt::UserRole + 1;  // text without the mark
  for (int i=0; i<box->count(); i++) {
    if (! box->itemData(i, LabelRole).isValid())
      box->setItemData(i, box->itemText(i), LabelRole);
    QString label = box->itemData(i, LabelRole).toString();
    bool isDefault = (! value.isEmpty()) && (box->itemData(i).toInt() == value.toInt());
    box->setItemText(i, isDefault ? DeviceSettingsView::tr("%1 (default)").arg(label) : label);
  }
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

  // The cards follow Settings on the radio (Display, Radio, M17, FM, GPS, Time & Date, Sound & Keys)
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
  _battery = combo({{tr("Percent"), 0}, {tr("Icon"), 1}});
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
                          tr("Percent shows the charge in percent, Icon a battery icon, Icon + No. "
                             "an icon with the percentage inside.")));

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
  _radioForm = radio->form();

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
  _m17Form = m17->form();
  m17->form()->addRow(tr("CAN RX Check"), hint(_canRx,
                      tr("Only play transmissions with the channel access number (CAN) of the channel.")));

  // GPS
  auto gps = new Card(tr("GPS"), tr("Only on radios with a GPS receiver."));
  _gps = onOff(new QCheckBox());
  _gpsTime = onOff(new QCheckBox());
  gps->form()->addRow(tr("GPS Enabled"), _gps);
  gps->form()->addRow(tr("GPS Set Time"), hint(_gpsTime, tr("Set the clock of the radio from GPS.")));

  _gpsCard = gps;

  // Time & Date
  auto time = new Card(tr("Time & Date"));
  _timeZoneBox = new QComboBox();
  for (int tz=-24; tz<=28; tz++) {
    int minutes = qAbs(tz)*30;
    _timeZoneBox->addItem(QString("UTC%1%2:%3").arg(tz<0 ? "-" : "+").arg(minutes/60)
                          .arg(minutes%60, 2, 10, QChar('0')), tz);
  }
  time->form()->addRow(tr("UTC Timezone"), _timeZoneBox);

  // Sound & Keys, Accessibility on firmware up to 1.0.0-beta.5
  auto access = new Card(tr("Sound & Keys"));
  _voice = combo({{tr("OFF"), 0}, {tr("Beep"), 1}, {"1", 2}, {"2", 3}, {"3", 4}});
  _phonetic = onOff(new QCheckBox());
  _macroLatch = onOff(new QCheckBox());
  access->form()->addRow(tr("Voice"), hint(_voice, tr("Voice prompts: OFF, beeps only, or level 1 to 3.")));
  access->form()->addRow(tr("Phonetic"), hint(_phonetic, tr("Spell letters phonetically (Alpha, Bravo, ...).")));
  access->form()->addRow(tr("Macro Latch"), hint(_macroLatch,
                         tr("The macro menu (MONI) stays open after releasing the key.")));

  // Audio (Settings > Audio > Microphone / Speaker on newer firmware). The rows appear only for
  // the settings the radio reports, with the labels and values of the radio menu.
  auto dbItems = [](int from, int to, int sign, bool plus) {
    QList<QPair<QString, int>> items;
    for (int v=from; v<=to; v++) {
      int db = sign*v;
      items.append({QString("%1%2 dB").arg((plus && db>0) ? "+" : "").arg(db), v});
    }
    return items;
  };
  QList<QPair<QString, int>> eq;
  for (int v=0; v<=12; v++)
    eq.append({QString("%1%2 dB").arg(v>6 ? "+" : "").arg(v-6), v});
  QList<QPair<QString, int>> compPoint, agcLevel;
  for (int v=0; v<=15; v++) compPoint.append({QString::number(v), v});
  for (int v=0; v<=7; v++) agcLevel.append({QString::number(v+1), v});

  _micCard = new Card(tr("Microphone"), tr("Settings > Audio > Microphone on the radio."));
  _spkCard = new Card(tr("Speaker"), tr("Settings > Audio > Speaker on the radio."));
  _micFilterAudio = onOff(new QCheckBox());
  connect(_micFilterAudio, &QCheckBox::toggled, _micFilter, &QCheckBox::setChecked);
  connect(_micFilter, &QCheckBox::toggled, _micFilterAudio, &QCheckBox::setChecked);
  auto addAudio = [&](Card *card, const QString &key, const QString &label, QWidget *w,
                      const QString &tip) {
    card->form()->addRow(label, hint(w, tip));
    card->form()->setRowVisible(w, false);
    _audio[key] = w;
    _audioForm[key] = card->form();
  };
  addAudio(_micCard, "fm_mic_att_nfm", tr("Gain NFM"), new QComboBox(),
           tr("Microphone gain for FM on 12.5 kHz channels. 0 dB is the default on newer firmware."));
  addAudio(_micCard, "fm_mic_att_fm", tr("Gain FM"), new QComboBox(),
           tr("Microphone gain for FM on 25 kHz channels. 0 dB is the default on newer firmware."));
  addAudio(_micCard, "m17_mic_db", tr("Gain M17"), new QComboBox(),
           tr("Microphone gain for M17. 0 dB is the default on newer firmware."));
  _micCard->form()->addRow(tr("Filter M17"), hint(_micFilterAudio,
                           tr("Voice band filter for the microphone (150 Hz to 3.2 kHz).")));
  _micCard->form()->setRowVisible(_micFilterAudio, false);
  addAudio(_micCard, "m17_tx_bass", tr("Bass M17"), combo(eq), tr("Bass of the M17 transmission."));
  addAudio(_micCard, "m17_tx_treble", tr("Treble M17"), combo(eq),
           tr("Treble of the M17 transmission."));
  addAudio(_micCard, "fm_preemph", tr("Pre-emph"),
           combo({{tr("single"), 1}, {tr("OFF"), 2}}),
           tr("FM pre-emphasis: treble boost when transmitting, single is the default."));
  addAudio(_micCard, "fm_compressor", tr("Compressor"), onOff(new QCheckBox()),
           tr("2:1 compressor for FM transmissions."));
  addAudio(_micCard, "fm_comp_point", tr("Comp Point"), combo(compPoint),
           tr("Level at which the FM compressor starts."));
  addAudio(_micCard, "fm_mic_agc", tr("Mic AGC"), onOff(new QCheckBox()),
           tr("Automatic microphone level for FM."));
  addAudio(_micCard, "fm_agc_level", tr("AGC Level"), combo(agcLevel),
           tr("Target level of the FM microphone AGC."));
  _micReset = new QPushButton(tr("Set to Defaults"));
  _micCard->form()->addRow(QString(), hint(_micReset,
                           tr("Sets all values of this card to the defaults of the firmware. The "
                              "radio changes only after Write to Radio.")));
  _micCard->form()->setRowVisible(_micReset, false);
  connect(_micReset, &QPushButton::clicked, this, &DeviceSettingsView::resetMicrophone);
  addAudio(_spkCard, "m17_rx_level", tr("Level M17"), combo(dbItems(0, 15, 1, true)),
           tr("Volume of received M17 audio."));
  addAudio(_spkCard, "m17_rx_bass", tr("Bass M17"), combo(eq), tr("Bass of received M17 audio."));
  addAudio(_spkCard, "m17_rx_treble", tr("Treble M17"), combo(eq),
           tr("Treble of received M17 audio."));
  addAudio(_spkCard, "fm_deemph", tr("De-emph"), onOff(new QCheckBox()),
           tr("FM de-emphasis of received audio."));
  // Settings > FM > Tail Elim. (Settings > Radio on firmware up to 1.0.0-beta.5): CTCSS phase shift
  // at the end of a transmission.
  _fmCard = new Card(tr("FM"));
  auto tail = combo({{tr("OFF"), 0}, {QString::fromUtf8("120\u00b0"), 1},
                     {QString::fromUtf8("180\u00b0"), 2}, {QString::fromUtf8("240\u00b0"), 3}});
  _fmCard->form()->addRow(tr("Tail Elim."), hint(tail,
                     tr("CTCSS tail elimination: phase shift of the tone at the end of a "
                        "transmission, so repeaters and radios close the squelch without a "
                        "noise burst. OFF: no phase shift.")));
  _fmCard->form()->setRowVisible(tail, false);
  _audio["ctcss_tail"] = tail;
  _audioForm["ctcss_tail"] = _fmCard->form();
  for (int i=1; i<=4; i++) {
    auto mem = new QLineEdit();
    mem->setMaxLength(16);
    mem->setValidator(new QRegularExpressionValidator(
                        QRegularExpression("[0-9A-Da-d*#]{0,16}"), mem));
    connect(mem, &QLineEdit::textEdited, this, [mem](const QString &t) {
      int pos = mem->cursorPosition(); mem->setText(t.toUpper()); mem->setCursorPosition(pos);
    });
    _fmCard->form()->addRow(tr("DTMF Mem %1").arg(i), hint(mem,
                       tr("DTMF sequence sent in FM with PTT + MACRO + %1: 0 to 9, A to D, * and #, up "
                          "to 16 characters.").arg(i)));
    _fmCard->form()->setRowVisible(mem, false);
    _audio[QString("dtmf%1").arg(i)] = mem;
    _audioForm[QString("dtmf%1").arg(i)] = _fmCard->form();
  }
  // M17 TX carrier correction (USB only, no menu on the radio): two-point modulation offset of the
  // M17 carrier against FM, 10 Hz per step. Set with the test bench (M17 centre vs. FM carrier).
  QList<QPair<QString, int>> dcItems;
  for (int i=-64; i<=63; i++)
    dcItems.append({(0 == i) ? tr("0 Hz (none)")
                             : QString("%1%2 Hz").arg((i > 0) ? "+" : "").arg(i*10), i});
  auto m17Dc = combo(dcItems);
  _radioForm->addRow(tr("M17 Carrier Trim"), hint(m17Dc,
                     tr("Moves the M17 carrier against the FM carrier in 10 Hz steps (two-point "
                        "modulation). Set it only after measuring the M17 centre frequency, e.g. "
                        "with an SDR; 0 is no correction.")));
  _radioForm->setRowVisible(m17Dc, false);
  _audio["m17_dc"] = m17Dc;
  _audioForm["m17_dc"] = _radioForm;
  // Reference oscillator correction: belongs to one radio, so it has its own dialog and is
  // neither a value of this page nor of the profiles.
  auto refTrim = new QPushButton(tr("Correct..."));
  _radioForm->addRow(tr("Frequency"), hint(refTrim,
                     tr("Service: corrects the frequency of the connected radio for receiving and "
                        "transmitting, on top of the factory calibration. Needs a measuring "
                        "device.")));
  connect(refTrim, &QPushButton::clicked, this, &DeviceSettingsView::correctFrequency);
  // CTCSS hold time and receive correction per band (USB only, MD-UV3x0).
  auto addSpin = [&](const QString &key, const QString &label, int from, int to, int step,
                     const QString &suffix, const QString &tip) {
    auto spin = new QSpinBox();
    spin->setRange(from, to);
    spin->setSingleStep(step);
    spin->setSuffix(suffix);
    _radioForm->addRow(label, hint(spin, tip));
    _radioForm->setRowVisible(spin, false);
    _audio[key] = spin;
    _audioForm[key] = _radioForm;
  };
  addSpin("ctcss_hold", tr("CTCSS Hold"), 0, 1000, 50, tr(" ms"),
          tr("FM with receive CTCSS: keeps the audio open for this time when the tone drops out "
             "briefly, e.g. on a weak signal. 0: no hold time."));
  QString rxTrimTip = tr("Moves the receive frequency on this band, for transmissions that are off "
                         "center in the receive filter. Use it only after measuring; 0 is no "
                         "correction. Ctrl+Shift+M hides this row.");
  addSpin("rx_trim_vhf", tr("RX Trim 2 m"), -4000, 4000, 50, tr(" Hz"), rxTrimTip);
  addSpin("rx_trim_uhf", tr("RX Trim 70 cm"), -4000, 4000, 50, tr(" Hz"), rxTrimTip);
  // Path of M17 through the radio (USB only, no menu on the radio). Hidden: for testing, a normal
  // user should not have to decide this.
  auto m17Chip = combo({{tr("Analog"), 0}, {tr("Baseband chip"), 1}});
  _radioForm->addRow(tr("M17 Modem"), hint(m17Chip,
                     tr("Analog: M17 goes through the analog audio paths of the radio. Baseband "
                        "chip: the modem of the HR_C6000 sends and receives M17 (MD-380/390: the "
                        "HR_C5000, only sends). Ctrl+Shift+M hides this row.")));
  _radioForm->setRowVisible(m17Chip, false);
  _audio["m17_chip"] = m17Chip;
  _audioForm["m17_chip"] = _radioForm;
  auto m17ChipMic = combo({{tr("Analog"), 0}, {tr("Baseband chip"), 1}});
  _radioForm->addRow(tr("M17 Microphone"), hint(m17ChipMic,
                     tr("Only with M17 Modem set to the baseband chip. Baseband chip: the microphone "
                        "goes through the codec of that chip, no hardware modification needed. "
                        "Analog: through the modified microphone path. Ctrl+Shift+M hides this "
                        "row.")));
  _radioForm->setRowVisible(m17ChipMic, false);
  _audio["m17_chip_mic"] = m17ChipMic;
  _audioForm["m17_chip_mic"] = _radioForm;
  auto m17TxEq = onOff(new QCheckBox());
  _radioForm->addRow(tr("M17 TX Equalizer"), hint(m17TxEq,
                     tr("Corrects the low frequencies of the analog M17 transmit path. No effect "
                        "with the modem of the baseband chip. Ctrl+Shift+M hides this row.")));
  _radioForm->setRowVisible(m17TxEq, false);
  _audio["m17_tx_eq"] = m17TxEq;
  _audioForm["m17_tx_eq"] = _radioForm;
  // Settings > M17 > Refl. Dest: a reflector as destination for one transmission only.
  auto reflDest = combo({{tr("Keep"), 0}, {tr("1 Over"), 1}});
  _m17Form->addRow(tr("Refl. Dest"), hint(reflDest,
                   tr("1 Over: a reflector as destination applies to one transmission, which links "
                      "the repeater or hotspot to it, then the radio goes back to ALL. Keep: the "
                      "reflector stays the destination.")));
  _m17Form->setRowVisible(reflDest, false);
  _audio["m17_refl_once"] = reflDest;
  _audioForm["m17_refl_once"] = _m17Form;
  auto showHidden = new QShortcut(QKeySequence("Ctrl+Shift+M"), this);
  showHidden->setContext(Qt::WindowShortcut);
  connect(showHidden, &QShortcut::activated, this, &DeviceSettingsView::toggleHiddenRows);
  _micCard->setVisible(false);
  _spkCard->setVisible(false);
  _fmCard->setVisible(false);
  // Settings the radio describes and this version of qRTX has no row for, see setDescriptions().
  _moreCard = new Card(tr("More Settings"), tr("Settings of the firmware this version of qRTX does "
                                               "not know yet, with the names of the radio."));
  _moreCard->setVisible(false);

  grid->addWidget(display, 0, 0);
  grid->addWidget(radio, 0, 1);
  grid->addWidget(m17, 1, 0, 2, 1);
  grid->addWidget(gps, 1, 1);
  grid->addWidget(time, 2, 1);
  grid->addWidget(access, 3, 0);
  grid->addWidget(_micCard, 3, 1, 3, 1);
  grid->addWidget(_spkCard, 4, 0);
  grid->addWidget(_fmCard, 5, 0);
  grid->setColumnStretch(0, 1);
  grid->setColumnStretch(1, 1);
  grid->addWidget(_moreCard, 6, 0);
  grid->setRowStretch(7, 1);

  // Defaults of the firmware, then the last values.
  QMap<QString, QString> values = {
    {"callsign", ""}, {"locator", ""}, {"brightness", "100"}, {"standby", "0"}, {"timer", "6"},
    {"battery_icon", "0"}, {"timezone", "0"}, {"voice", "0"},
    {"phonetic", "0"}, {"macro_latch", "1"}, {"auto_shift", "0"}, {"step", "0"},
    {"tx_timeout", "4"}, {"m17_can_rx", "0"}, {"m17_mic_gain", "0"}, {"m17_mic_filter", "0"},
    {"m17_send_loc", "0"}, {"meta_text", ""} };
  Settings settings;
  settings.beginGroup("deviceSettings");
  foreach (QString key, settings.childKeys())
    values[key] = settings.value(key).toString();
  settings.endGroup();
  _showHidden = settings.value("deviceSettingsHiddenRow", false).toBool();
  QMap<QString, QString> defaults;
  settings.beginGroup("deviceDefaults");
  foreach (QString key, settings.childKeys())
    defaults[key] = settings.value(key).toString();
  settings.endGroup();
  setDefaults(defaults);
  setValues(values);
  _unedited = this->values();
}

void
DeviceSettingsView::toggleHiddenRows() {
  _showHidden = ! _showHidden;
  Settings().setValue("deviceSettingsHiddenRow", _showHidden);
  bool present = false;
  foreach (QString key, hiddenKeys()) {
    bool known = _audioPresent.contains(key);
    _audioForm[key]->setRowVisible(_audio[key], _showHidden && known);
    present = present || known;
  }
  if (! _showHidden)
    emit message(tr("Expert settings hidden."));
  else if (present)
    emit message(tr("Expert settings shown in the Radio card."));
  else
    emit message(tr("Expert settings: press Read from Radio first, the firmware must support them."));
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
  v["battery_icon"] = (0 == _battery->currentData().toInt()) ? "0" : "1";
  if (_hasBatteryNum)
    v["battery_num"] = (2 == _battery->currentData().toInt()) ? "1" : "0";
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
  if (_hasGps) {
    v["gps"] = _gps->isChecked() ? "1" : "0";
    v["gps_time"] = _gpsTime->isChecked() ? "1" : "0";
  }
  if (_hasStandbyLed)
    v["standby_led"] = _standbyLed->isChecked() ? "1" : "0";
  foreach (QString key, _audioPresent)
    v[key] = widgetValue(_audio[key]);
  for (auto it=_more.begin(); it!=_more.end(); it++)
    if (_other.contains(it.key()))
      v[it.key()] = widgetValue(it.value());
  return v;
}

void
DeviceSettingsView::setValues(const QMap<QString, QString> &newValues) {
  const QMap<QString, QString> values = normalized(newValues);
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
  // The percentage inside the icon: firmware after 1.0.0-beta.5 only.
  _hasBatteryNum = values.contains("battery_num");
  const int withNumber = _battery->findData(2);
  if (_hasBatteryNum && (0 > withNumber))
    _battery->addItem(tr("Icon + No."), 2);
  else if ((! _hasBatteryNum) && (0 <= withNumber))
    _battery->removeItem(withNumber);
  const bool icon = ("0" != values.value("battery_icon", "0"));
  setComboValue(_battery, (icon && ("1" == values.value("battery_num"))) ? "2" : (icon ? "1" : "0"));
  setComboValue(_step, values.value("step", "0"));
  setComboValue(_autoShift, values.value("auto_shift", "0"));
  setComboValue(_txTimeout, values.value("tx_timeout", "4"));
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
  // Not reported by a radio without a GPS receiver (e.g. the DM-1701): hide the card.
  _hasGps = values.contains("gps");
  _gpsCard->setVisible(_hasGps);
  // Newer firmware only; read from a radio without it, the setting disappears again.
  _hasStandbyLed = values.contains("standby_led");
  _standbyLed->setChecked("0" != values.value("standby_led", "1"));
  _displayForm->setRowVisible(_standbyLed, _hasStandbyLed);

  // Settings > Audio of newer firmware: rows only for the keys the radio reports.
  _audioPresent.clear();
  foreach (QString key, audioKeys()) {
    bool present = values.contains(key);
    if (present) {
      _audioPresent.append(key);
      QWidget *w = _audio[key];
      if (auto box = qobject_cast<QCheckBox *>(w))
        box->setChecked("0" != values.value(key));
      else if (isMicGain(key))
        fillMicGain(qobject_cast<QComboBox *>(w), key, _defaults.value(key),
                    _defaults.value(key + "_min"), values.value(key));
      else if (auto box = qobject_cast<QComboBox *>(w))
        setComboValue(box, values.value(key));
      else
        setWidgetValue(w, values.value(key));
    }
    _audioForm[key]->setRowVisible(_audio[key], present && (_showHidden || (! hiddenKeys().contains(key))));
  }
  bool more = false;
  for (auto it=_more.begin(); it!=_more.end(); it++) {
    const bool present = values.contains(it.key());
    if (present)
      setWidgetValue(it.value(), values.value(it.key()));
    _moreCard->form()->setRowVisible(it.value(), present);
    more = more || present;
  }
  _moreCard->setVisible(more);
  // Firmware with "m17_mic_db" has Gain M17 and Filter M17 in Settings > Audio > Microphone;
  // older firmware has Mic Gain and Mic Filter in Settings > M17.
  bool audioMenu = values.contains("m17_mic_db");
  _m17Form->setRowVisible(_micGain, ! audioMenu);
  _m17Form->setRowVisible(_micFilter, ! audioMenu);
  _micCard->form()->setRowVisible(_micFilterAudio, audioMenu);
  bool mic = audioMenu, spk = false, fm = false;
  foreach (QString key, _audioPresent)
    if (_audioForm[key] == _micCard->form())
      mic = true;
    else if (_audioForm[key] == _spkCard->form())
      spk = true;
    else if (_audioForm[key] == _fmCard->form())
      fm = true;
  _micCard->setVisible(mic);
  _spkCard->setVisible(spk);
  _fmCard->setVisible(fm);
}

QMap<QString, QString>
DeviceSettingsView::normalized(const QMap<QString, QString> &values) const {
  QMap<QString, QString> res = values;
  if (res.contains("m17_mic_db") && (res["m17_mic_db"] == _defaults.value("m17_mic_db")))
    res["m17_mic_db"] = "0";
  // The radio uses its lowest attenuation for anything below it.
  foreach (QString key, QStringList({"fm_mic_att_nfm", "fm_mic_att_fm"})) {
    QString lowest = _defaults.value(key + "_min");
    if (res.contains(key) && (res[key].toInt() < lowest.toInt()))
      res[key] = lowest;
  }
  // The radio only has on and off left, a "double" stored by an older firmware counts as on.
  if ("0" == res.value("fm_preemph"))
    res["fm_preemph"] = "1";
  // Without the icon there is no percentage inside it.
  if (res.contains("battery_num") && ("0" == res.value("battery_icon")))
    res["battery_num"] = "0";
  for (int i=1; i<=4; i++) {
    const QString key = QString("dtmf%1").arg(i);
    if (res.contains(key))
      res[key] = res[key].toUpper();
  }
  return res;
}

QString
DeviceSettingsView::changeText(const QString &key, const QString &from, const QString &to) const {
  QString name = key;
  auto text = [&](const QString &value) {
    if (value.isEmpty())
      return tr("(empty)");
    if (isMicGain(key) && _defaults.contains(key))
      return relativeGain(key, _defaults[key].toInt(), value.toInt());
    auto box = qobject_cast<QComboBox *>(_audio.value(key));
    int i = box ? box->findData(value.toInt()) : -1;
    return (0 <= i) ? box->itemText(i) : value;
  };
  if (qobject_cast<QComboBox *>(_audio.value(key)) || qobject_cast<QLineEdit *>(_audio.value(key)))
    if (auto label = qobject_cast<QLabel *>(_audioForm[key]->labelForField(_audio[key])))
      name = QString("%1 (%2)").arg(label->text(), key);
  if (_more.contains(key)) {
    if (auto label = qobject_cast<QLabel *>(_moreCard->form()->labelForField(_more[key])))
      name = QString("%1 (%2)").arg(label->text(), key);
  }
  return tr("%1: %2 \u2192 %3").arg(name, text(from), text(to));
}

void
DeviceSettingsView::setDefaults(const QMap<QString, QString> &defaults) {
  _defaults = defaults;
  for (auto it=_audio.begin(); it!=_audio.end(); it++) {
    auto box = qobject_cast<QComboBox *>(it.value());
    if ((! box) || (_audioForm[it.key()] != _micCard->form()))
      continue;
    if (isMicGain(it.key())) {
      QMap<QString, QString> value = normalized({{it.key(), comboValue(box)}});
      fillMicGain(box, it.key(), _defaults.value(it.key()), _defaults.value(it.key() + "_min"),
                  value.value(it.key()));
    } else
      markDefault(box, _defaults.value(it.key()));
  }
  _micCard->form()->setRowVisible(_micReset, ! _defaults.isEmpty());
}

void
DeviceSettingsView::setDescriptions(const QMap<QString, QString> &descriptions) {
  foreach (QWidget *w, _more)
    _moreCard->form()->removeRow(w);
  _more.clear();
  _moreCard->setVisible(false);
  for (auto it=descriptions.begin(); it!=descriptions.end(); it++) {
    // The frequency trim has its own dialog.
    if (shownKeys().contains(it.key()) || ("ref_trim" == it.key()))
      continue;
    // "kind,scope,min,max,label"
    const QStringList fields = it.value().split(',');
    if (5 > fields.size())
      continue;
    const int min = fields[2].toInt(), max = fields[3].toInt();
    QWidget *w = nullptr;
    if ("bool" == fields[0]) {
      w = new QCheckBox();
    } else if ("int" == fields[0]) {
      auto spin = new QSpinBox();
      spin->setRange(min, max);
      w = spin;
    } else if ("text" == fields[0]) {
      auto edit = new QLineEdit();
      edit->setMaxLength(max);
      w = edit;
    } else
      continue;
    QString tip = it.key();
    if ("int" == fields[0])
      tip += QString(" (%1 ... %2)").arg(min).arg(max);
    if ("fm" == fields[1])
      tip += ", FM";
    else if ("m17" == fields[1])
      tip += ", M17";
    w->setObjectName(it.key());
    w->setToolTip(tip);
    _moreCard->form()->addRow(QStringList(fields.mid(4)).join(','), w);
    _moreCard->form()->setRowVisible(w, false);
    _more[it.key()] = w;
  }
}

QStringList
DeviceSettingsView::pageKeys() const {
  return shownKeys() + _more.keys();
}

void
DeviceSettingsView::resetMicrophone() {
  foreach (QString key, _audioPresent) {
    if ((_audioForm[key] != _micCard->form()) || (! _defaults.contains(key)))
      continue;
    if (auto box = qobject_cast<QCheckBox *>(_audio[key]))
      box->setChecked("0" != _defaults[key]);
    else if (auto box = qobject_cast<QComboBox *>(_audio[key]))
      setComboValue(box, ("m17_mic_db" == key) ? "0" : _defaults[key]);
  }
  if (_defaults.contains("m17_mic_filter"))
    _micFilter->setChecked("1" == _defaults["m17_mic_filter"]);
  emit message(tr("Microphone set to the defaults. Press Write to Radio to use them."));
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
  if (! _hasBatteryNum)
    settings.remove("battery_num");
  if (! _hasGps) {
    settings.remove("gps");
    settings.remove("gps_time");
  }
  foreach (QString key, audioKeys())
    if (! _audioPresent.contains(key))
      settings.remove(key);
  settings.endGroup();
  settings.remove("deviceDefaults");
  settings.beginGroup("deviceDefaults");
  for (auto it=_defaults.begin(); it!=_defaults.end(); it++)
    settings.setValue(it.key(), it.value());
  settings.endGroup();
}

bool
DeviceSettingsView::findRadio(USBDeviceDescriptor &port, QString *platform) {
  if (OpenRTXXModemInterface::detect().isEmpty()) {
    QMessageBox::information(this, tr("No Radio Found"),
                             tr("No radio running OpenRTX was found. Switch the radio on normally "
                                "and connect it over USB."));
    return false;
  }
  // Ask every port with the radio's USB ID: other devices (e.g. a tinySA) use the same ID.
  QString ident;
  OpenRTXXModemInterface::findRadio(port, ident);
  if (ident.isEmpty()) {
    QStringList asked;
    foreach (const USBDeviceDescriptor &p, OpenRTXXModemInterface::detect())
      asked.append(p.device().toString());
    QMessageBox::warning(this, tr("No Answer from the Radio"),
                         tr("No radio answered on %1. Check that it is switched on normally (not in "
                              "bootloader mode, no menu open) and that no other program uses the "
                              "port, then try again. Details are in Help > Log.").arg(asked.join(", ")));
    return false;
  }
  if (! ident.split(' ', Qt::SkipEmptyParts).contains("SET")) {
    QMessageBox::warning(this, tr("Firmware Too Old"),
                         tr("The firmware on the radio cannot exchange its settings over USB yet. "
                            "Update the firmware first.\n\nRadio: %1")
                         .arg(ident.isEmpty() ? tr("no answer") : ident));
    return false;
  }
  if (platform)
    *platform = OpenRTXXModemInterface::platformOf(ident);
  return true;
}

void
DeviceSettingsView::correctFrequency() {
  USBDeviceDescriptor port; QString platform;
  if (! findRadio(port, &platform))
    return;
  QString done = FrequencyTrimDialog::run(port, platform, this);
  if (! done.isEmpty())
    emit message(done);
}

void
DeviceSettingsView::readFromRadio() {
  USBDeviceDescriptor port;
  if (! findRadio(port))
    return;
  QMap<QString, QString> read, defaults, descriptions; ErrorStack err;
  bool ok = runJob(this, tr("Reading the radio settings..."), [&](const JobProgress &) {
    OpenRTXXModemInterface dev(port, err);
    if (! dev.isOpen())
      return false;
    bool res = dev.readSettings(read, err);
    if (res) {
      dev.readDefaults(defaults);  // only for the labels: without them they show no default
      dev.readDescriptions(descriptions);  // only for settings without a row on this page
    }
    dev.close();
    return res;
  });
  if (! ok) {
    QMessageBox::critical(this, tr("Cannot Read Settings"), err.format());
    return;
  }
  showRadioSettings(read, defaults, descriptions);
  emit message(tr("Settings read from the radio."));
}

void
DeviceSettingsView::showRadioSettings(const QMap<QString, QString> &values,
                                      const QMap<QString, QString> &defaults,
                                      const QMap<QString, QString> &descriptions) {
  setDefaults(defaults);
  setDescriptions(descriptions);
  setValues(values);
  store();
  _unedited = this->values();
}

bool
DeviceSettingsView::isEdited() const {
  return values() != _unedited;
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
  QMap<QString, QString> onRadio, defaults; ErrorStack err;
  bool ok = runJob(this, tr("Reading the radio settings..."), [&](const JobProgress &) {
    OpenRTXXModemInterface dev(port, err);
    if (! dev.isOpen())
      return false;
    bool res = dev.readSettings(onRadio, err);
    if (res)
      dev.readDefaults(defaults);
    dev.close();
    return res;
  });
  if (! ok) {
    QMessageBox::critical(this, tr("Cannot Write Settings"),
                          tr("The current settings could not be read from the radio, nothing was "
                             "written.\n\n%1").arg(err.format()));
    return;
  }

  // The defaults may differ from those of the radio read last.
  setDefaults(defaults);
  store();
  onRadio = normalized(onRadio);
  QMap<QString, QString> page = values();
  if (! _showHidden)
    foreach (QString key, hiddenKeys())
      page.remove(key);
  QMap<QString, QString> changes = changedValues(page, onRadio, _more.keys());
  if (changes.isEmpty()) {
    _unedited = values();
    emit message(tr("The radio already has these settings, nothing was written."));
    return;
  }
  QStringList lines;
  for (auto it=changes.begin(); it!=changes.end(); it++)
    lines.append(changeText(it.key(), onRadio.value(it.key()), it.value()));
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
  _unedited = values();
  emit message(tr("%n setting(s) written, the radio uses them right away.", "", changes.size()));
}

static QString profileFolder() {
  return QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
      .filePath("qRTX/Profiles");
}

void
DeviceSettingsView::exportProfile() {
  QMessageBox ask(QMessageBox::Question, tr("Save Settings Profile"),
                  tr("Include your callsign, locator and M17 text in the profile?"),
                  QMessageBox::Cancel, this);
  ask.setInformativeText(tr("Leave them out to share the profile with others. Loading a profile "
                            "without them keeps the ones on the page.\n\nThe DTMF memories are always "
                            "included. Do not share a profile with access codes in them."));
  QPushButton *without = ask.addButton(tr("Leave Out"), QMessageBox::AcceptRole);
  QPushButton *with = ask.addButton(tr("Include"), QMessageBox::AcceptRole);
  ask.setDefaultButton(without);
  ask.exec();
  if ((ask.clickedButton() != without) && (ask.clickedButton() != with))
    return;
  bool personal = (ask.clickedButton() == with);

  QDir().mkpath(profileFolder());
  QString name = QFileDialog::getSaveFileName(
        this, tr("Save Settings Profile"),
        QDir(profileFolder()).filePath("settings-" + QDateTime::currentDateTime()
                                       .toString("yyyyMMdd") + ".txt"),
        tr("Settings profile (*.txt)"));
  if (name.isEmpty())
    return;

  QMap<QString, QString> v;
  QMap<QString, QString> all = values();
  for (auto it=all.begin(); it!=all.end(); it++)
    if (pageKeys().contains(it.key()) && (! hiddenKeys().contains(it.key())))
      v[it.key()] = it.value();

  QFile file(name);
  if ((! file.open(QIODevice::WriteOnly | QIODevice::Text))
      || (file.write(SettingsProfile::serialize(v, personal)) < 0)) {
    QMessageBox::critical(this, tr("Cannot Save"), file.errorString());
    return;
  }
  emit message(tr("Settings profile saved to %1.").arg(QDir::toNativeSeparators(name)));
}

void
DeviceSettingsView::importProfile() {
  QString name = QFileDialog::getOpenFileName(this, tr("Load Settings Profile"), profileFolder(),
                                              tr("Settings profile (*.txt);;All files (*)"));
  if (name.isEmpty())
    return;
  QFile file(name);
  if (! file.open(QIODevice::ReadOnly)) {
    QMessageBox::critical(this, tr("Cannot Load"), file.errorString());
    return;
  }
  QMap<QString, QString> loaded; QStringList ignored; QString error;
  QStringList allowed = pageKeys();
  foreach (QString key, hiddenKeys())
    allowed.removeAll(key);
  if (! SettingsProfile::parse(file.read(64*1024), allowed, loaded, ignored, error)) {
    QMessageBox::critical(this, tr("Cannot Load"), error);
    return;
  }

  // Settings missing in the profile (e.g. the callsign) stay as they are on the page.
  QMap<QString, QString> merged = values();
  for (auto it=loaded.begin(); it!=loaded.end(); it++)
    merged[it.key()] = it.value();
  setValues(merged);
  store();

  QString text = tr("%n setting(s) loaded into the page. Nothing was written to the radio yet: "
                    "check the page, then press Write to Radio.", "", loaded.size());
  if (! ignored.isEmpty())
    text += "\n\n" + tr("Not used (unknown to this version of qRTX): %1").arg(ignored.join(", "));
  QMessageBox::information(this, tr("Settings Profile Loaded"), text);
}

QMap<QString, QString>
DeviceSettingsView::changedValues(const QMap<QString, QString> &page,
                                  const QMap<QString, QString> &onRadio,
                                  const QStringList &moreKeys) {
  QMap<QString, QString> changes;
  for (auto it=page.begin(); it!=page.end(); it++) {
    // Only what the page shows and this firmware knows; an empty callsign means "leave as is".
    if ((! (shownKeys().contains(it.key()) || moreKeys.contains(it.key())))
        || (! onRadio.contains(it.key())))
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
    "voice", "phonetic", "macro_latch", "gps", "gps_time", "meta_text", "standby_led",
    "fm_mic_att_nfm", "fm_mic_att_fm", "m17_mic_db", "m17_tx_bass", "m17_tx_treble", "fm_preemph",
    "fm_compressor", "fm_comp_point", "fm_mic_agc", "fm_agc_level", "m17_rx_level", "m17_rx_bass",
    "m17_rx_treble", "fm_deemph", "ctcss_tail", "m17_dc", "ctcss_hold",
    "rx_trim_vhf", "rx_trim_uhf", "m17_chip", "m17_chip_mic", "m17_tx_eq", "m17_refl_once",
    "dtmf1", "dtmf2", "dtmf3", "dtmf4", "battery_num" };
  return shown;
}

const QStringList &
DeviceSettingsView::audioKeys() {
  static const QStringList keys = {
    "fm_mic_att_nfm", "fm_mic_att_fm", "m17_mic_db", "m17_tx_bass", "m17_tx_treble", "fm_preemph",
    "fm_compressor", "fm_comp_point", "fm_mic_agc", "fm_agc_level", "m17_rx_level", "m17_rx_bass",
    "m17_rx_treble", "fm_deemph", "ctcss_tail", "m17_dc", "ctcss_hold",
    "rx_trim_vhf", "rx_trim_uhf", "m17_chip", "m17_chip_mic", "m17_tx_eq", "m17_refl_once",
    "dtmf1", "dtmf2", "dtmf3", "dtmf4" };
  return keys;
}

const QStringList &
DeviceSettingsView::hiddenKeys() {
  static const QStringList keys = { "m17_chip", "m17_chip_mic", "m17_tx_eq", "rx_trim_vhf", "rx_trim_uhf" };
  return keys;
}
