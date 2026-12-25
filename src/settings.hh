#ifndef SETTINGS_HH
#define SETTINGS_HH

#include <QDir>
#include <QSettings>
#include <QComboBox>
#include <QDateTime>
#include <QGeoPositionInfoSource>
#include <QGeoCoordinate>

#include "ui_settingsdialog.h"

#include "codeplug.hh"
#include "configmergevisitor.hh"
#include "repeaterbooksource.hh"


class Settings : public QSettings
{
	Q_OBJECT

public:
	explicit Settings(QObject *parent=nullptr);

	QDateTime lastRepeaterUpdate() const;
	bool repeaterUpdateNeeded(unsigned period=7) const;
	void repeaterUpdated();

  bool queryPosition() const;
  void setQueryPosition(bool enable);

  QString locator() const;
  void setLocator(const QString &locator);
  QGeoCoordinate position() const;
  int repeaterSearchRadius() const;
  void setRepeaterSearchRadius(int radius);

  bool repeaterBookSourceEnabled() const;
  void enableRepeaterBookSource(bool enable);

  bool repeaterMapSourceEnabled() const;
  void enableRepeaterMapSource(bool enable);
  QByteArray repeaterMapAPIToken() const;
  void setRepeaterMapAPIToken(const QByteArray &token);

  bool hearhamSourceEnabled() const;
  void enableHearhamSource(bool enable);

  bool radioIdRepeaterSourceEnabled() const;
  void enableRadioIdRepeaterSource(bool enable);

  RepeaterBookSource::Region repeaterBookRegion() const;
  void setRepeaterBookRegion(RepeaterBookSource::Region region);
  QByteArray repeaterBookAPIToken() const;
  void setRepeaterBookAPIToken(const QByteArray &token);

  bool disableAutoDetect() const;
  void setDisableAutoDetect(bool disable);

  bool updateDeviceClock() const;
  void setUpdateDeviceClock(bool update);

  bool autoEnableGPS() const;
  void setAutoEnableGPS(bool enable);

  bool autoEnableRoaming() const;
  void setAutoEnableRoaming(bool enable);

  QDir lastDirectory() const;
  void setLastDirectoryDir(const QDir &dir);

  Codeplug::Flags codePlugFlags() const;

  bool limitCallSignDBEntries() const;
  void setLimitCallSignDBEnties(bool enable);
  unsigned maxCallSignDBEntries() const;
  void  setMaxCallSignDBEntries(unsigned max);
  bool selectUsingUserDMRID();
  void setSelectUsingUserDMRID(bool enable);
  QSet<unsigned> callSignDBPrefixes();
  void setCallSignDBPrefixes(const QSet<unsigned> &prefixes);

  /** The DMR parts of the user interface (radio IDs, group lists, scan lists, roaming, TyT
   * settings, extensions) are hidden: OpenRTX on the MD-UV3x0 uses M17 and FM only. */
  static bool showDMRFeatures();

  bool hideChannelNote() const;
  void setHideChannelNote(bool hide);

  bool hideGSPNote() const;
  void setHideGPSNote(bool hide);

  bool hideRoamingChannelNote() const;
  void setHideRoamingChannelNote(bool hide);

  bool hideRoamingNote() const;
  void setHideRoamingNote(bool hide);

  bool hideZoneNote() const;
  void setHideZoneNote(bool hide);

  /** Language of the user interface as chosen in the preferences: "en" (default), "de" or
   * "system" (German on a German system, English on any other). */
  QString language() const;
  void setLanguage(const QString &language);
  /** The language to show: "en" or "de". */
  QString uiLanguage() const;

  /** Look for a newer qRTX and firmware at the start (default on). */
  bool checkUpdates() const;
  void setCheckUpdates(bool enable);
  /** Offer automatic test builds, too (default off: only betas and stable releases). */
  bool offerTestBuilds() const;
  void setOfferTestBuilds(bool enable);

  bool showDisclaimer() const;
  void setShowDisclaimer(bool show);

  ConfigMergeVisitor::ItemStrategy configMergeItemStrategy() const;
  void setConfigMergeItemStrategy(ConfigMergeVisitor::ItemStrategy strategy);

  ConfigMergeVisitor::SetStrategy configMergeSetStrategy() const;
  void setConfigMergeSetStrategy(ConfigMergeVisitor::SetStrategy strategy);

  QByteArray windowState(const QString &objName) const;
  void setWindowState(const QString &objName, const QByteArray &state);

  QByteArray headerState(const QString &objName) const;
  void setHeaderState(const QString &objName, const QByteArray &state);

  bool sortFilterEnabled(const QString &objName) const;
  void enableSortFilter(const QString &objName, bool enable);
};


class SettingsDialog: public QDialog, private Ui::SettingsDialog
{
  Q_OBJECT

public:
  explicit SettingsDialog(QWidget *parent=nullptr);
  ~SettingsDialog();

  bool systemLocationEnabled() const;
  QString locator() const;


public slots:
  void accept();

protected slots:
  void onSystemLocationToggled(bool enable);
  void positionUpdated(const QGeoPositionInfo &info);
  void onDBLimitToggled(bool enable);
  void onUseUserDMRIdToggled(bool enable);
  void updateDMRVisibility(bool dmr);

protected:
  QGeoPositionInfoSource *_source;
  QComboBox *_language;
  QCheckBox *_checkUpdates;
  QCheckBox *_testBuilds;
  QGroupBox *_reflectorBox;
  QLineEdit *_dvrefUrl;
  QLineEdit *_hostFileUrl;
  QGroupBox *_backupBox;
  QLineEdit *_backupDir;
};

#endif // SETTINGS_HH
