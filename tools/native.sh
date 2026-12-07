#!/usr/bin/env bash
# Runs CMake for the desktop client on Linux: the twin of tools/native.ps1
# (LINUX_APP_SPEC section 8.3).
#
#   desktop/tools/native.sh configure linux-dev
#   desktop/tools/native.sh build     linux-dev [target]
#   desktop/tools/native.sh test      linux-dev
#   desktop/tools/native.sh run       linux-dev
#   desktop/tools/native.sh install   linux-release <prefix>
#   desktop/tools/native.sh appimage  linux-release
#       (stages an FHS tree and packs build/appimage/Katsodi-<version>-<arch>.AppImage
#        with the pinned linuxdeploy: python3 tools/install-appimage-tools.py <toolchain>)
#   desktop/tools/native.sh flatpak
#       (flatpak-builder with packaging/flatpak/watch.katsodi.Katsodi.yml)
#
# Toolchain (see docs/en/Features/Native Linux Client.md):
#   KATSODI_TOOLCHAIN   folder with Qt/6.11.3/gcc_64 (or gcc_arm64) and livekit/,
#                       default: the KatsodiToolchain folder next to the repository,
#                       else ~/katsodi-toolchain.
#   KATSODI_BUILD_ROOT  where build folders go (default desktop/build);
#                       useful when the source sits on a slow mounted drive.
#   GCC 13+ or Clang 18+, CMake 3.27+, Ninja.
set -euo pipefail

action="${1:-}"
preset="${2:-linux-dev}"
extra="${3:-}"
case "$action" in configure|build|test|run|install|appimage|flatpak) ;; *)
  sed -n '2,20p' "$0"; exit 2 ;;
esac
case "$preset" in linux-dev|linux-release) ;; *) echo "preset must be linux-dev or linux-release" >&2; exit 2 ;; esac

source_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
case "$(uname -m)" in
  aarch64|arm64) qt_folder=gcc_arm64; livekit_arch=arm64; appimage_arch=aarch64 ;;
  *) qt_folder=gcc_64; livekit_arch=x64; appimage_arch=x86_64 ;;
esac
# The folder next to the repository counts only when it holds the Linux Qt
# (on a dual-boot or WSL machine it may hold the Windows toolchain only).
if [[ -n "${KATSODI_TOOLCHAIN:-}" ]]; then toolchain="$KATSODI_TOOLCHAIN"
elif [[ -d "$source_dir/../../KatsodiToolchain/Qt/6.11.3/$qt_folder" ]]; then
  toolchain="$(cd "$source_dir/../../KatsodiToolchain" && pwd)"
else toolchain="$HOME/katsodi-toolchain"; fi
qt="$toolchain/Qt/6.11.3/$qt_folder"
if [[ ! -d "$qt/lib/cmake/Qt6" ]]; then
  echo "Qt 6.11.3 ($qt_folder) not found in $qt. Run: python3 desktop/tools/install-qt.py \"$toolchain\"" >&2
  exit 1
fi
export KATSODI_QT_DIR="$qt"
export PATH="$qt/bin:$PATH"
livekit="$toolchain/livekit/1.13.1/livekit-sdk-ubuntu-22.04-$livekit_arch-1.13.1"
if [[ -d "$livekit/lib/cmake/LiveKit" ]]; then export KATSODI_LIVEKIT_DIR="$livekit"
else echo "warning: LiveKit SDK not found: building without voice (python3 tools/install-livekit.py \"$toolchain\")" >&2; fi
ubolite="$toolchain/ubolite/2026.1116.1650"
if [[ -f "$ubolite/manifest.json" ]]; then export KATSODI_UBOLITE_DIR="$ubolite"; fi

build_dir="${KATSODI_BUILD_ROOT:-$source_dir/build}/$preset"
configure() { cmake --preset "$preset" -S "$source_dir" -B "$build_dir"; }
ensure() { [[ -f "$build_dir/CMakeCache.txt" ]] || configure; }

cd "$source_dir"
case "$action" in
  configure) configure ;;
  build)
    ensure
    if [[ -n "$extra" ]]; then cmake --build "$build_dir" --target "$extra"; else cmake --build "$build_dir"; fi ;;
  test)
    ensure
    # The keyring test needs an unlocked Secret Service: run in a private
    # D-Bus session with a throwaway gnome-keyring when both are installed,
    # so the result never depends on (or touches) the desktop's own keyring.
    if command -v dbus-run-session >/dev/null && command -v gnome-keyring-daemon >/dev/null; then
      (cd "$build_dir" && dbus-run-session -- bash -c         'keyrings=$(mktemp -d); trap "rm -rf \"$keyrings\"" EXIT
         eval "export $(printf katsodi-test | XDG_DATA_HOME="$keyrings" gnome-keyring-daemon --unlock --replace --components=secrets 2>/dev/null)"
         ctest --output-on-failure')
    else
      (cd "$build_dir" && ctest --output-on-failure)
    fi ;;
  run) ensure; exec "$build_dir/katsodi" ;;
  install)
    [[ -n "$extra" ]] || { echo "install needs a prefix" >&2; exit 2; }
    ensure; cmake --build "$build_dir"; cmake --install "$build_dir" --prefix "$extra" ;;
  appimage)
    [[ "$preset" == linux-release ]] || { echo "the AppImage is built from linux-release only" >&2; exit 2; }
    exec "$source_dir/packaging/linux/appimage/build-appimage.sh" "$build_dir" "$toolchain" "$appimage_arch" ;;
  flatpak)
    manifest="$source_dir/packaging/flatpak/watch.katsodi.Katsodi.yml"
    command -v flatpak-builder >/dev/null || { echo "flatpak-builder is required" >&2; exit 1; }
    flatpak-builder --user --force-clean --install-deps-from=flathub \
      "${KATSODI_BUILD_ROOT:-$source_dir/build}/flatpak" "$manifest" ;;
esac
