#ifndef SHORTCUTS_HH
#define SHORTCUTS_HH

#include <QCoreApplication>
#include <QString>

class QWidget;

/** Start menu entry and desktop icon for qRTX, created by qRTX itself.
 *
 * Linux (AppImage or unpacked tar.gz): a desktop entry qrtx.desktop in ~/.local/share/applications
 * and, if wanted, a copy on the desktop. The desktop folder is the one of the user's language
 * (XDG user dirs, e.g. "Schreibtisch" or "Desktop"). The icons are installed into
 * ~/.local/share/icons/hicolor. The path to the program is updated at every start, so the
 * shortcuts keep working after the AppImage was moved.
 *
 * Windows: qRTX.lnk in the start menu (Programs) and, if wanted, on the desktop, both found with
 * the shell's known folders. Also updated at every start.
 *
 * Errors are logged only; qRTX starts normally without the shortcuts. */
class Shortcuts
{
  Q_DECLARE_TR_FUNCTIONS(Shortcuts)

public:
  /** @c true if this system and this kind of installation supports the shortcuts. */
  static bool supported();
  /** Asks once after the first start which shortcuts to create. */
  static void askAtStart(QWidget *parent);
  /** Dialog to create or remove the shortcuts (menu File > Shortcuts). */
  static void showDialog(QWidget *parent);
  /** Brings the shortcuts the user wants up to date (path of the program). Called at every
   * start, before the main window is shown. */
  static void refresh();

  /** @c true if the start menu entry exists. */
  static bool hasStartMenu();
  /** @c true if the desktop icon exists. */
  static bool hasDesktop();
  /** Folder of the desktop (in the user's language). */
  static QString desktopDir();

  /** Path of the program that is running (AppImage, or qrtx / qrtx.exe). */
  static QString runningProgram();
  /** Path of the installed qRTX: the program the shortcuts start. Remembered in the settings;
   * for older versions taken from the existing start menu entry. The running program if none
   * is known or it no longer exists. */
  static QString installedProgram();
  /** Makes @c path the installed qRTX and points the shortcuts there. */
  static void setInstalledProgram(const QString &path);
  /** Build (git describe) and commit time of the installed qRTX, as recorded when it ran or
   * was installed; empty and 0 if unknown (older versions). */
  static QString installedBuild();
  static qint64 installedBuildTime();
  /** Records that the installed qRTX now is this build (after copying it there). */
  static void setInstalledBuildToRunning();
  /** @c true if both paths name the same file. */
  static bool samePath(const QString &a, const QString &b);

protected:
  /** Creates or removes the shortcuts and stores the choice. */
  static bool apply(bool startMenu, bool desktop, QString &error);
  /** Program a shortcut file starts, empty if unknown. */
  static QString shortcutTarget(const QString &path);
  static QString startMenuPath();
  static QString desktopPath();
  static bool writeShortcut(const QString &path, bool desktop, QString &error);
  static bool isOurs(const QString &path);
};

#endif // SHORTCUTS_HH
