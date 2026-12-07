#!/usr/bin/env bash
# Builds Katsodi-<version>-<arch>.AppImage from a linux-release build tree
# (LINUX_APP_SPEC 10.2): an FHS install into AppDir, Qt and its plugins and
# Qt WebEngine (with QtWebEngineProcess, resources and locales) deployed by
# linuxdeploy's Qt plugin, the desktop file, icon and AppStream data, then
# appimagetool. The tools come from tools/install-appimage-tools.py, pinned
# by SHA-256.
#
#   build-appimage.sh <build dir> <toolchain dir> <x86_64|aarch64>
#
# Optional: KATSODI_SIGN_KEY=<gpg key id> writes a detached signature
# (decision B-5: the owner's key; this script never creates one).
set -euo pipefail

build_dir=${1:?build dir}
toolchain=${2:?toolchain dir}
arch=${3:?arch}
source_dir=$(cd "$(dirname "$0")/../../.." && pwd)
tools="$toolchain/appimage-tools"
qt_dir=${KATSODI_QT_DIR:?KATSODI_QT_DIR is set by native.sh}

for tool in linuxdeploy-$arch.AppImage linuxdeploy-plugin-qt-$arch.AppImage appimagetool-$arch.AppImage; do
  [[ -x "$tools/$tool" ]] || { echo "missing $tools/$tool: run tools/install-appimage-tools.py --arch $arch" >&2; exit 1; }
done

version=$(sed -n 's/^project(KatsodiNative VERSION \([0-9.]*\).*/\1/p' "$source_dir/CMakeLists.txt")
appdir="$build_dir/AppDir"
rm -rf "$appdir"
cmake --build "$build_dir"
cmake --install "$build_dir" --prefix "$appdir/usr"

export PATH="$qt_dir/bin:$PATH"
export QMAKE="$qt_dir/bin/qmake"
export LD_LIBRARY_PATH="$qt_dir/lib:$appdir/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export QML_SOURCES_PATHS="$source_dir/qml"
export EXTRA_QT_MODULES="webenginecore;webenginequick;dbus;waylandclient"
export EXTRA_PLATFORM_PLUGINS="libqwayland.so;libqxcb.so"
# linuxdeploy's own AppImages run without FUSE in containers.
export APPIMAGE_EXTRACT_AND_RUN=1

"$tools/linuxdeploy-$arch.AppImage" --appdir "$appdir" \
  --executable "$appdir/usr/bin/katsodi" \
  --desktop-file "$appdir/usr/share/applications/watch.katsodi.Katsodi.desktop" \
  --icon-file "$appdir/usr/share/icons/hicolor/scalable/apps/watch.katsodi.Katsodi.svg" \
  --plugin qt

out="$build_dir/Katsodi-$version-$arch.AppImage"
ARCH=$arch "$tools/appimagetool-$arch.AppImage" --no-appstream "$appdir" "$out"
sha256sum "$out" | tee "$out.sha256"
if [[ -n "${KATSODI_SIGN_KEY:-}" ]]; then
  gpg --batch --yes --local-user "$KATSODI_SIGN_KEY" --detach-sign --output "$out.sig" "$out"
  echo "signed: $out.sig"
else
  echo "not signed (set KATSODI_SIGN_KEY): the app will not install this file by itself"
fi
