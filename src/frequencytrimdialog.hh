#ifndef FREQUENCYTRIMDIALOG_HH
#define FREQUENCYTRIMDIALOG_HH

#include <QDialog>

class QDoubleSpinBox;
class QSpinBox;
class QLabel;
class QPushButton;

/** Corrects the reference oscillator of the connected radio (setting "ref_trim", on top of the
 * factory calibration, for receiving and transmitting in all modes).
 *
 * The value belongs to one radio, so it is not part of the Device Settings page, which keeps its
 * values between sessions, nor of the settings profiles. This dialog starts from the value read
 * from the radio, works out the new one from a measured carrier frequency and shows both. Only
 * the Write button accepts it; the caller then writes @c trim to the radio. */
class FrequencyTrimDialog: public QDialog
{
  Q_OBJECT

public:
  /** Largest correction the firmware accepts, in steps. */
  static constexpr int MaxTrim = 383;
  /** Larger corrections (in ppm) than this are pointed out as a likely typing error. */
  static constexpr double UnusualPpm = 5.0;

  /** @param stored Correction stored in the radio, in steps.
   * @param ppbPerStep Size of a step, see @c ppbPerStep. */
  FrequencyTrimDialog(const QString &radio, int stored, double ppbPerStep, QWidget *parent=nullptr);

  /** Tells about the separate receive corrections ("rx_trim_vhf", "rx_trim_uhf", in Hz) of the
   * radio, which add to this one. Nothing is shown if both are 0. */
  void setRxTrim(int vhf, int uhf);

  /** The new correction, in steps. */
  int trim() const;

  /** Frequency change of one step in parts per billion, a property of the oscillator circuit.
   * Returns 0 for an unknown platform. */
  static double ppbPerStep(const QString &platform);
  /** The correction that brings a carrier measured with @c stored to its nominal frequency,
   * within the range of the firmware. */
  static int newTrim(int stored, double nominalHz, double measuredHz, double ppbPerStep);

  /** Reads the correction from the connected radio, shows the dialog and writes the new value.
   * Returns a text for the status bar, empty if nothing was written. */
  static QString run(const class USBDeviceDescriptor &port, const QString &platform,
                     QWidget *parent);

protected:
  /** Enter in one of the fields only ends the input, it must not write to the radio. */
  void keyPressEvent(QKeyEvent *event) override;
  void showEvent(QShowEvent *event) override;
  /** Makes the dialog high enough for its wrapped texts, whose length depends on the language. */
  void fitHeight();
  /** Works out the correction from the two frequencies. */
  void calculate();
  /** Shows what the selected correction means. */
  void updateTexts();
  /** A correction in steps, ppm and Hz at the nominal frequency. */
  QString describe(int steps) const;

protected:
  int _stored;
  double _ppbPerStep;
  QDoubleSpinBox *_nominal, *_measured;
  QSpinBox *_trim;
  QLabel *_storedText, *_error, *_newText, *_warning, *_rxTrim;
  QPushButton *_write;
};

#endif // FREQUENCYTRIMDIALOG_HH
