// SPDX-License-Identifier: MIT
// Remembers the last settings written to the mouse (the LED colour and sensor options can't be
// read back from the device). Stored as JSON in ~/.config/haste2/state.json
// (%LOCALAPPDATA%\haste2\state.json on Windows).
#pragma once

#include <QString>

#include "device.h"

namespace haste2 {

QString statePath();
Settings loadSettings();
bool saveSettings(const Settings &s);

QString hex(const Rgb &c);                         // "rrggbb"
bool parseColor(const QString &text, Rgb &out);    // names (red, off, ...) or RRGGBB

}  // namespace haste2
