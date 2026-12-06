// SPDX-License-Identifier: MIT
// haste2ctl: command-line interface, same settings file as the GUI.
#include <QCoreApplication>
#include <QStringList>
#include <QThread>
#include <cstdio>
#include <stdexcept>

#include "device.h"
#include "settings_store.h"

using namespace haste2;

namespace {

int usage() {
    std::puts(
        "haste2ctl " HASTE2_VERSION " - configure a HyperX Pulsefire Haste 2 Wireless\n"
        "All settings are written to the mouse's onboard memory.\n\n"
        "  haste2ctl status                     show settings (DPI table read from the mouse)\n"
        "  haste2ctl battery                    battery level\n"
        "  haste2ctl dpi 400,800,1600           set 1-5 levels (unlisted levels are switched off)\n"
        "  haste2ctl dpi-level N DPI            change one level (1-5)\n"
        "  haste2ctl dpi-colors red,blue,...    per-level DPI flash colours\n"
        "  haste2ctl active N                   make level N current\n"
        "  haste2ctl poll 1000|500|250|125      polling rate in Hz\n"
        "  haste2ctl angle-snap on|off\n"
        "  haste2ctl liftoff 1|2                lift-off distance in mm\n"
        "  haste2ctl led COLOR|off              stored LED colour (name or RRGGBB)\n"
        "  haste2ctl apply                      write all remembered settings again\n"
        "  haste2ctl listen                     print DPI-button events\n");
    return 2;
}

[[noreturn]] void die(const QString &msg) {
    std::fprintf(stderr, "haste2ctl: %s\n", qPrintable(msg));
    std::exit(1);
}

void show(const Settings &s, bool fromMouse) {
    std::printf("polling rate : %d Hz\n", s.pollHz);
    for (int i = 0; i < kLevels; ++i)
        std::printf("  %c level %d: %5d DPI  #%s  %s\n", i == s.active ? '*' : ' ', i + 1, s.levels[i].dpi,
                    qPrintable(hex(s.levels[i].color)), s.levels[i].enabled ? "on" : "off");
    std::printf("angle snap   : %s\nlift-off     : %d mm\n", s.angleSnap ? "on" : "off", s.liftMm);
    std::printf("LED          : %s\n", s.led == Rgb{} ? "off" : qPrintable("#" + hex(s.led)));
    std::printf("(%s)\n", fromMouse ? "DPI table read from the mouse; sensor and LED are the last values written"
                                    : "mouse not reachable: last values written");
}

void waitLink(Device &d) {
    if (d.linkUp()) return;
    std::fprintf(stderr, "mouse is asleep, move it or click (waiting up to 30 s)...\n");
    for (int i = 0; i < 75; ++i) {
        QThread::msleep(400);
        if (d.linkUp()) return;
    }
    die("the mouse never connected to the receiver");
}

int parseInt(const QString &s, int lo, int hi, const char *what) {
    bool ok = false;
    const int v = s.toInt(&ok);
    if (!ok || v < lo || v > hi) die(QString("bad %1 '%2'").arg(what, s));
    return v;
}

int parseDpi(const QString &s) {
    const int v = parseInt(s, 200, 26000, "DPI");
    if (v % 50) die("DPI must be a multiple of 50");
    return v;
}

}  // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const QStringList a = app.arguments().mid(1);
    if (a.isEmpty() || a[0] == "-h" || a[0] == "--help") return usage();
    if (a[0] == "-v" || a[0] == "--version") return std::puts("haste2ctl " HASTE2_VERSION), 0;
    const QString cmd = a[0];
    static const QStringList commands{"status", "battery", "listen", "dpi", "dpi-level", "dpi-colors", "active",
                                      "poll", "angle-snap", "liftoff", "led", "apply"};
    if (!commands.contains(cmd)) {
        std::fprintf(stderr, "haste2ctl: unknown command '%s'\n\n", qPrintable(cmd));
        usage();
        return 2;
    }
    auto arg = [&](int i) -> QString {
        if (i >= a.size()) die("missing argument for " + cmd);
        return a[i];
    };

    Settings s = loadSettings();
    Device d;
    try {
        if (cmd == "status") {
            const bool reached = d.open() && d.linkUp() && d.readDpi(s);
            if (reached) saveSettings(s);
            show(s, reached);
            return 0;
        }
        if (!d.open()) die(QString::fromStdString(d.error()));
        waitLink(d);

        if (cmd == "battery") {
            auto b = d.battery();
            if (!b) die("no battery reply");
            std::printf("battery: %d%%  charging: %s  voltage: %d mV\n", b->percent, b->charging ? "yes" : "no",
                        b->millivolts);
            return 0;
        }
        if (cmd == "listen") {
            std::puts("listening for DPI-button events, Ctrl-C to stop");
            for (;;) {
                auto r = d.read(1000);
                if (!r) continue;
                const Notification n = parseNotification(*r);
                if (n.kind == Notification::DpiLevel)
                    std::printf("DPI level %d (%d DPI)\n", n.level + 1, s.levels[n.level].dpi), std::fflush(stdout);
            }
        }

        d.readDpi(s);   // start from what's on the mouse
        if (cmd == "dpi") {
            const QStringList v = arg(1).split(',');
            if (v.size() > kLevels) die("give 1 to 5 DPI values");
            for (int i = 0; i < kLevels; ++i) {
                s.levels[i].enabled = i < v.size();
                if (i < v.size()) s.levels[i].dpi = parseDpi(v[i]);
            }
            s.active = qMin(s.active, int(v.size()) - 1);
        } else if (cmd == "dpi-level") {
            const int n = parseInt(arg(1), 1, kLevels, "level") - 1;
            s.levels[n].dpi = parseDpi(arg(2));
            s.levels[n].enabled = true;
        } else if (cmd == "dpi-colors") {
            const QStringList v = arg(1).split(',');
            for (int i = 0; i < kLevels && i < v.size(); ++i)
                if (!parseColor(v[i], s.levels[i].color)) die("bad colour '" + v[i] + "'");
        } else if (cmd == "active") {
            const int n = parseInt(arg(1), 1, kLevels, "level") - 1;
            if (!s.levels[n].enabled) die("that level is switched off");
            s.active = n;
        } else if (cmd == "poll") {
            const int hz = parseInt(arg(1), 125, 1000, "polling rate");
            if (!validPollRate(hz)) die("polling rate must be 1000, 500, 250 or 125");
            s.pollHz = hz;
        } else if (cmd == "angle-snap") {
            if (arg(1) != "on" && arg(1) != "off") die("use on or off");
            s.angleSnap = arg(1) == "on";
        } else if (cmd == "liftoff") {
            s.liftMm = parseInt(arg(1), 1, 2, "lift-off distance");
        } else if (cmd == "led") {
            if (!parseColor(arg(1), s.led)) die("bad colour '" + arg(1) + "'");
        } else if (cmd != "apply") {
            return usage();
        }
        if (!d.writeAll(s)) die("the mouse didn't confirm every setting, try again");
        saveSettings(s);
        std::puts("saved to the mouse");
        return 0;
    } catch (const std::exception &e) {
        die(e.what());
    }
}
