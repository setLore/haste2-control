// SPDX-License-Identifier: MIT
#include "device.h"

#include <chrono>

namespace haste2 {

namespace {

// Every command is acknowledged with FF 01 <this 12-byte token> <cmd> <sub>.
constexpr uint8_t kAckId = 0xFF;
constexpr int kAckCmdOffset = 14;

int64_t nowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

uint8_t pollByte(int hz) {
    switch (hz) {
    case 500: return 0x10;
    case 250: return 0x20;
    case 125: return 0x40;
    default:  return 0x08;   // 1000 Hz
    }
}

int pollHzFromByte(uint8_t b) {
    switch (b) {
    case 0x08: return 1000;
    case 0x10: return 500;
    case 0x20: return 250;
    case 0x40: return 125;
    default:   return 0;
    }
}

constexpr uint8_t kOnboardProfile = 0x01;   // 0 = RAM only (lost at power-off)

}  // namespace

Settings Settings::defaults() {
    Settings s;
    s.levels = {{{400, {0xFF, 0x00, 0x00}, true},
                 {800, {0x00, 0x00, 0xFF}, true},
                 {1600, {0xFF, 0xFF, 0x00}, true},
                 {3200, {0x00, 0xFF, 0x00}, true},
                 {6400, {0xFF, 0xFF, 0xFF}, true}}};
    return s;
}

bool validPollRate(int hz) { return hz == 1000 || hz == 500 || hz == 250 || hz == 125; }

// 32 01 <profile> 00 <poll> <enabled mask> <active> [dpi_lo dpi_hi R G B] x 5
Report dpiPacket(const Settings &s) {
    uint8_t mask = 0;
    for (int i = 0; i < kLevels; ++i)
        if (s.levels[i].enabled) mask |= uint8_t(1u << i);
    Report p{0x32, 0x01, kOnboardProfile, 0x00, pollByte(s.pollHz), mask, uint8_t(s.active)};
    for (const Level &l : s.levels) {
        const int raw = l.dpi / 50 - 1;   // unit 50 DPI, 0 = 50 DPI
        p.insert(p.end(), {uint8_t(raw & 0xFF), uint8_t(raw >> 8), l.color.r, l.color.g, l.color.b});
    }
    return p;
}

// 36 01 <profile> 00 <angle snap> <angle tune: 00 00> <lift: 0 = 1 mm, 2 = 2 mm> 01
Report sensorPacket(const Settings &s) {
    return {0x36, 0x01, kOnboardProfile, 0x00, uint8_t(s.angleSnap ? 1 : 0), 0x00, 0x00,
            uint8_t(s.liftMm == 2 ? 0x02 : 0x00), 0x01};
}

// 42 02 <profile u16> <mode: 1 solid, 0 off> e8 03 00 00 <R G B>   (42 02 is a write, not a read)
Report ledPacket(const Rgb &c) {
    const bool off = c == Rgb{};
    return {0x42, 0x02, kOnboardProfile, 0x00, uint8_t(off ? 0 : 1), 0xE8, 0x03, 0x00, 0x00, c.r, c.g, c.b};
}

// Sent by NGENUITY at startup. 20 05 is required before 32/36 writes are applied.
const std::vector<Report> &initPackets() {
    static const std::vector<Report> p{{0x40, 0x01, 0x00, 0x00, 0xFF}, {0x20, 0x05}, {0x22, 0x07}};
    return p;
}

Notification parseNotification(const Report &r) {
    if (r.size() < 3 || r[0] != 0xFB) return {};
    if (r[1] == 0x08 && r[2] < kLevels) return {Notification::DpiLevel, r[2]};
    if (r[1] == 0x0A) return {r[2] ? Notification::Wake : Notification::Sleep, -1};
    return {};
}

void Device::drain() {
    while (isOpen() && read(0)) {
    }
}

bool Device::send(const Report &payload, bool expectAck) {
    write(payload);
    if (!expectAck) return true;
    const int64_t deadline = nowMs() + 1000;
    while (nowMs() < deadline) {
        auto r = read(int(deadline - nowMs()));
        if (!r) break;
        if (r->size() > kAckCmdOffset + 1 && (*r)[0] == kAckId && (*r)[kAckCmdOffset] == payload[0] &&
            (*r)[kAckCmdOffset + 1] == payload[1])
            return true;
    }
    return false;
}

std::optional<Report> Device::query(const Report &payload, uint8_t replyId, int timeoutMs) {
    write(payload);
    const int64_t deadline = nowMs() + timeoutMs;
    while (nowMs() < deadline) {
        auto r = read(int(deadline - nowMs()));
        if (!r) break;
        if (!r->empty() && (*r)[0] == replyId) return r;
    }
    return std::nullopt;
}

// 52 01 -> 53 01 <connected>   (answered by the dongle itself)
bool Device::linkUp() {
    auto r = query({0x52, 0x01}, 0x53);
    return r && r->size() > 2 && (*r)[2] == 1;
}

// 50 02 -> 51 02 <percent> <charging> <temp?> 00 <mV lo> <mV hi> 01
std::optional<Battery> Device::battery() {
    auto r = query({0x50, 0x02}, 0x51, 1000);
    if (!r || r->size() < 8) return std::nullopt;
    return Battery{(*r)[2], (*r)[3] != 0, (*r)[6] | ((*r)[7] << 8)};
}

// 32 02 -> 33 02 <poll> <mask> <active> [dpi_lo dpi_hi R G B] x 5
bool Device::readDpi(Settings &s) {
    auto r = query({0x32, 0x02}, 0x33, 1000);
    if (!r || r->size() < 5 + 5 * kLevels || pollHzFromByte((*r)[2]) == 0) return false;
    const Report &d = *r;
    s.pollHz = pollHzFromByte(d[2]);
    s.active = d[4] < kLevels ? d[4] : 0;
    for (int i = 0; i < kLevels; ++i) {
        const uint8_t *l = &d[5 + 5 * i];
        s.levels[i] = {((l[0] | (l[1] << 8)) + 1) * 50, {l[2], l[3], l[4]}, bool(d[3] >> i & 1)};
    }
    return true;
}

bool Device::writeAll(const Settings &s) {
    for (const Report &p : initPackets()) send(p, p[0] != 0x22);   // 22 07 is never acked
    const bool dpi = send(dpiPacket(s));
    const bool sensor = send(sensorPacket(s));
    const bool led = writeLed(s.led);
    return dpi && sensor && led;
}

bool Device::writeLed(const Rgb &c) { return send(ledPacket(c)); }

}  // namespace haste2
