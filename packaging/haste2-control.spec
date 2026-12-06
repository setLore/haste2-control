Name:           haste2-control
Version:        1.0.1
Release:        1%{?dist}
Summary:        Configure the HyperX Pulsefire Haste 2 Wireless

License:        MIT
URL:            https://github.com/setLore/haste2-control
Source0:        %{url}/archive/v%{version}/%{name}-%{version}.tar.gz

BuildRequires:  cmake >= 3.21
BuildRequires:  gcc-c++
BuildRequires:  qt6-qtbase-devel
BuildRequires:  systemd-rpm-macros
Requires:       hicolor-icon-theme

%description
Settings tool for the HyperX Pulsefire Haste 2 Wireless (2.4 GHz receiver 03f0:0f98):
DPI levels and colours, polling rate, lift-off distance, angle snapping and the LED colour.
Everything is written to the mouse's onboard memory, so it keeps working on any computer
with nothing running in the background. Includes the haste2ctl command-line tool and a
udev rule that gives the logged-in user access to the receiver.

%prep
%autosetup

%build
%cmake -DUDEV_RULES_DIR=%{_udevrulesdir}
%cmake_build

%install
%cmake_install

%check
%ctest

%post
udevadm control --reload >/dev/null 2>&1 || :
udevadm trigger --subsystem-match=hidraw >/dev/null 2>&1 || :

%files
%license LICENSE
%doc README.md docs/PROTOCOL.md
%{_bindir}/haste2-control
%{_bindir}/haste2ctl
%{_datadir}/applications/haste2-control.desktop
%{_datadir}/icons/hicolor/scalable/apps/haste2-control.svg
%{_udevrulesdir}/70-hyperx-pulsefire-haste2.rules

%changelog
* Sun Dec 06 2026 haste2-control contributors - 1.0.1-1
- Linux packages (AppImage, portable tarball, RPM)
- Shorter DPI group title, hint below the table

* Sun Dec 06 2026 haste2-control contributors - 1.0.0-1
- First release
