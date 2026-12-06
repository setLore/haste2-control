// SPDX-License-Identifier: MIT
// Owns the Device on a background thread: reconnects, polls link + battery, forwards DPI-button
// notifications and performs writes, so the UI never blocks on the radio.
#pragma once

#include <QObject>
#include <QTimer>

#include "device.h"

class DeviceWorker : public QObject {
    Q_OBJECT
public:
    explicit DeviceWorker(QObject *parent = nullptr);

public slots:
    void start();                                   // call after moving to the worker thread
    void save(const haste2::Settings &s);           // write everything to the mouse's memory
    void refresh();                                 // re-read DPI table + battery now

signals:
    void receiverChanged(bool present, const QString &message);
    void linkChanged(bool connected);
    void batteryChanged(int percent, bool charging, int millivolts);
    void settingsRead(const haste2::Settings &fromMouse);
    void activeLevelChanged(int level);
    void saveFinished(bool ok, const QString &message);

private:
    void tick();
    bool ensureOpen();
    void lost();
    bool waitForLink(int timeoutMs);
    void readMouse();

    haste2::Device dev_;
    QTimer *timer_ = nullptr;
    bool link_ = false;
    bool receiver_ = false;
    qint64 lastLink_ = 0, lastBattery_ = 0, lastOpenAttempt_ = 0;
};

Q_DECLARE_METATYPE(haste2::Settings)
