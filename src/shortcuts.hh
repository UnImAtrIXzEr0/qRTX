#ifndef SHORTCUTS_HH
#define SHORTCUTS_HH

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

protected:
  /** Creates or removes the shortcuts and stores the choice. */
  static bool apply(bool startMenu, bool desktop, QString &error);
  /** Path of the program the shortcuts start (AppImage or qrtx/qrtx.exe). */
  static QString program();
  static QString startMenuPath();
  static QString desktopPath();
  static bool writeShortcut(const QString &path, bool desktop, QString &error);
  static bool isOurs(const QString &path);
};

#endif // SHORTCUTS_HH
