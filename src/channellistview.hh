#ifndef CHANNELLISTVIEW_HH
#define CHANNELLISTVIEW_HH

#include <QWidget>

class Config;
class QSortFilterProxyModel;

namespace Ui {
  class ChannelListView;
}

class QAction;

class ChannelListView : public QWidget
{
  Q_OBJECT

public:
  explicit ChannelListView(Config *config, QWidget *parent = nullptr);
  ~ChannelListView();

protected slots:
  void onAddM17Channel();
  void onAddFMChannel();
  void onAddAMChannel();
  void onAddDMRChannel();
  void onCloneChannel();
  void onRemChannel();
  void onEditChannel(unsigned row);
  void loadChannelListSectionState();
  void storeChannelListSectionState();

public slots:
  /** Creates many channels at once (ChannelGeneratorDialog). */
  void onCreateMultiple();
  /** Shows or hides DMR columns and channel types according to the settings. */
  void updateFeatureVisibility();

private:
  Ui::ChannelListView *ui;
  Config *_config;
  QAction *_addM17, *_createMultiple;
};

#endif // CHANNELLISTVIEW_HH
