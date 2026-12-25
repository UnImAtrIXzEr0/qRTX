#ifndef SELFUPDATE_HH
#define SELFUPDATE_HH

#include <QCoreApplication>
#include <QString>

class QWidget;

/** Keeps one installed qRTX up to date, always after asking.
 *
 * The installed qRTX is the one the shortcuts start (see Shortcuts). When another, newer copy is
 * started (e.g. a freshly downloaded AppImage or Windows zip), it offers to copy itself over the
 * installed one, so the shortcuts start the new version. Help > Check for Updates looks for a
 * newer qRTX in the releases repository, checks it against SHA256SUMS and installs it.
 *
 * Linux: the AppImage file is replaced (written next to it, then renamed over it).
 * Windows: the files of the qRTX folder are replaced. Files in use (qrtx.exe, DLLs) are renamed
 * to *.qrtx-old first, which Windows allows; they are deleted at the next start. */
class SelfUpdate
{
  Q_DECLARE_TR_FUNCTIONS(SelfUpdate)

public:
  /** Releases repository ("owner/name"), the same as for the firmware. */
  static QString repository();

  /** After the start: offers to replace an older installed qRTX with this copy. */
  static void offerReplaceInstalled(QWidget *parent);
  /** Help > Check for Updates. */
  static void checkForUpdates(QWidget *parent);
  /** Deletes the files left over from the last update (Windows *.qrtx-old). */
  static void cleanUp();

  /** Copies the program @c source (with its folder on Windows) over @c target. */
  static bool replaceProgram(const QString &source, const QString &target, QString &error);

protected:
  /** Asks to start @c program and quits this one. */
  static void offerRestart(QWidget *parent, const QString &program);
};

#endif // SELFUPDATE_HH
