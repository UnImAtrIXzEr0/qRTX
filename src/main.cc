#include "application.hh"
#include <QFile>
#include <QTextStream>
#include "mainwindow.hh"
#include <QMessageBox>
#include "logger.hh"
#include "settings.hh"
#include "usbaccess.hh"
#include "shortcuts.hh"
#include "logwindow.hh"
#include "selfupdate.hh"
#include <QSplashScreen>
#include <QElapsedTimer>
#include <QTimer>
#include <QScreen>

#include <QCommandLineParser>

int main(int argc, char *argv[])
{
  // Keep the log of this session for Help > Log, from the very start.
  LogBuffer::install();
  QTextStream out(stderr);
  auto handler = new StreamLogHandler(out, LogMessage::Level::INFO);
  Logger::get().addHandler(handler);

  Application app(argc, argv);

  // Start-up screen, shown while the main window is created. Kept for at least a short moment,
  // so it does not just flicker.
  QPixmap splashImage(":/icons/splash@2x.png");
  splashImage.setDevicePixelRatio(2);
  auto splash = new QSplashScreen(splashImage);
  splash->show();
  app.processEvents();
  QElapsedTimer splashTime; splashTime.start();


  // Parse options
  QCommandLineParser parser;
  parser.addHelpOption();
  parser.addVersionOption();
  parser.addPositionalArgument("codeplug", QCoreApplication::translate("main", "Codeplug file to load."));
  parser.addOption({"loglevel", QCoreApplication::translate("main", "Specifies applications log-level to stdout. Must be one of `trace`, `debug`, `info`, `warning`, `error` or `fatal`."), "loglevel", "info"});
  parser.parse(app.arguments());

  // Handle args (if there are some)
  if (parser.positionalArguments().count()) {
    ErrorStack err;
    if (! app.loadCodeplug(parser.positionalArguments().at(0), err))
      logError() << "Cannot open codeplug file '" << argv[1] << "': " << err.format();
  }

  if (parser.isSet("loglevel")) {
    QString lvl = parser.value("loglevel").toLower();
    if ("trace" == lvl) {
      handler->setMinLevel(LogMessage::Level::TRACE);
    } else if ("debug" == lvl) {
      handler->setMinLevel(LogMessage::Level::DEBUG);
    } else if ("info" == lvl) {
      handler->setMinLevel(LogMessage::Level::INFO);
    } else if ("warning" == lvl) {
      handler->setMinLevel(LogMessage::Level::WARNING);
    } else if ("error" == lvl) {
      handler->setMinLevel(LogMessage::Level::ERROR);
    } else if ("fatal" == lvl) {
      handler->setMinLevel(LogMessage::Level::FATAL);
    }
  }

  // The main window is created behind the start-up screen and shown when it closes.
  auto mainWindow = app.mainWindow();
  QTimer::singleShot(qMax(qint64(0), 1200 - splashTime.elapsed()), &app,
                     [&app, splash, mainWindow]() {
    mainWindow->show();
    splash->finish(mainWindow);
    splash->deleteLater();
    Settings settings;
    if (settings.showDisclaimer()) {
      app.showAbout();
      settings.setShowDisclaimer(false);
    }
    Shortcuts::askAtStart(mainWindow);
    SelfUpdate::offerReplaceInstalled(mainWindow);
    UsbAccess::checkAtStart(mainWindow);
    mainWindow->checkForUpdates();
  });

  app.exec();

  return 0;
}
