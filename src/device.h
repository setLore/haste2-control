// SPDX-License-Identifier: MIT
// Access to the HyperX Pulsefire Haste 2 Wireless dongle (03f0:0f98): hidraw on Linux, the HID API on Windows.
// See docs/PROTOCOL.md for the byte-level protocol.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace haste2 {

constexpr uint16_t kVendorId = 0x03F0;
constexpr uint16_t kProductId = 0x0F98;
constexpr int kReportLen = 64;   // report ID + 63 payload bytes
constexpr int kLevels = 5;

using Report = std::vector<uint8_t>;

struct Rgb {
    uint8_t r = 0, g = 0, b = 0;
    bool operator==(const Rgb &) const = default;
};

struct Level {
    int dpi = 800;          // 200..26000, steps of 50
    Rgb color;              // flashed on the LED when the DPI button selects this level
    bool enabled = true;
};

struct Settings {
    int pollHz = 1000;                  // 1000, 500, 250, 125
    int active = 0;                     // 0-based level index
    std::array<Level, kLevels> levels{};
    bool angleSnap = false;
    int liftMm = 1;                     // 1 or 2
    Rgb led{0x00, 0xFF, 0x00};          // stored LED colour, {0,0,0} = off
    static Settings defaults();
};

struct Battery {
    int percent = 0;
    bool charging = false;
    int millivolts = 0;
};

// Packet builders (pure functions, easy to test). Profile 1 = the mouse's onboard memory.
Report dpiPacket(const Settings &s);
Report sensorPacket(const Settings &s);
Report ledPacket(const Rgb &c);
const std::vector<Report> &initPackets();
bool validPollRate(int hz);

class Device {
public:
    Device();
    ~Device();
    Device(const Device &) = delete;
    Device &operator=(const Device &) = delete;

    // Finds and opens the dongle's vendor interface. On failure returns false and sets error().
    bool open();
    void close();
    bool isOpen() const;
    const std::string &error() const { return error_; }
    const std::string &path() const { return path_; }

    // Raw I/O. read() returns std::nullopt on timeout. Both throw std::runtime_error if the dongle vanished.
    std::optional<Report> read(int timeoutMs);
    void write(const Report &payload);
    void drain();

    // Sends a command and waits for its ACK (FF <token> <cmd> <sub>). Returns false on no ACK.
    bool send(const Report &payload, bool expectAck = true);
    // Sends a request and returns the first reply whose first byte is replyId.
    std::optional<Report> query(const Report &payload, uint8_t replyId, int timeoutMs = 600);

    // High-level commands.
    bool linkUp();                                      // is the mouse connected over RF?
    std::optional<Battery> battery();
    bool readDpi(Settings &s);                          // updates poll/active/levels from the mouse
    bool writeAll(const Settings &s);                   // DPI + sensor + LED to onboard memory
    bool writeLed(const Rgb &c);

private:
    struct Transport;                     // platform specific: device_linux.cpp / device_windows.cpp
    std::unique_ptr<Transport> t_;
    std::string path_;
    std::string error_;
};

// Notifications sent by the mouse (from Device::read()).
struct Notification {
    enum Kind { None, DpiLevel, Sleep, Wake } kind = None;
    int level = -1;
};
Notification parseNotification(const Report &r);

}  // namespace haste2
