#ifndef TESTREPORTDIALOG_HH
#define TESTREPORTDIALOG_HH

#include <QDialog>
#include <QList>
#include <QMap>
#include "radiostatus.hh"

class QComboBox;
class QLineEdit;
class QPlainTextEdit;
class QCheckBox;
class QLabel;

/** Collects what testers report back about a radio: the identification of the firmware, the
 * hardware info register of the radio, its settings ("ORTX-GET") and live values ("ORTX-STAT"), the
 * radio model and a checklist of the functions tried.
 * The result is a Markdown text to paste into a "Device report" issue of the release repository,
 * or to save as a file. Nothing is written to the radio. */
class TestReportDialog: public QDialog
{
  Q_OBJECT

public:
  explicit TestReportDialog(QWidget *parent=nullptr);

  /** The report as Markdown. */
  QString report() const;

  /** Printable text found in a hardware info register (runs of at least 3 characters). */
  static QString printableText(const QByteArray &data);
  /** True for settings that identify the owner (callsign, locator, M17 text). They are only put
   * into a report if the user asks for it, reports are posted publicly. */
  static bool isPersonalSetting(const QString &key);

protected slots:
  void readRadio();
  void copyReport();
  void saveReport();

protected:
  struct Check { QString title; QComboBox *result; };

  QLabel *_radioInfo;
  QCheckBox *_readHwInfo;
  QCheckBox *_includePersonal;
  QComboBox *_model;
  QComboBox *_gps;
  QLineEdit *_band;
  QList<Check> _checks;
  QPlainTextEdit *_notes;
  QString _ident;
  QByteArray _hwInfo;
  QMap<QString, QString> _settings;
  RadioStatus::Values _status;
};

#endif // TESTREPORTDIALOG_HH
