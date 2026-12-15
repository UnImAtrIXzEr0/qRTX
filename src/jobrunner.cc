#include "jobrunner.hh"
#include <QProgressDialog>
#include <QApplication>
#include <QThread>
#include <QtConcurrent>
#include <QKeyEvent>
#include <QCloseEvent>

namespace {
/** A progress dialog that cannot be closed while the job runs: neither with Esc nor with the
 * close button of the window. Flashing or cleaning up must not look finished while it is not. */
class JobProgressDialog: public QProgressDialog
{
public:
  JobProgressDialog(const QString &title, QWidget *parent)
    : QProgressDialog(title, QString(), 0, 100, parent,
                      Qt::Dialog | Qt::CustomizeWindowHint | Qt::WindowTitleHint)
  {
    setCancelButton(nullptr);
  }
  bool running = true;

protected:
  void keyPressEvent(QKeyEvent *event) override {
    if (running && (Qt::Key_Escape == event->key())) {
      event->accept();
      return;
    }
    QProgressDialog::keyPressEvent(event);
  }
  void closeEvent(QCloseEvent *event) override {
    if (running) {
      event->ignore();
      return;
    }
    QProgressDialog::closeEvent(event);
  }
  void reject() override {
    if (! running)
      QProgressDialog::reject();
  }
};
}

/* Runs a blocking job in a worker thread, shows its progress and keeps the GUI responsive. The job
 * reports progress in percent and a text through the given callback. It cannot be cancelled. */

bool
runJob(QWidget *parent, const QString &title, std::function<bool(const JobProgress &)> job) {
  JobProgressDialog progress(title, parent);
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
        progress.setLabelText(text + warning);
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

