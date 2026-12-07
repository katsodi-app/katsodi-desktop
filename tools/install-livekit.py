"""Installs the pinned LiveKit C++ SDK (prebuilt) for the desktop client.

    python desktop/tools/install-livekit.py <toolchain-directory> [--host windows|linux] [--arch x64|arm64]

Downloads the official build of client-sdk-cpp from GitHub releases
(Windows x64, or Linux x64/arm64 built on Ubuntu 22.04, so it runs on
glibc 2.35 and newer: LINUX_APP_SPEC decision C-4), checks the SHA-256
that GitHub publishes for the asset (pinned below), unpacks it to
<toolchain>/livekit/<version>/ and adds the SDK's Apache-2.0 LICENSE from
the same tag. No Rust toolchain is needed. Host and architecture default
to this computer's.
"""
import hashlib
import os
import platform
import sys
import tarfile
import urllib.request
import zipfile

VERSION = "1.13.1"
ASSETS = {
    ("windows", "x64"): (f"livekit-sdk-windows-x64-{VERSION}", ".zip",
                         "6696ee87c78b958bdbf70e5eb39bf85e1c7528ca2a707e6c13b042c8e4360b9d"),
    ("linux", "x64"): (f"livekit-sdk-ubuntu-22.04-x64-{VERSION}", ".tar.gz",
                       "df818eda28c916873efd2cc280c7fcd7cd81bb1be246617946f19ba6a07bb29d"),
    ("linux", "arm64"): (f"livekit-sdk-ubuntu-22.04-arm64-{VERSION}", ".tar.gz",
                         "b82f81baca79c1510962adef65f5611b10ef9545e1d44a664a5fa29aea451fa0"),
}
LICENSE_URL = f"https://raw.githubusercontent.com/livekit/client-sdk-cpp/v{VERSION}/LICENSE"


def fetch(url: str) -> bytes:
    if not url.startswith(("https://github.com/livekit/", "https://raw.githubusercontent.com/livekit/")):
        raise SystemExit(f"refusing to download from {url}")
    with urllib.request.urlopen(url, timeout=300) as response:
        return response.read()


def safe(name: str) -> None:
    # Refuse absolute paths and traversal inside the archive.
    if name.startswith(("/", "\\")) or ".." in name.replace("\\", "/").split("/"):
        raise SystemExit(f"unsafe path in archive: {name}")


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
    if len(positional) != 1 or (host, arch) not in ASSETS:
        raise SystemExit(__doc__)
    asset, extension, digest = ASSETS[(host, arch)]
    url = f"https://github.com/livekit/client-sdk-cpp/releases/download/v{VERSION}/{asset}{extension}"
    root = os.path.abspath(positional[0])
    downloads = os.path.join(root, "downloads")
    target = os.path.join(root, "livekit", VERSION)
    os.makedirs(downloads, exist_ok=True)
    archive = os.path.join(downloads, asset + extension)
    if not os.path.exists(archive) or hashlib.sha256(open(archive, "rb").read()).hexdigest() != digest:
        print(f"downloading {asset}{extension}", flush=True)
        data = fetch(url)
        if hashlib.sha256(data).hexdigest() != digest:
            raise SystemExit("checksum mismatch: the download is not the pinned SDK")
        with open(archive, "wb") as out:
            out.write(data)
    if extension == ".zip":
        with zipfile.ZipFile(archive) as bundle:
            for name in bundle.namelist():
                safe(name)
            bundle.extractall(target)
    else:
        with tarfile.open(archive, "r:gz") as bundle:
            for member in bundle.getmembers():
                safe(member.name)
                if member.issym() or member.islnk():
                    safe(member.linkname)
            bundle.extractall(target, filter="data")
    sdk = os.path.join(target, asset)
    if not os.path.isdir(sdk):
        # Archives that unpack without the top folder get one.
        raise SystemExit(f"unexpected layout: {sdk} is missing; look inside {target}")
    with open(os.path.join(sdk, "LICENSE"), "wb") as out:
        out.write(fetch(LICENSE_URL))
    print(f"LiveKit C++ SDK {VERSION} ready in {sdk}")


if __name__ == "__main__":
    main()
