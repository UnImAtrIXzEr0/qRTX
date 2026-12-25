#include "confirmdialog.hh"
#include <QCoreApplication>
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

bool
confirmTestBuilds(QWidget *parent) {
  return confirmAction(
        parent, QCoreApplication::translate("ConfirmDialog", "Test Builds"),
        QCoreApplication::translate(
          "ConfirmDialog",
          "Test builds are made automatically from unfinished work and are not tested on a radio. "
          "They may fail, lose settings or make the radio unusable until another firmware is "
          "written.\n\nFor normal use, take the betas and stable releases. Make a full device "
          "backup before you install a test build."),
        QCoreApplication::translate("ConfirmDialog", "Offer Test Builds"), QMessageBox::Warning);
}
