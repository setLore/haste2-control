#!/bin/sh
# Builds dist/Haste2-Control-x86_64.AppImage and a portable dist/haste2-control-<version>-linux-x86_64.tar.gz inside an Ubuntu 22.04 container, so the result runs on
# distributions with glibc 2.35 or newer. Needs podman (or docker: CONTAINER=docker).
set -eu
cd "$(dirname "$0")/.."
CONTAINER="${CONTAINER:-podman}"
mkdir -p dist
"$CONTAINER" run --rm -v "$PWD:/src:Z" -w /src ubuntu:22.04 sh -euxc '
    export DEBIAN_FRONTEND=noninteractive
    apt-get update -qq
    apt-get install -y -qq cmake g++ qt6-base-dev libgl-dev file wget ca-certificates >/dev/null
    cmake -S . -B /tmp/build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DHASTE2_BUILD_TESTS=ON
    cmake --build /tmp/build -j"$(nproc)"
    ctest --test-dir /tmp/build --output-on-failure
    DESTDIR=/tmp/AppDir cmake --install /tmp/build
    cd /tmp
    wget -q https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage
    wget -q https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage
    chmod +x linuxdeploy*.AppImage
    export APPIMAGE_EXTRACT_AND_RUN=1 QMAKE=/usr/lib/qt6/bin/qmake OUTPUT=Haste2-Control-x86_64.AppImage
    ./linuxdeploy-x86_64.AppImage --appdir /tmp/AppDir \
        -e /tmp/AppDir/usr/bin/haste2-control -e /tmp/AppDir/usr/bin/haste2ctl \
        -d /tmp/AppDir/usr/share/applications/haste2-control.desktop \
        -i /src/data/haste2-control.png \
        --custom-apprun /src/packaging/AppRun \
        --plugin qt --output appimage
    cp Haste2-Control-x86_64.AppImage /src/dist/

    # Portable folder: the same bundle, started through small launchers instead of the AppImage runtime.
    VERSION=$(sed -n "s/^project(haste2-control VERSION \([0-9.]*\).*/\1/p" /src/CMakeLists.txt)
    P=haste2-control-$VERSION-linux-x86_64
    mkdir -p /tmp/$P
    cp -a /tmp/AppDir/usr /tmp/$P/
    install -m 755 /src/packaging/launch-gui.sh /tmp/$P/haste2-control
    install -m 755 /src/packaging/launch-cli.sh /tmp/$P/haste2ctl
    cp /src/data/70-hyperx-pulsefire-haste2.rules /src/LICENSE /src/README.md /tmp/$P/
    tar -C /tmp -czf /src/dist/$P.tar.gz $P
    chown "$(stat -c %u:%g /src)" /src/dist/*
'
ls -l dist/
