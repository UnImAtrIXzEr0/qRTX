#include "confirmdialog.hh"
#include <QPushButton>

bool
confirmAction(QWidget *parent, const QString &title, const QString &text,
              const QString &actionText, QMessageBox::Icon icon) {
  QMessageBox box(icon, title, text, QMessageBox::Cancel, parent);
  QPushButton *action = box.addButton(actionText, QMessageBox::AcceptRole);
  box.setDefaultButton(action);
  box.setEscapeButton(QMessageBox::Cancel);
  box.exec();
  return box.clickedButton() == action;
}
