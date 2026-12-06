// SPDX-License-Identifier: MIT
// Checks the packet builders against bytes recorded from NGENUITY and verified on hardware.
#include <cstdio>
#include <string>

#include "device.h"

using namespace haste2;

static int failures = 0;

static std::string hexs(const Report &r) {
    std::string s;
    char b[4];
    for (uint8_t v : r) std::snprintf(b, sizeof b, "%02x ", v), s += b;
    if (!s.empty()) s.pop_back();
    return s;
}

static void expect(const char *name, const Report &got, const std::string &want) {
    const std::string g = hexs(got);
    if (g == want) {
        std::printf("ok   %s\n", name);
    } else {
        std::printf("FAIL %s\n  got  %s\n  want %s\n", name, g.c_str(), want.c_str());
        ++failures;
    }
}

int main() {
    Settings s = Settings::defaults();
    s.active = 2;
    // Same table NGENUITY sent (with profile byte 01 = onboard memory instead of its 00).
    expect("dpi defaults", dpiPacket(s),
           "32 01 01 00 08 1f 02 07 00 ff 00 00 0f 00 00 00 ff 1f 00 ff ff 00 3f 00 00 ff 00 7f 00 ff ff ff");

    s.pollHz = 125;
    s.levels[4].enabled = false;
    s.levels[0].dpi = 26000;
    expect("dpi 125 Hz, level 5 off, 26000", dpiPacket(s),
           "32 01 01 00 40 0f 02 07 02 ff 00 00 0f 00 00 00 ff 1f 00 ff ff 00 3f 00 00 ff 00 7f 00 ff ff ff");

    Settings t = Settings::defaults();
    expect("sensor defaults", sensorPacket(t), "36 01 01 00 00 00 00 00 01");
    t.angleSnap = true;
    t.liftMm = 2;
    expect("sensor snap + 2 mm", sensorPacket(t), "36 01 01 00 01 00 00 02 01");

    expect("led green", ledPacket({0x00, 0xFF, 0x00}), "42 02 01 00 01 e8 03 00 00 00 ff 00");
    expect("led off", ledPacket({}), "42 02 01 00 00 e8 03 00 00 00 00 00");

    expect("notification dpi", Report{0xFB, 0x08, 0x03, 0x3F}, "fb 08 03 3f");
    const Notification n = parseNotification({0xFB, 0x08, 0x03, 0x3F});
    if (n.kind != Notification::DpiLevel || n.level != 3) {
        std::puts("FAIL parse dpi notification");
        ++failures;
    }

    std::printf("%s\n", failures ? "FAILED" : "all tests passed");
    return failures ? 1 : 0;
}
