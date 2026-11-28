#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VERSION="${1:-0.1.0}"
PKG_NAME="win11-task-manager"
ARCH="$(dpkg --print-architecture 2>/dev/null || echo amd64)"

BUILD_DIR="$ROOT_DIR/build/deb-build"
STAGE_DIR="$ROOT_DIR/build/deb-stage"
DIST_DIR="$ROOT_DIR/dist"
DEB_FILE="$DIST_DIR/${PKG_NAME}_${VERSION}_${ARCH}.deb"

if [[ ! -f "$ROOT_DIR/assets/icons/hicolor/128x128/apps/win11-task-manager.png" ]]; then
    "$ROOT_DIR/packaging/generate-icons.sh"
fi

rm -rf "$BUILD_DIR" "$STAGE_DIR"
mkdir -p "$BUILD_DIR" "$STAGE_DIR" "$DIST_DIR"

(
    cd "$BUILD_DIR"
    qmake PREFIX=/usr "$ROOT_DIR/win11-task-manager.pro"
    make -j"$(nproc)"
    make install INSTALL_ROOT="$STAGE_DIR"
)

if [[ -f "$STAGE_DIR/usr/bin/$PKG_NAME" ]]; then
    strip --strip-unneeded "$STAGE_DIR/usr/bin/$PKG_NAME" || true
fi

# Documentation & manpage
mkdir -p "$STAGE_DIR/usr/share/doc/$PKG_NAME" "$STAGE_DIR/usr/share/man/man1"
cat > "$STAGE_DIR/usr/share/doc/$PKG_NAME/copyright" <<'EOF'
Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/
Upstream-Name: win11-task-manager
Source: https://github.com/Vivek-k001/win11-task-manager-linux

Files: *
Copyright: 2026 Vivek K
License: MIT
 Permission is hereby granted, free of charge, to any person obtaining a copy
 of this software and associated documentation files (the "Software"), to deal
 in the Software without restriction, including without limitation the rights
 to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 copies of the Software, and to permit persons to whom the Software is
 furnished to do so, subject to the following conditions:
 .
 The above copyright notice and this permission notice shall be included in all
 copies or substantial portions of the Software.
 .
 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 SOFTWARE.
EOF

gzip -9nc "$ROOT_DIR/packaging/win11-task-manager.1" > "$STAGE_DIR/usr/share/man/man1/win11-task-manager.1.gz"

cat <<EOF | gzip -9n > "$STAGE_DIR/usr/share/doc/$PKG_NAME/changelog.gz"
$PKG_NAME ($VERSION) unstable; urgency=medium

  * Initial release.

 -- Vivek K <vk3699010@gmail.com>  $(date -R)
EOF

# Normalize permissions
find "$STAGE_DIR/usr" -type d -exec chmod 755 {} +
find "$STAGE_DIR/usr" -type f -exec chmod 644 {} +
chmod 755 "$STAGE_DIR/usr/bin/$PKG_NAME"

# Compute shared library dependencies if dpkg-shlibdeps is available
DEPS="libqt5widgets5 (>= 5.12.0), libqt5gui5 (>= 5.12.0), libqt5core5a (>= 5.12.0), libc6, libstdc++6"
if command -v dpkg-shlibdeps >/dev/null 2>&1; then
    mkdir -p "$BUILD_DIR/debian"
    cat > "$BUILD_DIR/debian/control" <<EOF
Source: $PKG_NAME
Section: utils
Priority: optional
Maintainer: Vivek K <vk3699010@gmail.com>

Package: $PKG_NAME
Architecture: $ARCH
EOF
    if SHLIBS_OUT="$(cd "$BUILD_DIR" && dpkg-shlibdeps -O "$STAGE_DIR/usr/bin/$PKG_NAME" 2>/dev/null)"; then
        PARSED_DEPS="${SHLIBS_OUT#shlibs:Depends=}"
        if [[ -n "$PARSED_DEPS" ]]; then
            DEPS="$PARSED_DEPS"
        fi
    fi
fi

INSTALLED_SIZE="$(du -ks "$STAGE_DIR/usr" | awk '{print $1}')"
mkdir -p "$STAGE_DIR/DEBIAN"
chmod 755 "$STAGE_DIR" "$STAGE_DIR/DEBIAN"
cat > "$STAGE_DIR/DEBIAN/control" <<EOF
Package: $PKG_NAME
Version: $VERSION
Section: utils
Priority: optional
Architecture: $ARCH
Installed-Size: $INSTALLED_SIZE
Depends: $DEPS
Maintainer: Vivek K <vk3699010@gmail.com>
Homepage: https://github.com/Vivek-k001/win11-task-manager-linux
Description: Windows 11-style Task Manager for Linux
 Lightweight system monitor and process manager for Linux built with C++17
 and Qt5. Provides live CPU, memory, disk, and network charts alongside
 Processes, Users, Details, and Settings views.
EOF
chmod 644 "$STAGE_DIR/DEBIAN/control"

if command -v fakeroot >/dev/null 2>&1; then
    fakeroot dpkg-deb --build "$STAGE_DIR" "$DEB_FILE"
else
    dpkg-deb --root-owner-group --build "$STAGE_DIR" "$DEB_FILE"
fi

echo "Built package: $DEB_FILE"
dpkg-deb --info "$DEB_FILE"
dpkg-deb --contents "$DEB_FILE"

# Also build portable .tar.gz release archive in dist/
TAR_NAME="${PKG_NAME}_${VERSION}_${ARCH}"
TAR_STAGE="$ROOT_DIR/build/$TAR_NAME"
TAR_FILE="$DIST_DIR/${TAR_NAME}.tar.gz"
rm -rf "$TAR_STAGE"
mkdir -p "$TAR_STAGE"
cp "$STAGE_DIR/usr/bin/$PKG_NAME" "$TAR_STAGE/$PKG_NAME"
cp "$ROOT_DIR/README.md" "$ROOT_DIR/LICENSE" "$ROOT_DIR/packaging/win11-task-manager.desktop" "$ROOT_DIR/assets/win11-task-manager.svg" "$TAR_STAGE/"
chmod 755 "$TAR_STAGE/$PKG_NAME"
tar -C "$ROOT_DIR/build" -czf "$TAR_FILE" "$TAR_NAME"
echo "Built archive: $TAR_FILE"
tar -tzvf "$TAR_FILE"
