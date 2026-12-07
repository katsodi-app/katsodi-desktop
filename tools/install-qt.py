"""Installs the pinned Qt build for the desktop client from the official Qt
repository (download.qt.io), without the Qt online installer or an account.

    python desktop/tools/install-qt.py <toolchain-directory> [--host windows|linux] [--arch x64|arm64]

Downloads only the packages Katsodi needs, verifies every archive against
the SHA-1 published next to it, and extracts it with 7-Zip. Result:
<toolchain-directory>/Qt/6.11.3/msvc2022_64 (Windows) or .../gcc_64 and
.../gcc_arm64 (Linux), used by CMakePresets.json through the KATSODI_QT_DIR
environment variable. Host and architecture default to this computer's.

Linux also gets Qt WebEngine (the provider player and the shared browser,
LINUX_APP_SPEC section 9.7) from Qt's own extensions repository. That
prebuilt WebEngine has no H.264/AAC decoders; release builds replace it
with tools/build-qtwebengine.sh (decision E-2).

aqtinstall 3.3.0 does not understand the per-architecture repository
layout Qt introduced for 6.11 (qt6_6113/qt6_6113_msvc2022_64), hence this
small script. It downloads over HTTPS and follows no other host.
"""
import hashlib
import os
import platform
import re
import shutil
import subprocess
import sys
import urllib.request
import xml.etree.ElementTree as ET

QT_VERSION = "6.11.3"
TAG = QT_VERSION.replace(".", "")
REPOSITORY = "https://download.qt.io/online/qtsdkrepository/"
# The base package minus documentation, plus the add-ons the client uses:
# WebP artwork, Qt Multimedia, shader tools for effects, WebSockets for
# Realtime invalidation. Linux adds Qt WebEngine's QML dependencies.
ADDONS = ["qtimageformats", "qtmultimedia", "qtshadertools", "qtwebsockets"]
LINUX_ADDONS = ADDONS + ["qtwebchannel", "qtpositioning"]
SKIP_ARCHIVES = ("qtdoc-",)


def layout(host: str, arch: str):
    """(base URL, package names, install folder, [(extension URL, package)])."""
    if host == "windows":
        qt_arch, folder = "win64_msvc2022_64", "msvc2022_64"
        base = f"{REPOSITORY}windows_x86/desktop/qt6_{TAG}/qt6_{TAG}_{folder}/"
        packages = [f"qt.qt6.{TAG}.{qt_arch}"] + [f"qt.qt6.{TAG}.addons.{a}.{qt_arch}" for a in ADDONS]
        return base, packages, folder, []
    if arch == "arm64":
        qt_arch, folder, repo, engine = "linux_gcc_arm64", "gcc_arm64", "linux_arm64", "arm64"
    else:
        qt_arch, folder, repo, engine = "linux_gcc_64", "gcc_64", "linux_x64", "x86_64"
    base = f"{REPOSITORY}{repo}/desktop/qt6_{TAG}/qt6_{TAG}/"
    packages = [f"qt.qt6.{TAG}.{qt_arch}"] + [f"qt.qt6.{TAG}.addons.{a}.{qt_arch}" for a in LINUX_ADDONS]
    extensions = [(f"{REPOSITORY}{repo}/extensions/qtwebengine/{TAG}/{engine}/",
                   f"extensions.qtwebengine.{TAG}.{qt_arch}")]
    return base, packages, folder, extensions


def fetch(url: str) -> bytes:
    if not url.startswith("https://download.qt.io/"):
        raise SystemExit(f"refusing to download from {url}")
    with urllib.request.urlopen(url, timeout=120) as response:
        return response.read()


def download(url: str, target: str) -> None:
    if not url.startswith("https://download.qt.io/"):
        raise SystemExit(f"refusing to download from {url}")
    with urllib.request.urlopen(url, timeout=120) as response, open(
        target + ".part", "wb"
    ) as out:
        shutil.copyfileobj(response, out, 1 << 20)
    os.replace(target + ".part", target)


def sha1(path: str) -> str:
    digest = hashlib.sha1()
    with open(path, "rb") as handle:
        for block in iter(lambda: handle.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def find_7z() -> str:
    candidates = [
        shutil.which("7z"),
        shutil.which("7za"),
        r"C:\Program Files\7-Zip\7z.exe",
    ]
    for candidate in candidates:
        if candidate and os.path.exists(candidate):
            return os.path.abspath(candidate)
    raise SystemExit("7-Zip (7z.exe, or 7z from p7zip on Linux) is required to extract the Qt archives.")


LINK_ERROR = re.compile(r"^ERROR: Dangerous link via another link was ignored : (\S+) : (\S+)$")


def extract(seven: str, archive: str, target: str) -> None:
    """Extracts one archive. The Linux archives hold library symlink chains
    (libQt6DBus.so -> libQt6DBus.so.6 -> libQt6DBus.so.6.11.3); 7-Zip 22
    and newer skip a link that points through another link and exit with
    status 2. Such a link is made here instead, but only when it stays a
    bare file name in the same folder: anything else stays an error."""
    result = subprocess.run([seven, "x", "-y", "-bso0", "-bsp0", f"-o{target}", archive],
                            capture_output=True, text=True)
    if result.returncode == 0:
        return
    errors = [line.strip() for line in (result.stdout + result.stderr).splitlines() if line.startswith("ERROR:")]
    links = [LINK_ERROR.match(line) for line in errors]
    if result.returncode != 2 or not links or not all(links):
        sys.stderr.write(result.stdout + result.stderr)
        raise SystemExit(f"7-Zip failed on {archive}")
    for match in links:
        path, destination = match.group(1), match.group(2)
        if ".." in path.split("/") or path.startswith("/") or "/" in destination:
            raise SystemExit(f"unsafe link in {archive}: {path} -> {destination}")
        link = os.path.join(target, path)
        if os.path.lexists(link):
            os.remove(link)
        os.symlink(destination, link)


def install(base: str, names: list, cache: str, target: str, seven: str) -> None:
    updates = ET.fromstring(fetch(base + "Updates.xml"))
    index = {
        node.findtext("Name"): node for node in updates.findall("PackageUpdate")
    }
    for name in names:
        package = index.get(name)
        if package is None:
            raise SystemExit(f"package {name} is not in the repository")
        version = package.findtext("Version")
        archives = [
            item.strip()
            for item in (package.findtext("DownloadableArchives") or "").split(",")
            if item.strip() and not item.strip().startswith(SKIP_ARCHIVES)
        ]
        for archive in archives:
            url = f"{base}{name}/{version}{archive}"
            local = os.path.join(cache, archive)
            expected = fetch(url + ".sha1").decode().split()[0].lower()
            if not (os.path.exists(local) and sha1(local) == expected):
                print(f"downloading {archive}", flush=True)
                download(url, local)
            actual = sha1(local)
            if actual != expected:
                os.remove(local)
                raise SystemExit(f"checksum mismatch for {archive}")
            # Qt's ICU archive (Linux) holds bare library files that the
            # online installer puts into lib/.
            extract(seven, local, os.path.join(target, "lib") if archive.startswith("icu-") else target)
            print(f"installed {archive}", flush=True)


def main() -> None:
    args = sys.argv[1:]
    host = "windows" if sys.platform.startswith("win") else "linux"
    arch = "arm64" if platform.machine().lower() in ("aarch64", "arm64") else "x64"
    positional = []
    while args:
        item = args.pop(0)
        if item == "--host" and args:
            host = args.pop(0)
        elif item == "--arch" and args:
            arch = args.pop(0)
        else:
            positional.append(item)
    if len(positional) != 1 or host not in ("windows", "linux") or arch not in ("x64", "arm64"):
        raise SystemExit(__doc__)
    root = os.path.abspath(positional[0])
    base, packages, folder, extensions = layout(host, arch)
    target = os.path.join(root, "Qt", QT_VERSION, folder)
    cache = os.path.join(root, "downloads", f"qt-{TAG}-{folder}")
    os.makedirs(cache, exist_ok=True)
    os.makedirs(target, exist_ok=True)
    seven = find_7z()

    install(base, packages, cache, target, seven)
    for extension_base, name in extensions:
        install(extension_base, [name], cache, target, seven)

    # Prebuilt Qt finds its own files relative to bin/.
    with open(os.path.join(target, "bin", "qt.conf"), "w", encoding="utf-8") as conf:
        conf.write("[Paths]\nPrefix=..\n")
    print(f"Qt {QT_VERSION} ready in {target}")


if __name__ == "__main__":
    main()
