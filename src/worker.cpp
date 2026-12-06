// SPDX-License-Identifier: MIT
#include "worker.h"

#include <QDateTime>
#include <QThread>
#include <stdexcept>

#include "settings_store.h"

using namespace haste2;

namespace {
qint64 now() { return QDateTime::currentMSecsSinceEpoch(); }
}

DeviceWorker::DeviceWorker(QObject *parent) : QObject(parent) {}

void DeviceWorker::start() {
    timer_ = new QTimer(this);
    connect(timer_, &QTimer::timeout, this, &DeviceWorker::tick);
    timer_->start(50);
    tick();
}

bool DeviceWorker::ensureOpen() {
    if (dev_.isOpen()) return true;
    if (now() - lastOpenAttempt_ < 2000) return false;
    lastOpenAttempt_ = now();
    const bool ok = dev_.open();
    if (ok != receiver_ || !ok) {
        receiver_ = ok;
        emit receiverChanged(ok, ok ? QString() : QString::fromStdString(dev_.error()));
    }
    if (ok) lastLink_ = 0;   // check the mouse right away
    return ok;
}

void DeviceWorker::lost() {
    dev_.close();
    receiver_ = false;
    if (link_) emit linkChanged(link_ = false);
    emit receiverChanged(false, tr("Receiver unplugged."));
}

void DeviceWorker::readMouse() {
    Settings s = loadSettings();
    if (dev_.readDpi(s)) {
        saveSettings(s);
        emit settingsRead(s);
    }
    if (auto b = dev_.battery()) emit batteryChanged(b->percent, b->charging, b->millivolts);
    lastBattery_ = now();
}

void DeviceWorker::tick() {
    if (!ensureOpen()) return;
    try {
        if (now() - lastLink_ > 2000) {
            lastLink_ = now();
            const bool up = dev_.linkUp();
            if (up != link_) {
                emit linkChanged(link_ = up);
                if (up) readMouse();
            }
        }
        if (link_ && now() - lastBattery_ > 60000) {
            if (auto b = dev_.battery()) emit batteryChanged(b->percent, b->charging, b->millivolts);
            lastBattery_ = now();
        }
        while (auto r = dev_.read(0)) {
            const Notification n = parseNotification(*r);
            if (n.kind == Notification::DpiLevel) {
                Settings s = loadSettings();
                if (s.active != n.level) {
                    s.active = n.level;
                    saveSettings(s);
                }
                emit activeLevelChanged(n.level);
            } else if (n.kind == Notification::Sleep && link_) {
                emit linkChanged(link_ = false);
            }
        }
    } catch (const std::exception &) {
        lost();
    }
}

bool DeviceWorker::waitForLink(int timeoutMs) {
    const qint64 deadline = now() + timeoutMs;
    while (now() < deadline) {
        if (dev_.linkUp()) {
            if (!link_) emit linkChanged(link_ = true);
            return true;
        }
        QThread::msleep(400);
    }
    return false;
}

void DeviceWorker::save(const Settings &s) {
    if (!ensureOpen()) return emit saveFinished(false, QString::fromStdString(dev_.error()));
    try {
        if (!waitForLink(30000))
            return emit saveFinished(false, tr("The mouse is asleep. Move it or click, then try again."));
        const bool ok = dev_.writeAll(s);
        if (ok) saveSettings(s);
        emit saveFinished(ok, ok ? tr("Saved to the mouse's memory.")
                                 : tr("The mouse didn't confirm every setting. Try again."));
    } catch (const std::exception &) {
        lost();
        emit saveFinished(false, tr("Receiver unplugged."));
    }
}

void DeviceWorker::refresh() {
    if (!ensureOpen()) return;
    try {
        if (dev_.linkUp()) readMouse();
    } catch (const std::exception &) {
        lost();
    }
}
