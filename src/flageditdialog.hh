#ifndef FLAGEDITDIALOG_HH
#define FLAGEDITDIALOG_HH

#include <QDialog>
#include <QMetaEnum>

namespace Ui {
  class FlagEditDialog;
}

class FlagEditDialog : public QDialog
{
  Q_OBJECT

public:
  explicit FlagEditDialog(QMetaEnum metaFlag, QWidget *parent = nullptr);
  ~FlagEditDialog();

  int value() const;
  void setValue(int value);

  /** @c true once the user pressed OK. The item view commits its editor whenever that is hidden,
   * also after Cancel, Esc or closing the window: the delegate must check this first. */
  bool accepted() const;

public slots:
  void accept() override;

protected:
  void closeEvent(QCloseEvent *event);

private:
  Ui::FlagEditDialog *ui;
  QMetaEnum _metaFlag;
  bool _accepted = false;
};

#endif // FLAGEDITDIALOG_HH
