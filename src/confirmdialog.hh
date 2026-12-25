#ifndef CONFIRMDIALOG_HH
#define CONFIRMDIALOG_HH

#include <QMessageBox>

/** Asks before an action starts. Returns @c true only if the user pressed the button that names
 * the action (@c actionText). Cancel, Esc and closing the window all return @c false.
 *
 * Never announce an action with QMessageBox::information(): it only has OK, so closing the window
 * cannot be told from accepting it and the action runs anyway. */
bool confirmAction(QWidget *parent, const QString &title, const QString &text,
                   const QString &actionText, QMessageBox::Icon icon=QMessageBox::Question);

/** Warns before test builds are offered. Returns @c true if the user wants them. */
bool confirmTestBuilds(QWidget *parent);

#endif // CONFIRMDIALOG_HH
