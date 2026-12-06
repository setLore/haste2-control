// SPDX-License-Identifier: MIT
#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>

#include "mainwindow.h"

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("haste2-control");
    QApplication::setApplicationDisplayName("Haste 2 Control");
    QApplication::setApplicationVersion(HASTE2_VERSION);
    QApplication::setDesktopFileName("haste2-control");

    QCommandLineParser cli;
    cli.setApplicationDescription("Configure the HyperX Pulsefire Haste 2 Wireless");
    cli.addHelpOption();
    cli.addVersionOption();
    QCommandLineOption shot("screenshot", "Save the window to FILE after a few seconds and quit (for docs).", "FILE");
    cli.addOption(shot);
    cli.process(app);

    MainWindow w;
    w.show();
    if (cli.isSet(shot)) {
        QTimer::singleShot(6000, &w, [&] {
            w.grab().save(cli.value(shot));
            w.close();
        });
    }
    return app.exec();
}
