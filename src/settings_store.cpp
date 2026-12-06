// SPDX-License-Identifier: MIT
#include "settings_store.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace haste2 {

QString statePath() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/haste2/state.json";
}

QString hex(const Rgb &c) { return QString::asprintf("%02x%02x%02x", c.r, c.g, c.b); }

bool parseColor(const QString &text, Rgb &out) {
    QString s = text.trimmed().toLower();
    if (s.startsWith('#')) s.remove(0, 1);
    static const QHash<QString, QString> named{
        {"red", "ff0000"},  {"green", "00ff00"},   {"blue", "0000ff"}, {"white", "ffffff"},
        {"yellow", "ffff00"}, {"cyan", "00ffff"}, {"magenta", "ff00ff"}, {"orange", "ff8000"},
        {"purple", "8000ff"}, {"pink", "ff40a0"}, {"off", "000000"},    {"black", "000000"}};
    s = named.value(s, s);
    bool ok = s.size() == 6;
    const uint v = s.toUInt(&ok, 16);
    if (!ok || s.size() != 6) return false;
    out = {uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v)};
    return true;
}

Settings loadSettings() {
    Settings s = Settings::defaults();
    QFile f(statePath());
    if (!f.open(QIODevice::ReadOnly)) return s;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    if (o.isEmpty()) return s;
    if (validPollRate(o["poll_hz"].toInt())) s.pollHz = o["poll_hz"].toInt();
    s.active = qBound(0, o["active"].toInt(s.active), kLevels - 1);
    const QJsonArray levels = o["levels"].toArray();
    for (int i = 0; i < kLevels && i < levels.size(); ++i) {
        const QJsonArray l = levels[i].toArray();   // [dpi, "rrggbb", enabled]
        if (l.size() < 3) continue;
        s.levels[i].dpi = qBound(200, l[0].toInt(), 26000);
        parseColor(l[1].toString(), s.levels[i].color);
        s.levels[i].enabled = l[2].toBool();
    }
    s.angleSnap = o["angle_snap"].toBool();
    s.liftMm = o["liftoff_mm"].toInt() == 2 ? 2 : 1;
    if (o.contains("led")) parseColor(o["led"].toString(), s.led);
    return s;
}

bool saveSettings(const Settings &s) {
    QJsonArray levels;
    for (const Level &l : s.levels) levels.append(QJsonArray{l.dpi, hex(l.color), l.enabled});
    const QJsonObject o{{"poll_hz", s.pollHz}, {"active", s.active},       {"levels", levels},
                        {"angle_snap", s.angleSnap}, {"liftoff_mm", s.liftMm}, {"led", hex(s.led)}};
    QDir().mkpath(QFileInfo(statePath()).path());
    QSaveFile f(statePath());
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(QJsonDocument(o).toJson());
    return f.commit();
}

}  // namespace haste2
