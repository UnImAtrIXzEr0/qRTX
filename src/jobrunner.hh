#ifndef JOBRUNNER_HH
#define JOBRUNNER_HH

#include <functional>
#include <QString>

class QWidget;

/** Progress callback of a job: percent and an optional text. */
typedef std::function<void(int, const QString &)> JobProgress;

/** Runs a blocking job (e.g. a transfer to the radio) in a worker thread, shows its progress
 * and keeps the GUI responsive. The job cannot be cancelled. Returns the job's result. */
bool runJob(QWidget *parent, const QString &title, std::function<bool(const JobProgress &)> job);

#endif // JOBRUNNER_HH
