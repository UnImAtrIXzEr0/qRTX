#ifndef CONFIGOBJECTTABLEVIEW_HH
#define CONFIGOBJECTTABLEVIEW_HH

#include <QWidget>
#include <functional>
#include "configitemwrapper.hh"

class QHeaderView;
class QSortFilterProxyModel;

namespace Ui {
  class ConfigObjectTableView;
}


class ConfigObjectTableView : public QWidget
{
  Q_OBJECT

public:
  explicit ConfigObjectTableView(QWidget *parent = nullptr);
  ~ConfigObjectTableView();

  GenericTableWrapper *model() const;
  void setModel(GenericTableWrapper *model);

  bool hasSelection() const;
  bool isFilteredOrSorted() const;
  QPair<int,int> selection() const;

  QHeaderView *header() const;
  /** Sets a delegate for one column, e.g. to draw chips. */
  void setColumnDelegate(int column, class QAbstractItemDelegate *delegate);
  /** Shows only the rows (of the model) for which @c accept returns true, an empty function
   * shows all rows. Items cannot be moved while rows are hidden. */
  void setRowFilter(std::function<bool(int)> accept);

public slots:
  /** Applies the row filter again, e.g. after the model changed. */
  void applyRowFilter();

signals:
  void doubleClicked(unsigned row);

protected slots:
  void onMoveItemUp();
  void onMoveItemTenUp();
  void onMoveItemTop();
  void onMoveItemDown();
  void onMoveItemTenDown();
  void onMoveItemBottom();
  void onDoubleClicked(QModelIndex idx);
  void toggleSortFilter(bool sortFilter);

protected:
  QSortFilterProxyModel *proxy() const;
  void watchForRowFilter(class QAbstractItemModel *model);
  bool canMove() const;

private:
  GenericTableWrapper *_model;
  std::function<bool(int)> _rowFilter;
  Ui::ConfigObjectTableView *ui;
};

#endif // CONFIGOBJECTTABLEVIEW_HH
