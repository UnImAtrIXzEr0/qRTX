#include "jobrunner.hh"
#include <QProgressDialog>
#include <QApplication>
#include <QThread>
#include <QtConcurrent>

/* Runs a blocking job in a worker thread, shows its progress and keeps the GUI responsive. The job
 * reports progress in percent and a text through the given callback. It cannot be cancelled. */

bool
runJob(QWidget *parent, const QString &title, std::function<bool(const JobProgress &)> job) {
  QProgressDialog progress(title, QString(), 0, 100, parent);
  progress.setWindowTitle(title);
  progress.setWindowModality(Qt::WindowModal);
  progress.setMinimumDuration(0);
  progress.setAutoClose(false);
  progress.setValue(0);
  JobProgress report = [&progress](int percent, const QString &text) {
    QMetaObject::invokeMethod(&progress, [&progress, percent, text]() {
      progress.setValue(percent);
      if (! text.isEmpty())
        progress.setLabelText(text);
    }, Qt::QueuedConnection);
  };
  QFuture<bool> future = QtConcurrent::run([job, report]() { return job(report); });
  while (! future.isFinished()) {
    QApplication::processEvents(QEventLoop::AllEvents, 50);
    QThread::msleep(10);
  }
  QApplication::processEvents();
  return future.result();
}

