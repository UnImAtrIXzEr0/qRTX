#ifndef DIALOG_TEST_HH
#define DIALOG_TEST_HH

#include <QObject>

/** Closing a window (close button or Esc) must never start or accept anything. */
class DialogTest: public QObject
{
  Q_OBJECT

private slots:
  void initTestCase();
  /** Language of the user interface: English unless German is chosen. */
  void testLanguage();
  /** confirmAction(), the question before the full device backup. */
  void testConfirm_data();
  void testConfirm();
  /** Battery warning before backup, flashing and clean-up. */
  void testBatteryGate_data();
  void testBatteryGate();
  /** Jobs that read: cancelled by button, Esc and close, but the window stays until they end. */
  void testJobCancel_data();
  void testJobCancel();
  /** Jobs that write: cannot be cancelled or closed. */
  void testJobNotCancellable();
  /** Closing the firmware download while a request runs. */
  void testDownloadCancel_data();
  void testDownloadCancel();
  /** Order of versions, semver.org with betas. */
  void testVersionOrder_data();
  void testVersionOrder();
  /** Which qRTX and firmware release is offered to whom. */
  void testUpdateChoice();
  /** The notice in the main window: shown, skipped, put off, switched off, silent on errors. */
  void testUpdateNotice();
  /** Test builds are only offered after a warning. */
  void testTestBuildsWarning_data();
  void testTestBuildsWarning();
  /** Flags edited in a list: only OK writes them. */
  void testFlagDialog_data();
  void testFlagDialog();
  /** Transfer window of a full device backup against a simulated radio. */
  void testBackupCancel_data();
  void testBackupCancel();
  /** The window of a write has no Cancel button and ignores Esc and close. */
  void testWriteNotCancellable();
  /** Squelch of an FM channel: opening the dialog and pressing OK keeps it. */
  void testSquelchEdit_data();
  void testSquelchEdit();
  /** Frequency correction worked out from a measured carrier. */
  void testFrequencyTrim();
  /** Frequency correction dialog: only its Write button accepts. */
  void testFrequencyTrimDialog_data();
  void testFrequencyTrimDialog();
  /** Frequency correction against a simulated radio: what is written, and that nothing is
   * written on Cancel. */
  void testFrequencyTrimRadio();
  /** Defaults of the settings, read from a simulated radio with and without "ORTX-DEFAULTS". */
  void testReadDefaults();
  /** Microphone card: gains relative to the defaults of the firmware, button to set them. */
  void testMicrophoneDefaults();
  /** Pre-emphasis "double" is offered only for the radio that has it. */
  void testPreEmphasis();
  void testBatteryAndDtmf();
  void testAllSettingsInAnyMode();
  void testMoreSettings();
  void testReadDescriptions();
  void testReadWithCodeplug_data();
  void testReadWithCodeplug();
  void testSettingsEdited();
  /** Firmware library: the selection stays on its image when others are added or removed. */
  void testFirmwareSelection();
  /** M17 messages: delete a single one, all, and what a radio without the command leaves. */
  void testDeleteMessages();
};

#endif // DIALOG_TEST_HH
