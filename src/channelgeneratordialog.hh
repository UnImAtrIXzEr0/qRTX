#ifndef CHANNELGENERATORDIALOG_HH
#define CHANNELGENERATORDIALOG_HH

#include <QDialog>

class Config;
class QComboBox;
class QDoubleSpinBox;
class QSpinBox;
class QLineEdit;
class QLabel;
class QTableWidget;
class QPushButton;

/** Creates many channels at once: a range of frequencies with the same mode, offset, tone and
 * power, named by a pattern and optionally collected in a memory bank. */
class ChannelGeneratorDialog: public QDialog
{
  Q_OBJECT

public:
  ChannelGeneratorDialog(Config *config, QWidget *parent=nullptr);

  /** Adds the channels to the codeplug. Returns the number of channels added. */
  int apply();

protected slots:
  void updatePreview();

protected:
  QString channelName(int i, double mhz) const;

protected:
  Config *_config;
  QComboBox *_mode, *_offsetPreset, *_power, *_tone, *_bandwidth, *_bank;
  QDoubleSpinBox *_first, *_step, *_offset;
  QSpinBox *_count, *_can, *_startNumber;
  QLineEdit *_name, *_newBank;
  QLabel *_summary, *_toneLabel, *_bwLabel, *_canLabel;
  QTableWidget *_preview;
  QPushButton *_ok;
};

#endif // CHANNELGENERATORDIALOG_HH
