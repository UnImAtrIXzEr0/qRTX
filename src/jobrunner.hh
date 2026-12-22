#ifndef JOBRUNNER_HH
#define JOBRUNNER_HH

#include <atomic>
#include <functional>
#include <QString>

class QWidget;

/** Progress callback of a job: percent and an optional text. */
typedef std::function<void(int, const QString &)> JobProgress;

/** Runs a blocking job (e.g. a transfer to the radio) in a worker thread, shows its progress
 * and keeps the GUI responsive. Returns the job's result.
 *
 * Without @c cancelled the job cannot be cancelled and its window cannot be closed (writing to
 * the radio). With it the window has a Cancel button; that button, Esc and closing the window set
 * the flag. The job has to poll it and return, the window stays until then. */
bool runJob(QWidget *parent, const QString &title, std::function<bool(const JobProgress &)> job,
            std::atomic<bool> *cancelled=nullptr);

#endif // JOBRUNNER_HH
