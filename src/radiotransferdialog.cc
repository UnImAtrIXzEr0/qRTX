#include "radiotransferdialog.hh"
#include "radio.hh"
#include <QVBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QCloseEvent>

RadioTransferDialog::RadioTransferDialog(const QString &title, Radio *radio, bool reading,
                                         QWidget *parent)
  : QDialog(parent, Qt::Dialog | Qt::CustomizeWindowHint | Qt::WindowTitleHint), _radio(radio)
{
  setWindowTitle(title);
  setObjectName("transferDialog");
  setWindowModality(Qt::ApplicationModal);
  setMinimumWidth(480);

  auto heading = new QLabel(title);
  heading->setObjectName("transferTitle");
  _step = new QLabel(tr("Connecting to the radio..."));
  _step->setWordWrap(true);
  _bar = new QProgressBar();
  _bar->setObjectName("transferBar");
  _bar->setRange(0, 0);
  auto warning = new QLabel(tr("Do not disconnect or switch off the radio until this window "
                               "closes. The radio restarts on its own during the transfer."));
  warning->setObjectName("transferWarning");
  warning->setWordWrap(true);

  auto layout = new QVBoxLayout(this);
  layout->setContentsMargins(24, 20, 24, 22);
  layout->setSpacing(12);
  layout->addWidget(heading);
  layout->addWidget(_step);
  layout->addWidget(_bar);
  layout->addSpacing(4);
  layout->addWidget(warning);

  if (reading && radio && radio->canCancelDownload()) {
    setWindowFlag(Qt::WindowCloseButtonHint);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    _cancel = buttons->button(QDialogButtonBox::Cancel);
    // Not the default button: Enter must not end a running backup.
    _cancel->setAutoDefault(false);
    connect(_cancel, &QPushButton::clicked, this, &RadioTransferDialog::cancel);
    layout->addWidget(buttons);
  }

  if (radio) {
    connect(radio, &Radio::downloadProgress, this, &RadioTransferDialog::onProgress);
    connect(radio, &Radio::uploadProgress, this, &RadioTransferDialog::onProgress);
    connect(radio, &Radio::transferStatus, this, &RadioTransferDialog::onStatus);
    // The transfer starts before this dialog: show the step and progress it has reached.
    QString status = radio->lastTransferStatus();
    if (! status.isEmpty())
      onStatus(status);
    int percent = radio->lastTransferProgress();
    if (percent >= 0)
      onProgress(percent);
  }
}

void
RadioTransferDialog::finish() {
  _finished = true;
  close();
  deleteLater();
}

void
RadioTransferDialog::onProgress(int percent) {
  if ((0 == _bar->maximum()) && (percent > 0))
    _bar->setRange(0, 100);
  _bar->setValue(percent);
}

void
RadioTransferDialog::onStatus(const QString &text) {
  if (_cancelling)
    return;
  _step->setText(text);
}

void
RadioTransferDialog::cancel() {
  if ((nullptr == _cancel) || _cancelling || _finished || _radio.isNull())
    return;
  _radio->cancelDownload();
  onStatus(tr("Cancelling, waiting for the radio..."));
  _cancelling = true;
  _cancel->setEnabled(false);
}

void
RadioTransferDialog::closeEvent(QCloseEvent *event) {
  if (! _finished) {
    event->ignore();
    cancel();
    return;
  }
  QDialog::closeEvent(event);
}

void
RadioTransferDialog::reject() {
  // Esc ends here as well.
  if (_finished)
    QDialog::reject();
  else
    cancel();
}
