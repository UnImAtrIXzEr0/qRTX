#include "channelgeneratordialog.hh"
#include "config.hh"
#include "channel.hh"
#include "zone.hh"
#include "qrtxui.hh"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QLineEdit>
#include <QLabel>
#include <QTableWidget>
#include <QHeaderView>
#include <QPushButton>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QDialogButtonBox>
#include <QMessageBox>

/* The radio keeps 16 characters of a channel name. */
static const int MaxNameLength = 16;
static const int MaxChannels = 500;

static const double CTCSSTones[] = {
  67.0, 69.3, 71.9, 74.4, 77.0, 79.7, 82.5, 85.4, 88.5, 91.5, 94.8, 97.4, 100.0, 103.5, 107.2,
  110.9, 114.8, 118.8, 123.0, 127.3, 131.8, 136.5, 141.3, 146.2, 151.4, 156.7, 159.8, 162.2,
  165.5, 167.9, 171.3, 173.8, 177.3, 179.9, 183.5, 186.2, 189.9, 192.8, 196.6, 199.5, 203.5,
  206.5, 210.7, 218.1, 225.7, 229.1, 233.6, 241.8, 250.3, 254.1 };


ChannelGeneratorDialog::ChannelGeneratorDialog(Config *config, QWidget *parent)
  : QDialog(parent), _config(config)
{
  setWindowTitle(tr("Create Multiple Channels"));
  resize(820, 600);

  auto layout = new QVBoxLayout(this);
  layout->setContentsMargins(20, 18, 20, 16);
  layout->setSpacing(12);
  auto title = new QLabel(tr("Create Multiple Channels")); title->setObjectName("pageTitle");
  auto info = new QLabel(tr("A range of frequencies with the same settings, e.g. all simplex "
                            "channels of a band or a list of repeater inputs."));
  info->setObjectName("pageSubtitle"); info->setWordWrap(true);
  layout->addWidget(title);
  layout->addWidget(info);

  auto columns = new QHBoxLayout();
  columns->setSpacing(16);

  // Frequencies
  auto freq = new Card(tr("Frequencies"));
  _mode = new QComboBox();
  _mode->addItem("FM", "fm");
  _mode->addItem("M17", "m17");
  _first = new QDoubleSpinBox();
  _first->setDecimals(4); _first->setRange(136, 480); _first->setSuffix(" MHz");
  _first->setValue(433.500); _first->setSingleStep(0.0125);
  _step = new QDoubleSpinBox();
  _step->setDecimals(2); _step->setRange(1, 10000); _step->setSuffix(" kHz"); _step->setValue(12.5);
  _count = new QSpinBox();
  _count->setRange(1, MaxChannels); _count->setValue(16);
  _offsetPreset = new QComboBox();
  _offsetPreset->addItem(tr("Simplex"), 0.0);
  _offsetPreset->addItem(tr("-600 kHz (2 m repeater)"), -0.6);
  _offsetPreset->addItem(tr("-7.6 MHz (70 cm repeater)"), -7.6);
  _offsetPreset->addItem(tr("-9.4 MHz (70 cm repeater)"), -9.4);
  _offsetPreset->addItem(tr("+600 kHz"), 0.6);
  _offsetPreset->addItem(tr("+5 MHz"), 5.0);
  _offsetPreset->addItem(tr("Other..."), QVariant());
  _offset = new QDoubleSpinBox();
  _offset->setDecimals(4); _offset->setRange(-50, 50); _offset->setSuffix(" MHz");
  _offset->setSingleStep(0.1);
  _offset->setValue(0);
  _offset->setVisible(false);
  connect(_offsetPreset, &QComboBox::currentIndexChanged, this, [this]() {
    QVariant v = _offsetPreset->currentData();
    _offset->setVisible(! v.isValid());
    if (v.isValid())
      _offset->setValue(v.toDouble());
  });
  freq->form()->addRow(tr("Mode"), _mode);
  freq->form()->addRow(tr("First frequency"), _first);
  freq->form()->addRow(tr("Step"), _step);
  freq->form()->addRow(tr("Number of channels"), _count);
  freq->form()->addRow(tr("Offset (TX - RX)"), _offsetPreset);
  freq->form()->addRow(QString(), _offset);

  // Settings
  auto settings = new Card(tr("Settings"));
  _power = new QComboBox();
  // Power levels as offered by the radio.
  for (unsigned mW: Channel::openRTXPowerLevels())
    _power->addItem(Channel::formatMilliwatts(mW), mW);
  _power->setCurrentIndex(_power->count()-1);
  _tone = new QComboBox();
  _tone->addItem(tr("None"), 0.0);
  for (double t: CTCSSTones)
    _tone->addItem(QString("%1 Hz").arg(t, 0, 'f', 1), t);
  _bandwidth = new QComboBox();
  _bandwidth->addItem(tr("Narrow (12.5 kHz)"), int(FMChannel::Bandwidth::Narrow));
  _bandwidth->addItem(tr("Wide (25 kHz)"), int(FMChannel::Bandwidth::Wide));
  _can = new QSpinBox(); _can->setRange(0, 15);
  settings->form()->addRow(tr("Power"), _power);
  settings->form()->addRow(tr("CTCSS (TX and RX)"), _tone);
  settings->form()->addRow(tr("Bandwidth"), _bandwidth);
  settings->form()->addRow(tr("Access number (CAN)"), _can);
  _toneLabel = qobject_cast<QLabel *>(settings->form()->labelForField(_tone));
  _bwLabel = qobject_cast<QLabel *>(settings->form()->labelForField(_bandwidth));
  _canLabel = qobject_cast<QLabel *>(settings->form()->labelForField(_can));

  // Names and bank
  auto names = new Card(tr("Names and Memory Bank"),
                        tr("{freq} is the frequency, {n} a running number."));
  _name = new QLineEdit("{freq}");
  _startNumber = new QSpinBox(); _startNumber->setRange(0, 9999); _startNumber->setValue(1);
  _bank = new QComboBox();
  _bank->addItem(tr("None"), -1);
  for (int i=0; i<_config->zones()->count(); i++)
    _bank->addItem(_config->zones()->zone(i)->name(), i);
  _bank->addItem(tr("New memory bank..."), -2);
  _newBank = new QLineEdit();
  _newBank->setPlaceholderText(tr("Name of the new bank"));
  _newBank->setMaxLength(MaxNameLength);
  _newBank->setVisible(false);
  names->form()->addRow(tr("Name"), _name);
  names->form()->addRow(tr("First number"), _startNumber);
  names->form()->addRow(tr("Add to bank"), _bank);
  names->form()->addRow(QString(), _newBank);

  auto left = new QVBoxLayout(); left->setSpacing(16);
  left->addWidget(freq);
  left->addWidget(settings);
  auto right = new QVBoxLayout(); right->setSpacing(16);
  right->addWidget(names);
  _preview = new QTableWidget(0, 3);
  _preview->setHorizontalHeaderLabels({tr("Name"), tr("Frequency"), tr("TX")});
  _preview->verticalHeader()->hide();
  _preview->setEditTriggers(QAbstractItemView::NoEditTriggers);
  _preview->setSelectionMode(QAbstractItemView::NoSelection);
  _preview->setAlternatingRowColors(true);
  _preview->setShowGrid(false);
  _preview->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  right->addWidget(_preview, 1);
  columns->addLayout(left, 1);
  columns->addLayout(right, 1);
  layout->addLayout(columns, 1);

  _summary = new QLabel(); _summary->setObjectName("cardHint");
  auto buttons = new QHBoxLayout();
  buttons->addWidget(_summary, 1);
  auto cancel = new QPushButton(tr("Cancel"));
  _ok = new QPushButton(qrtxIcon("plus", Qt::white), tr("Create Channels"));
  _ok->setObjectName("primary");
  buttons->addWidget(cancel);
  buttons->addWidget(_ok);
  layout->addLayout(buttons);

  connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
  connect(_ok, &QPushButton::clicked, this, &QDialog::accept);
  for (QComboBox *c: {_mode, _tone, _bank})
    connect(c, &QComboBox::currentIndexChanged, this, &ChannelGeneratorDialog::updatePreview);
  for (QDoubleSpinBox *s: {_first, _step, _offset})
    connect(s, &QDoubleSpinBox::valueChanged, this, &ChannelGeneratorDialog::updatePreview);
  for (QSpinBox *s: {_count, _startNumber})
    connect(s, &QSpinBox::valueChanged, this, &ChannelGeneratorDialog::updatePreview);
  connect(_name, &QLineEdit::textChanged, this, &ChannelGeneratorDialog::updatePreview);
  connect(_newBank, &QLineEdit::textChanged, this, &ChannelGeneratorDialog::updatePreview);
  updatePreview();
}

QString
ChannelGeneratorDialog::channelName(int i, double mhz) const {
  QString name = _name->text();
  if (name.trimmed().isEmpty())
    name = "{freq}";
  // Same number of decimals for all channels of the range.
  bool fine = (qRound64(_first->value()*1e4) % 10) || (qRound64(_step->value()*10) % 10);
  name.replace("{freq}", QString::number(mhz, 'f', fine ? 4 : 3));
  name.replace("{n}", QString::number(_startNumber->value() + i));
  return name.left(MaxNameLength);
}

void
ChannelGeneratorDialog::updatePreview() {
  bool fm = ("fm" == _mode->currentData().toString());
  _tone->setVisible(fm); _toneLabel->setVisible(fm);
  _bandwidth->setVisible(fm); _bwLabel->setVisible(fm);
  _can->setVisible(! fm); _canLabel->setVisible(! fm);
  _newBank->setVisible(-2 == _bank->currentData().toInt());

  int n = _count->value();
  double first = _first->value(), step = _step->value()/1000.0, off = _offset->value();
  double last = first + (n-1)*step;
  _preview->setRowCount(qMin(n, 200));
  for (int i=0; i<_preview->rowCount(); i++) {
    double rx = first + i*step;
    _preview->setItem(i, 0, new QTableWidgetItem(channelName(i, rx)));
    _preview->setItem(i, 1, new QTableWidgetItem(QString("%1 MHz").arg(rx, 0, 'f', 4)));
    _preview->setItem(i, 2, new QTableWidgetItem(QString("%1 MHz").arg(rx+off, 0, 'f', 4)));
  }

  QString problem;
  if ((last > 480.0) || (last + off > 480.0) || (first + off < 136.0))
    problem = tr("Frequencies outside 136 to 480 MHz.");
  else if ((-2 == _bank->currentData().toInt()) && _newBank->text().trimmed().isEmpty())
    problem = tr("Enter a name for the new memory bank.");
  _ok->setEnabled(problem.isEmpty());
  _summary->setText(problem.isEmpty()
                    ? tr("%1 channels from %2 to %3 MHz.").arg(n).arg(first, 0, 'f', 4).arg(last, 0, 'f', 4)
                    : problem);
}

int
ChannelGeneratorDialog::apply() {
  bool fm = ("fm" == _mode->currentData().toString());
  Zone *bank = nullptr;
  int bankIdx = _bank->currentData().toInt();
  if (-2 == bankIdx) {
    bank = new Zone(_newBank->text().trimmed());
    _config->zones()->add(bank);
  } else if (bankIdx >= 0) {
    bank = _config->zones()->zone(bankIdx);
  }

  int n = _count->value();
  double first = _first->value(), step = _step->value()/1000.0, off = _offset->value();
  unsigned power = _power->currentData().toUInt();
  for (int i=0; i<n; i++) {
    double rx = first + i*step;
    Frequency rxf = Frequency::fromHz(qRound64(rx*1e6)), txf = Frequency::fromHz(qRound64((rx+off)*1e6));
    Channel *ch;
    if (fm) {
      auto c = new FMChannel();
      double tone = _tone->currentData().toDouble();
      if (tone > 0) {
        c->setRXTone(SelectiveCall(tone));
        c->setTXTone(SelectiveCall(tone));
      }
      c->setBandwidth(FMChannel::Bandwidth(_bandwidth->currentData().toInt()));
      ch = c;
    } else {
      auto c = new M17Channel();
      c->setAccessNumber(_can->value());
      ch = c;
    }
    ch->setName(channelName(i, rx));
    ch->setRXFrequency(rxf);
    ch->setTXFrequency(txf);
    ch->setPowerMilliwatts(power);
    _config->channelList()->add(ch);
    if (bank)
      bank->A()->add(ch);
  }
  return n;
}
