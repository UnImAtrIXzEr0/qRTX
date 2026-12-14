#ifndef CONTACTLISTVIEW_HH
#define CONTACTLISTVIEW_HH

#include <QWidget>

class Config;
namespace Ui {
  class ContactListView;
}

class ContactListView : public QWidget
{
  Q_OBJECT

public:
  explicit ContactListView(Config *config, QWidget *parent = nullptr);
  ~ContactListView();

protected slots:
  void onAddDMRContact();
  void onAddM17Contact();
  void onAddDTMFContact();
  void onRemContact();
  void onEditContact(unsigned row);

  void loadHeaderState();
  void storeHeaderState();

public slots:
  /** Opens the M17 reflector directory. */
  void onAddReflector();
  /** Shows or hides DMR contact types and columns according to the settings. */
  void updateFeatureVisibility();

private:
  Ui::ContactListView *ui;
  Config *_config;
  class QAction *_addReflector;
};

#endif // CONTACTLISTVIEW_HH
