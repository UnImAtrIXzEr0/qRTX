#ifndef APPLICATION_HH
#define APPLICATION_HH

#include <QApplication>
#include <QIcon>
#include "config.hh"
#include <QGeoPositionInfoSource>
#include "radio.hh"
#include <QPointer>

class MainWindow;
class RepeaterDatabase;
class UserDatabase;
class TalkGroupDatabase;
class SatelliteDatabase;
class RadioIDListView;
class GeneralSettingsView;
class ContactListView;
class GroupListsView;
class ChannelListView;
class ZoneListView;
class ScanListsView;
class PositioningSystemListView;
class RoamingChannelListView;
class RoamingZoneListView;
class ExtensionView;


class Application : public QApplication
{
  Q_OBJECT

public:
  Application(int &argc, char *argv[]);
  virtual ~Application();

  MainWindow *mainWindow();

  bool isModified() const;

  UserDatabase *user() const;
  RepeaterDatabase *repeater() const;
  TalkGroupDatabase *talkgroup() const;
  SatelliteDatabase *satellite() const;

  bool hasPosition() const;
  QGeoCoordinate position() const;
  unsigned int radius() const;
  void setSearchRadius(const QGeoCoordinate &position, unsigned int radius);

  Radio *autoDetect(const ErrorStack &err=ErrorStack());

  bool isDarkMode() const;
  bool isDarkMode(const QPalette &palette) const;

public slots:
  void newCodeplug();
  void loadCodeplug();
  bool loadCodeplug(const QString &filename, const ErrorStack &err);
  void saveCodeplug();
  void exportCodeplugToChirp();
  void importCodeplug();

  void detectRadio();
  bool verifyCodeplug(Radio *radio=nullptr, bool showSuccess=true);

  void downloadCodeplug();
  void fullDeviceBackup();
  void uploadCodeplug();
  void uploadCallsignDB();
  void uploadSatellites();

  void showSettings();
  void showAbout();
  /** Asks for a firmware file and writes it to the radio (MD-UV3x0 running OpenRTX). */
  void updateFirmware();
  /** Writes a full device backup back to the radio it was read from. */
  void restoreDeviceBackup();
  /** Removes TyT codeplug and DMR database leftovers from a radio running OpenRTX. */
  void cleanUpLegacyData();
  /** Shows the firmware library. */
  void showFirmwareLibrary();
  void showHelp();

  void editSatellites();

private:
  /** Takes over settings and OpenRTX flash backups of an earlier install as "qdmr". */
  void migrateFromQdmr();
  /** Copies the files below @c from that are missing below @c to. Returns the number copied. */
  int copyMissingFiles(const QString &from, const QString &to);
  /** Sets application icon, widget style, accent colour and style sheet of qRTX. */
  /** Installs the translations of the chosen language (Settings::uiLanguage()). */
  void setupLanguage();
  /** The language was changed in the preferences: says so and offers a restart. */
  void offerLanguageRestart();
  void setupLook();
  void integrateAppImage();
  /** Sets the document part of the main window title (file name, radio or "Untitled codeplug"). */
  void setDocumentTitle(const QString &title);

private slots:
  void onCodeplugDownloadError(Radio *radio);
  void onCodeplugDownloaded(Radio *radio, Codeplug *codeplug);

  void onCodeplugUploadError(Radio *radio);
  void onCodeplugUploaded(Radio *radio);

  void onConfigModifed();

  void positionUpdated(const QGeoPositionInfo &info);

  void onPaletteChanged(const QPalette &palette);

protected:
  /** Places dialogs centred over the main window with a sensible minimum size. */
  bool eventFilter(QObject *obj, QEvent *event) override;

  /** Document part of the main window title. */
  QString _documentTitle;
  Config *_config;
  MainWindow *_mainWindow;
  /** Prominent progress of the running codeplug transfer, if any. */
  QPointer<class RadioTransferDialog> _transferDialog;
  /** @c reading: the transfer only reads from the radio, the user may cancel it. */
  void showTransferDialog(const QString &title, Radio *radio, bool reading);
  void closeTransferDialog();

  RepeaterDatabase *_repeater;
  mutable UserDatabase *_users;
  mutable TalkGroupDatabase *_talkgroups;
  mutable SatelliteDatabase *_satellites;

  QGeoPositionInfoSource *_source;
  QGeoCoordinate _currentPosition;
  unsigned int _searchRadius;


  // Last detected device:
  USBDeviceDescriptor _lastDevice;
  /** Data folders taken over from an earlier build, logged once the log file is open. */
  QStringList _migrated;
};

#endif // APPLICATION_HH
