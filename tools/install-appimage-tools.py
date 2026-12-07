"""Installs the pinned AppImage tools that build Katsodi's AppImage.

    python3 desktop/tools/install-appimage-tools.py <toolchain-directory> [--arch x86_64|aarch64]

linuxdeploy and its Qt plugin collect Qt, Qt WebEngine and their plugins
into the AppDir; appimagetool packs it (LINUX_APP_SPEC 10.2, used by
packaging/linux/appimage/build-appimage.sh). Each file is checked against
the SHA-256 GitHub publishes for it (pinned below) and saved to
<toolchain>/appimage-tools/. linuxdeploy-plugin-qt publishes only a
"continuous" build: when it is replaced the hash no longer matches and
this script stops; update the pin after checking the new release.
"""
import hashlib
import os
import platform
import stat
import sys
import urllib.request

TOOLS = {
    "linuxdeploy": ("https://github.com/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/", {
        "x86_64": "c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d",
        "aarch64": "620095110d693282b8ebeb244a95b5e911cf8f65f76c88b4b47d16ae6346fcff",
    }),
    "linuxdeploy-plugin-qt": ("https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/", {
        "x86_64": "cfc1055b2b9dbc08412b579f20990b7b41a17b61beaa5847dc9477c96c9e9617",
        "aarch64": "d5b5a9020065cefda8c7af7c9500f686b23640eac50c88201a81752c6ee2e49c",
    }),
    "appimagetool": ("https://github.com/AppImage/appimagetool/releases/download/1.9.1/", {
        "x86_64": "ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0",
        "aarch64": "f0837e7448a0c1e4e650a93bb3e85802546e60654ef287576f46c71c126a9158",
    }),
}


def main() -> None:
    args = sys.argv[1:]
    arch = "aarch64" if platform.machine().lower() in ("aarch64", "arm64") else "x86_64"
    if "--arch" in args:
        index = args.index("--arch")
        arch = args[index + 1]
        del args[index:index + 2]
    if len(args) != 1 or arch not in ("x86_64", "aarch64"):
        raise SystemExit(__doc__)
    folder = os.path.join(os.path.abspath(args[0]), "appimage-tools")
    os.makedirs(folder, exist_ok=True)
    for tool, (base, digests) in TOOLS.items():
        name = f"{tool}-{arch}.AppImage"
        target = os.path.join(folder, name)
        if os.path.exists(target) and hashlib.sha256(open(target, "rb").read()).hexdigest() == digests[arch]:
            print(f"{name}: already installed")
            continue
        url = base + name
        if not url.startswith(("https://github.com/linuxdeploy/", "https://github.com/AppImage/")):
            raise SystemExit(f"refusing to download from {url}")
        with urllib.request.urlopen(url, timeout=300) as response:
            data = response.read()
        digest = hashlib.sha256(data).hexdigest()
        if digest != digests[arch]:
            raise SystemExit(f"{name}: SHA-256 {digest} does not match the pinned {digests[arch]}")
        with open(target, "wb") as out:
            out.write(data)
        os.chmod(target, os.stat(target).st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
        print(f"{name}: installed")


if __name__ == "__main__":
    main()
