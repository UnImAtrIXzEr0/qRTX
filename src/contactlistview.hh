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
  /** Adds a station (callsign) as M17 destination. */
  void onAddStation();
  /** Shows or hides DMR contact types and columns according to the settings. */
  void updateFeatureVisibility();

protected slots:
  /** Shows the rows of the selected type and updates the counts on the filter buttons. */
  void updateTypeFilter();

private:
  /** Type of an entry for the filter: 0 other, 1 reflector or command, 2 station. */
  int destinationType(int row) const;

private:
  Ui::ContactListView *ui;
  Config *_config;
  class QAction *_addReflector;
  class QAction *_addStation;
  class QWidget *_filterBar;
  class QButtonGroup *_filter;
  class QPushButton *_filterButtons[3];
};

#endif // CONTACTLISTVIEW_HH
