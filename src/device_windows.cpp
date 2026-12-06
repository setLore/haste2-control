// SPDX-License-Identifier: MIT
// Windows transport: the dongle's vendor collection (Usage Page 0xFF00) through the built-in HID class
// driver. No extra driver is needed. Byte 0 of every report is the report ID, which is also the command
// byte, and all reports are 64 bytes long, so the packets are the same as on Linux.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <hidsdi.h>
#include <setupapi.h>

#include <stdexcept>
#include <vector>

#include "device.h"

namespace haste2 {

struct Device::Transport {
    HANDLE h = INVALID_HANDLE_VALUE;
    OVERLAPPED readOv{};
    OVERLAPPED writeOv{};
    bool readPending = false;
    std::vector<uint8_t> readBuf;
    DWORD inLen = kReportLen, outLen = kReportLen;

    Transport() {
        readOv.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        writeOv.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    }
    ~Transport() {
        if (h != INVALID_HANDLE_VALUE) {
            CancelIo(h);
            if (readPending) {
                DWORD n;
                GetOverlappedResult(h, &readOv, &n, TRUE);
            }
            CloseHandle(h);
        }
        CloseHandle(readOv.hEvent);
        CloseHandle(writeOv.hEvent);
    }
};

namespace {

[[noreturn]] void disconnected() { throw std::runtime_error("receiver disconnected"); }

std::string narrow(const wchar_t *w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n - 1 : 0, '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
    return s;
}

// Is this HID collection the dongle's vendor interface? Returns its report lengths.
bool isVendorCollection(const wchar_t *path, DWORD &inLen, DWORD &outLen) {
    // Access 0 lets us query attributes even of collections Windows keeps open exclusively (mouse, keyboard).
    HANDLE h = CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool ok = false;
    HIDD_ATTRIBUTES attr{};
    attr.Size = sizeof attr;
    if (HidD_GetAttributes(h, &attr) && attr.VendorID == kVendorId && attr.ProductID == kProductId) {
        PHIDP_PREPARSED_DATA pp = nullptr;
        if (HidD_GetPreparsedData(h, &pp)) {
            HIDP_CAPS caps{};
            if (HidP_GetCaps(pp, &caps) == HIDP_STATUS_SUCCESS && caps.UsagePage == 0xFF00 && caps.Usage == 0x01 &&
                caps.OutputReportByteLength > 0 && caps.InputReportByteLength > 0) {
                inLen = caps.InputReportByteLength;
                outLen = caps.OutputReportByteLength;
                ok = true;
            }
            HidD_FreePreparsedData(pp);
        }
    }
    CloseHandle(h);
    return ok;
}

}  // namespace

Device::Device() = default;
Device::~Device() = default;

bool Device::isOpen() const { return t_ && t_->h != INVALID_HANDLE_VALUE; }

bool Device::open() {
    close();
    GUID hidGuid;
    HidD_GetHidGuid(&hidGuid);
    HDEVINFO set = SetupDiGetClassDevsW(&hidGuid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) {
        error_ = "Cannot list HID devices.";
        return false;
    }
    bool found = false;
    SP_DEVICE_INTERFACE_DATA ifd{};
    ifd.cbSize = sizeof ifd;
    for (DWORD i = 0; !found && SetupDiEnumDeviceInterfaces(set, nullptr, &hidGuid, i, &ifd); ++i) {
        DWORD size = 0;
        SetupDiGetDeviceInterfaceDetailW(set, &ifd, nullptr, 0, &size, nullptr);
        if (size == 0) continue;
        std::vector<uint8_t> buf(size);
        auto *detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W *>(buf.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (!SetupDiGetDeviceInterfaceDetailW(set, &ifd, detail, size, nullptr, nullptr)) continue;

        DWORD inLen = 0, outLen = 0;
        if (!isVendorCollection(detail->DevicePath, inLen, outLen)) continue;
        found = true;
        path_ = narrow(detail->DevicePath);
        HANDLE h = CreateFileW(detail->DevicePath, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            error_ = GetLastError() == ERROR_ACCESS_DENIED || GetLastError() == ERROR_SHARING_VIOLATION
                         ? "The receiver is in use by another program. Close NGENUITY and try again."
                         : "Cannot open the receiver (error " + std::to_string(GetLastError()) + ").";
            SetupDiDestroyDeviceInfoList(set);
            return false;
        }
        t_ = std::make_unique<Transport>();
        t_->h = h;
        t_->inLen = inLen;
        t_->outLen = outLen;
    }
    SetupDiDestroyDeviceInfoList(set);
    if (!found) {
        error_ = "Receiver not found. Is the Pulsefire Haste 2 Wireless dongle plugged in?";
        return false;
    }
    drain();
    error_.clear();
    return true;
}

void Device::close() { t_.reset(); }

std::optional<Report> Device::read(int timeoutMs) {
    if (!isOpen()) throw std::runtime_error("receiver not open");
    Transport &t = *t_;
    if (!t.readPending) {
        t.readBuf.assign(t.inLen, 0);
        ResetEvent(t.readOv.hEvent);
        if (!ReadFile(t.h, t.readBuf.data(), t.inLen, nullptr, &t.readOv)) {
            if (GetLastError() != ERROR_IO_PENDING) disconnected();
        }
        t.readPending = true;   // completes now or later; collected below
    }
    // A read that times out stays queued, so no report is lost between calls.
    const DWORD w = WaitForSingleObject(t.readOv.hEvent, timeoutMs < 0 ? INFINITE : DWORD(timeoutMs));
    if (w == WAIT_TIMEOUT) return std::nullopt;
    DWORD got = 0;
    t.readPending = false;
    if (w != WAIT_OBJECT_0 || !GetOverlappedResult(t.h, &t.readOv, &got, FALSE)) disconnected();
    Report r(t.readBuf.begin(), t.readBuf.begin() + got);
    return r;
}

void Device::write(const Report &payload) {
    if (!isOpen()) throw std::runtime_error("receiver not open");
    Transport &t = *t_;
    Report pkt = payload;
    pkt.resize(t.outLen, 0);   // 64: report ID (= command byte) + 63 bytes
    ResetEvent(t.writeOv.hEvent);
    DWORD done = 0;
    if (!WriteFile(t.h, pkt.data(), DWORD(pkt.size()), nullptr, &t.writeOv)) {
        if (GetLastError() != ERROR_IO_PENDING) disconnected();
        if (WaitForSingleObject(t.writeOv.hEvent, 1000) != WAIT_OBJECT_0) {
            CancelIo(t.h);   // also cancels a queued read; restart it next time
            GetOverlappedResult(t.h, &t.writeOv, &done, TRUE);
            if (t.readPending) {
                GetOverlappedResult(t.h, &t.readOv, &done, TRUE);
                t.readPending = false;
            }
            disconnected();
        }
    }
    if (!GetOverlappedResult(t.h, &t.writeOv, &done, FALSE)) disconnected();
}

}  // namespace haste2
