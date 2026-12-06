// SPDX-License-Identifier: MIT
// Linux transport: the dongle's vendor interface through /dev/hidrawN.
#include "device.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>

#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

namespace fs = std::filesystem;

namespace haste2 {

struct Device::Transport {
    int fd = -1;
    ~Transport() {
        if (fd >= 0) ::close(fd);
    }
};

namespace {
std::string slurp(const fs::path &p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}
}  // namespace

Device::Device() = default;
Device::~Device() = default;

bool Device::isOpen() const { return t_ && t_->fd >= 0; }

bool Device::open() {
    close();
    char id[64];
    std::snprintf(id, sizeof id, "HID_ID=0003:%08X:%08X", kVendorId, kProductId);
    std::error_code ec;
    for (const auto &e : fs::directory_iterator("/sys/class/hidraw", ec)) {
        const std::string uevent = slurp(e.path() / "device/uevent");
        const std::string desc = slurp(e.path() / "device/report_descriptor");
        // The vendor interface's report descriptor starts with Usage Page 0xFF00 (06 00 FF).
        if (uevent.find(id) == std::string::npos || desc.size() < 3 ||
            desc.compare(0, 3, "\x06\x00\xff", 3) != 0)
            continue;
        path_ = "/dev/" + e.path().filename().string();
        const int fd = ::open(path_.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) {
            error_ = errno == EACCES
                         ? "No permission for " + path_ + ". Install the udev rule (see README)."
                         : "Cannot open " + path_ + ": " + std::strerror(errno);
            return false;
        }
        t_ = std::make_unique<Transport>();
        t_->fd = fd;
        drain();
        error_.clear();
        return true;
    }
    error_ = "Receiver not found. Is the Pulsefire Haste 2 Wireless dongle plugged in?";
    return false;
}

void Device::close() { t_.reset(); }

std::optional<Report> Device::read(int timeoutMs) {
    if (!isOpen()) throw std::runtime_error("receiver not open");
    pollfd pfd{t_->fd, POLLIN, 0};
    const int n = ::poll(&pfd, 1, timeoutMs);
    if (n < 0 && errno != EINTR) throw std::runtime_error("poll failed");
    if (n <= 0) return std::nullopt;
    if (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) throw std::runtime_error("receiver disconnected");
    Report r(kReportLen);
    const ssize_t got = ::read(t_->fd, r.data(), r.size());
    if (got < 0) {
        if (errno == EAGAIN || errno == EINTR) return std::nullopt;
        throw std::runtime_error("receiver disconnected");
    }
    r.resize(size_t(got));
    return r;
}

void Device::write(const Report &payload) {
    if (!isOpen()) throw std::runtime_error("receiver not open");
    Report pkt = payload;
    pkt.resize(kReportLen, 0);
    if (::write(t_->fd, pkt.data(), pkt.size()) < 0) throw std::runtime_error("receiver disconnected");
}

}  // namespace haste2
