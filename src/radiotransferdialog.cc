#include "radiotransferdialog.hh"
#include "radio.hh"
#include <QVBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QKeyEvent>
#include <QCloseEvent>

RadioTransferDialog::RadioTransferDialog(const QString &title, Radio *radio, QWidget *parent)
  : QDialog(parent, Qt::Dialog | Qt::CustomizeWindowHint | Qt::WindowTitleHint)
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
  _step->setText(text);
}

void
RadioTransferDialog::keyPressEvent(QKeyEvent *event) {
  if ((! _finished) && (Qt::Key_Escape == event->key())) {
    event->accept();
    return;
  }
  QDialog::keyPressEvent(event);
}

void
RadioTransferDialog::closeEvent(QCloseEvent *event) {
  if (! _finished) {
    event->ignore();
    return;
  }
  QDialog::closeEvent(event);
}

void
RadioTransferDialog::reject() {
  if (_finished)
    QDialog::reject();
}
