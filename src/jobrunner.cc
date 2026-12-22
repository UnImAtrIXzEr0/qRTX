#include "jobrunner.hh"
#include <QProgressDialog>
#include <QPushButton>
#include <QApplication>
#include <QThread>
#include <QtConcurrent>
#include <QKeyEvent>
#include <QCloseEvent>

namespace {
/** A progress dialog that never closes while the job runs: flashing or cleaning up must not look
 * finished while it is not. Esc and the close button of the window request a cancel if the job can
 * be cancelled and do nothing otherwise. */
class JobProgressDialog: public QProgressDialog
{
public:
  JobProgressDialog(const QString &title, std::atomic<bool> *cancelled, QWidget *parent)
    : QProgressDialog(title, QString(), 0, 100, parent,
                      Qt::Dialog | Qt::CustomizeWindowHint | Qt::WindowTitleHint),
      _cancelled(cancelled)
  {
    if (nullptr == _cancelled) {
      setCancelButton(nullptr);
      return;
    }
    setWindowFlag(Qt::WindowCloseButtonHint);
    // By default cancelled() hides the dialog at once, it has to stay until the job has stopped.
    disconnect(this, SIGNAL(canceled()), this, SLOT(cancel()));
    _button = new QPushButton(QObject::tr("Cancel"));
    _button->setAutoDefault(false);
    setCancelButton(_button);
    connect(this, &QProgressDialog::canceled, this, [this]() { requestCancel(); });
  }

  bool running = true;

  /** Text of the current step, kept back once the user cancelled. */
  void setStep(const QString &text) {
    if (! _requested)
      setLabelText(text);
  }

protected:
  void requestCancel() {
    if ((nullptr == _cancelled) || _requested || (! running))
      return;
    setLabelText(QObject::tr("Cancelling, waiting for the radio..."));
    _requested = true;
    _button->setEnabled(false);
    *_cancelled = true;
  }
  void keyPressEvent(QKeyEvent *event) override {
    if (running && (Qt::Key_Escape == event->key())) {
      event->accept();
      requestCancel();
      return;
    }
    QProgressDialog::keyPressEvent(event);
  }
  void closeEvent(QCloseEvent *event) override {
    if (running) {
      event->ignore();
      requestCancel();
      return;
    }
    QProgressDialog::closeEvent(event);
  }
  void reject() override {
    if (running)
      requestCancel();
    else
      QProgressDialog::reject();
  }

private:
  std::atomic<bool> *_cancelled;
  QPushButton *_button = nullptr;
  bool _requested = false;
};
}

/* Runs a blocking job in a worker thread, shows its progress and keeps the GUI responsive. The job
 * reports progress in percent and a text through the given callback. */

bool
runJob(QWidget *parent, const QString &title, std::function<bool(const JobProgress &)> job,
       std::atomic<bool> *cancelled) {
  JobProgressDialog progress(title, cancelled, parent);
  progress.setWindowTitle(title);
  // Application modal: no other window may start a second access to the radio meanwhile.
  progress.setWindowModality(Qt::ApplicationModal);
  progress.setMinimumDuration(0);
  progress.setAutoClose(false);
  progress.setValue(0);
  // Every job talks to the radio: say clearly that it must stay connected.
  const QString warning = "\n\n" + QObject::tr("Do not disconnect or switch off the radio until "
                                                 "this window closes.");
  progress.setLabelText(title + warning);
  JobProgress report = [&progress, warning](int percent, const QString &text) {
    QMetaObject::invokeMethod(&progress, [&progress, percent, text, warning]() {
      progress.setValue(percent);
      if (! text.isEmpty())
        progress.setStep(text + warning);
    }, Qt::QueuedConnection);
  };
  QFuture<bool> future = QtConcurrent::run([job, report]() { return job(report); });
  while (! future.isFinished()) {
    QApplication::processEvents(QEventLoop::AllEvents, 50);
    QThread::msleep(10);
  }
  progress.running = false;
  QApplication::processEvents();
  return future.result();
}

