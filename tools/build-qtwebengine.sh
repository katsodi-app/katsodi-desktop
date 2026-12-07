#!/usr/bin/env bash
# Builds Qt WebEngine 6.11.3 with proprietary codecs (H.264, AAC) for the
# Linux release (LINUX_APP_SPEC decisions D-2 and E-2). The prebuilt Qt
# WebEngine from install-qt.py has no proprietary codecs: development builds
# use it (YouTube's VP9/Opus plays; H.264-only embeds do not).
#
#   tools/build-qtwebengine.sh <toolchain dir> [jobs]
#
# Needs the Qt 6.11.3 gcc build from install-qt.py in the toolchain and the
# Chromium build dependencies (Ubuntu 22.04 container: see the list below).
# The result replaces the WebEngine libraries in that Qt folder; the
# finished tree should be archived with its SHA-256 and reused per Qt patch
# release (risk table, LINUX_APP_SPEC 17). It takes hours.
#
# Licensing: shipping H.264/AAC decoders may need patent licences in some
# countries; the owner accepted this in E-2.
set -euo pipefail

toolchain=${1:?toolchain dir}
jobs=${2:-$(nproc)}
version=6.11.3
arch_folder=$([[ $(uname -m) == aarch64 ]] && echo gcc_arm64 || echo gcc_64)
qt="$toolchain/Qt/$version/$arch_folder"
[[ -x "$qt/bin/qt-cmake" ]] || { echo "Qt $version not found in $qt: run tools/install-qt.py --host linux" >&2; exit 1; }

# Chromium needs these on Ubuntu 22.04 (apt-get install):
#   build-essential ninja-build python3 python3-html5lib nodejs gperf bison flex
#   libnss3-dev libdbus-1-dev libxkbfile-dev libxshmfence-dev libdrm-dev
#   libgbm-dev libxcomposite-dev libxdamage-dev libxrandr-dev libxtst-dev
#   libpulse-dev libasound2-dev libpipewire-0.3-dev libcups2-dev libssl-dev
for tool in ninja gperf bison flex node python3; do
  command -v "$tool" >/dev/null || { echo "missing build tool: $tool" >&2; exit 1; }
done

work="$toolchain/qtwebengine-build"
archive="qtwebengine-everywhere-src-$version.tar.xz"
base="https://download.qt.io/official_releases/qt/${version%.*}/$version/submodules"
mkdir -p "$work"
cd "$work"
if [[ ! -f "$archive" ]]; then
  curl -fL --proto =https -o "$archive" "$base/$archive"
fi
# The checksum Qt publishes beside the archive.
curl -fsL --proto =https -o "$archive.sha256" "$base/$archive.sha256"
sha256sum -c "$archive.sha256"

rm -rf "src" "build"
mkdir src build
tar -xf "$archive" -C src --strip-components=1
cd build
"$qt/bin/qt-cmake" ../src -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$qt" \
  -DFEATURE_webengine_proprietary_codecs=ON \
  -DFEATURE_webengine_system_ffmpeg=OFF \
  -DFEATURE_webengine_kerberos=OFF \
  -DFEATURE_webengine_pepper_plugins=OFF \
  -DFEATURE_webengine_printing_and_pdf=OFF \
  -DFEATURE_webengine_spellchecker=OFF \
  -DFEATURE_webengine_webrtc_pipewire=ON \
  -DFEATURE_qtpdf_build=OFF
cmake --build . --parallel "$jobs"
cmake --install .
echo "Qt WebEngine $version with proprietary codecs installed into $qt"
echo "Archive it: tar -C \"$toolchain/Qt/$version\" -cJf qtwebengine-$version-$arch_folder-codecs.tar.xz $arch_folder && sha256sum *.tar.xz"
