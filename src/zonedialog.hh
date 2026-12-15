#ifndef ZONEDIALOG_HH
#define ZONEDIALOG_HH

#include <QDialog>

#include "ui_zonedialog.h"

class Config;
class Zone;
class Channel;


class ZoneDialog: public QDialog, private Ui::ZoneDialog
{
	Q_OBJECT

public:
	ZoneDialog(Config *config, QWidget *parent=nullptr);
	ZoneDialog(Config *config, Zone *zone, QWidget *parent=nullptr);
  ~ZoneDialog();

	Zone *zone();

public slots:
  void accept() override;

protected slots:
	void onAddChannelA();
	void onRemChannelA();

  void onAddChannelB();
	void onRemChannelB();

  void onHideZoneHint();
  void onEditChannelA(unsigned row);
  void onMoveToBank();
  void onCopyToBank();

protected:
	void construct();
  /** Asks for a memory bank other than this one, returns @c nullptr on cancel. */
  Zone *selectTargetBank(const QString &title);
  /** Selected channels of list A. */
  QList<Channel *> selectedChannelsA();

protected:
	Config *_config;
  Zone *_myZone;
  Zone *_zone;
  /** True if this is the bank "Device Memory" (channels saved on the radio). */
  bool _deviceMemory;
  /** Channels to add to other banks when the dialog is accepted (move and copy). */
  QList<QPair<Channel *, Zone *>> _pendingAdds;
};


#endif // ZONEDIALOG_HH
