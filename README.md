# Haste 2 Control

Configure the **HyperX Pulsefire Haste 2 Wireless** on Linux and Windows, without NGENUITY.

Everything is written to the **mouse's onboard memory**. Once saved, your DPI levels, polling rate and LED colour stay
on the mouse after power-off and work on any computer, with nothing running in the background.

![screenshot](docs/screenshot.png)

## Features

- 5 DPI levels (200–26000 DPI): switch each on/off, set its value and the colour the LED flashes when you select it
- Polling rate (1000 / 500 / 250 / 125 Hz)
- Lift-off distance (1 / 2 mm) and angle snapping
- Stored LED colour, or LED off
- Battery level and connection status
- Reads the DPI table back from the mouse, follows the DPI button live
- `haste2ctl` command-line tool for scripts

Supported device: Pulsefire Haste 2 Wireless with its 2.4 GHz receiver (USB `03f0:0f98`). Other HyperX mice are
untested and will not be detected.

## Download

Ready-made downloads are on the [Releases](../../releases) page:

- **Linux, any distro:** `Haste2-Control-x86_64.AppImage` (one file) or `haste2-control-<version>-linux-x86_64.tar.gz`
  (a folder). Install the udev rule from the release once, as shown in the release notes.
- **Fedora:** `sudo dnf install ./haste2-control-<version>-1.fc45.x86_64.rpm` (includes the udev rule).
- **Windows:** `haste2-control-windows-x64.zip`, see below.

To make the Linux downloads yourself, run `packaging/build-appimage.sh` (needs podman) or build the RPM from
`packaging/haste2-control.spec`.

## Windows

Download `haste2-control-windows-x64.zip` from the [Releases](../../releases) page, unzip it anywhere and run
`haste2-control.exe`. No installer or driver is needed. Close NGENUITY first so the two don't fight over the receiver.

To build it yourself: install Visual Studio 2022 (C++ workload), CMake and Qt 6 for MSVC (e.g. with the Qt online
installer), then from a *Developer PowerShell*:

```powershell
cmake -B build -DCMAKE_PREFIX_PATH=C:\Qt\6.8.3\msvc2022_64
cmake --build build --config Release
C:\Qt\6.8.3\msvc2022_64\bin\windeployqt.exe build\Release\haste2-control.exe
```

## Linux: build

Needs CMake ≥ 3.21, a C++20 compiler and Qt 6 (Widgets). No other libraries: the device is accessed through hidraw.

| Distribution | Packages |
|---|---|
| Fedora | `sudo dnf install cmake gcc-c++ qt6-qtbase-devel` |
| Debian / Ubuntu | `sudo apt install cmake g++ qt6-base-dev` |
| Arch | `sudo pacman -S cmake gcc qt6-base` |

```sh
cmake -B build -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build -j
ctest --test-dir build          # optional: packet tests
sudo cmake --install build
sudo udevadm control --reload && sudo udevadm trigger
```

The install step puts the udev rule in `/usr/lib/udev/rules.d/`, which lets the logged-in user access the receiver
without root. Unplug and replug the receiver once after installing. If you install to another prefix, copy
`data/70-hyperx-pulsefire-haste2.rules` to `/etc/udev/rules.d/` yourself.

To try it without installing, run `./build/haste2-control` after installing only the udev rule.

## Usage

Start **Haste 2 Control** from your application menu (or `haste2-control.exe` on Windows), change settings and click **Save to mouse**.
If the mouse is asleep, move it; the app waits for it.

The mouse has a single LED. It shows your stored colour; when you press the DPI button it briefly shows the selected
level's colour, then returns to the stored colour.

Command line:

```sh
haste2ctl status                  # settings (DPI table read from the mouse)
haste2ctl dpi 400,800,1600,3200   # levels; unlisted ones are switched off
haste2ctl dpi-colors red,blue,yellow,green
haste2ctl poll 1000
haste2ctl led cyan                # or: haste2ctl led off / haste2ctl led ff8000
haste2ctl battery
```

Settings that can't be read back from the mouse (LED colour, sensor options) are remembered in
`~/.config/haste2/state.json` (Windows: `%LOCALAPPDATA%\haste2\state.json`).

**Factory reset:** hold the scroll-wheel button and the DPI button for about 5 seconds. This restores the factory DPI
levels and the rainbow LED effect.

## How it works

The protocol was reverse-engineered from USB captures of NGENUITY and from experiments on the hardware.
It is documented in [docs/PROTOCOL.md](docs/PROTOCOL.md). In short: NGENUITY writes this mouse's settings to RAM only
(profile 0), which is why they are lost at power-off; writing the same packets to profile 1 stores them in flash.

## Disclaimer

Not affiliated with or endorsed by HyperX or HP. "HyperX", "Pulsefire" and "NGENUITY" are trademarks of their owners.
Use at your own risk; a factory reset (see above) restores the mouse's defaults.

## License

MIT, see [LICENSE](LICENSE).
