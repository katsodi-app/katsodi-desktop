<div align="center">

<img src="./.github/assets/logo.svg" alt="Katsodi" width="88" />

# Katsodi for Windows

**Rooms for films, music and conversation, as a fast native app. The Windows client of [Katsodi](https://katsodi.watch), built with C++20 and Qt Quick.**

[![Release](https://img.shields.io/github/v/release/katsodi-app/katsodi-desktop?style=flat-square&label=release&labelColor=0d0d10&color=c6f36b)](https://github.com/katsodi-app/katsodi-desktop/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/katsodi-app/katsodi-desktop/total?style=flat-square&label=downloads&labelColor=0d0d10&color=4d71ff)](https://github.com/katsodi-app/katsodi-desktop/releases)
[![Windows](https://img.shields.io/badge/Windows-10%20·%2011%20x64-0078d4?style=flat-square&logo=windows&logoColor=white&labelColor=0d0d10)](#requirements)
[![Qt](https://img.shields.io/badge/Qt-6.11%20·%20C%2B%2B20-41cd52?style=flat-square&logo=qt&logoColor=white&labelColor=0d0d10)](#tech-stack)
[![Discord](https://img.shields.io/badge/Discord-community-5865f2?style=flat-square&logo=discord&logoColor=white&labelColor=0d0d10)](https://discord.gg/hDpZq49wCU)
[![License](https://img.shields.io/badge/license-AGPL--3.0-534dff?style=flat-square&labelColor=0d0d10)](./LICENSE)

[Download](#download) • [Preview](#preview) • [Features](#features) • [Tech stack](#tech-stack) • [Architecture](#architecture) • [Getting started](#getting-started) • [Building](#building) • [Other platforms](#other-platforms) • [License](#license)

<br/>

<img src="./.github/assets/windows/home.webp" alt="Katsodi Home on Windows" width="100%" />

</div>

---

## Download

**[Download Katsodi-Setup.exe](https://github.com/katsodi-app/katsodi-desktop/releases/latest/download/Katsodi-Setup.exe)** — or use the button on [katsodi.watch/overview](https://katsodi.watch/overview).

The installer needs no administrator rights: it installs for your user into `%LOCALAPPDATA%\Programs\Katsodi`, adds a Start menu entry and an uninstaller. The app updates itself: it downloads a new version, checks its SHA-256 checksum and restarts.

> [!NOTE]
> Accounts are created on the website. On the sign-in screen, **Create an account** and **Forgot password?** open [katsodi.watch](https://katsodi.watch) in your browser; come back to the app and sign in when you are done. Your password goes to the server once and is never stored; the session is kept in Windows Credential Manager.

---

## Preview

<div align="center">
<table>
  <tr>
    <td align="center" colspan="2"><img src="./.github/assets/windows/room.webp" alt="A Katsodi room on Windows with the player and the chat" /><br/><sub><b>A room: player, chat and the people in it</b></sub></td>
  </tr>
  <tr>
    <td align="center" width="50%"><img src="./.github/assets/windows/rooms.webp" alt="Katsodi Rooms" /><br/><sub><b>Rooms</b></sub></td>
    <td align="center" width="50%"><img src="./.github/assets/windows/fandoms.webp" alt="Katsodi Fandoms" /><br/><sub><b>Fandoms</b></sub></td>
  </tr>
  <tr>
    <td align="center" width="50%"><img src="./.github/assets/windows/music.webp" alt="Katsodi Music" /><br/><sub><b>Music</b></sub></td>
    <td align="center" width="50%"><img src="./.github/assets/windows/search.webp" alt="Katsodi search for блич" /><br/><sub><b>Search</b></sub></td>
  </tr>
  <tr>
    <td align="center" width="50%"><img src="./.github/assets/windows/settings.webp" alt="Katsodi Settings" /><br/><sub><b>Settings</b></sub></td>
    <td align="center" width="50%"><img src="./.github/assets/windows/signin.webp" alt="Katsodi Sign in" /><br/><sub><b>Sign in</b></sub></td>
  </tr>
</table>
<sub>The film in the room is <a href="https://peach.blender.org/">Big Buck Bunny</a> © Blender Foundation, CC BY 3.0. The chat in it is sample text.</sub>
</div>

---

## Features

- **Shared player.** YouTube, VK Video, Twitch, Kick, Vimeo, Rutube, OK Video, Google Drive, TikTok, SoundCloud and Spotify play on one shared timeline inside the app. Netflix, HBO Max, Prime Video, Disney+ and Crunchyroll work through each person's own subscription.
- **Voice.** LiveKit voice with WebRTC echo cancellation, noise suppression and automatic gain control, per-person volume and deafen.
- **Screen sharing with sound.** Share a window or a screen at up to 1080p / 30 fps with its sound (Windows process loopback), and draw on top together.
- **Shared browser.** The host opens a browser for the room and decides who may click and type in it.
- **Music.** Charts and collections as playlists, music rooms with Mix, synced lyrics and a full-screen player with a living backdrop.
- **Fandoms.** 150 worlds with posters and Wikipedia excerpts, available offline.
- **Discord Rich Presence**, `katsodi://` links, five palettes with an adaptive background, Russian and English, interface size 90–150 % and a low-resource mode.

---

## Tech stack

| Layer | Technology |
| --- | --- |
| Language | C++20, QML |
| Framework | Qt 6.11.3 (MSVC 2022 x64): Quick, Quick Controls 2, Multimedia, Network, SQL, Shader Tools |
| Media | LiveKit C++ SDK 1.13.1 (voice and screen share), Windows Graphics Capture, process loopback audio |
| Player | Separate `katsodi-player.exe` helper on Microsoft Edge WebView2 (H.264/AAC from Windows) |
| Storage | SQLite through Qt SQL (local library), Windows Credential Manager (session) |
| Build | CMake 3.27+ presets, Ninja, Visual Studio 2022 Build Tools |
| Installer | Inno Setup 6 (per user, no admin rights) |
| Tests | Qt Test (`tst_core`), live voice, screen and player checks |

---

## Architecture

```
katsodi-desktop/
├── src/
│   ├── app/                   # main(), build configuration, Windows resources
│   ├── domain/                # Validated records, search text, deep links
│   ├── application/           # Session and account state
│   ├── infrastructure/        # HTTPS API client, credential stores, local SQLite library
│   ├── presentation/          # List models and controllers exposed to QML
│   ├── media/                 # LiveKit voice and screen engines, player and music controllers
│   ├── platform/              # Windows and Linux specifics behind one interface
│   ├── provider-helper/       # katsodi-player.exe: the WebView2 player window
│   └── browser-helper-linux/  # katsodi-browser: the shared browser host on Linux
├── qml/                       # Shell, controls, screens, theme
├── resources/                 # Fonts, icons, stickers, generated strings, palettes and fandoms
├── shaders/                   # Backdrop and music shaders (compiled to .qsb)
├── installer/katsodi.iss      # Inno Setup script
├── packaging/                 # Linux .desktop, AppStream, AppImage and Flatpak
├── tests/                     # unit/ (Qt Test) and live/ checks
├── tools/                     # Toolchain installers and build wrappers
├── CMakeLists.txt
└── CMakePresets.json          # windows-dev, windows-release, linux-dev, linux-release
```

The app is a client of the shared Katsodi server (`/api/native/v1`). One fixed origin, no redirects followed, a 15-second timeout and a 4 MiB response limit; roles and access are decided on the server. The same code builds the [Linux version](https://github.com/katsodi-app/katsodi-linux).

---

## Getting started

### Requirements

- **Windows** `10` or `11`, x64
- **Visual Studio 2022 Build Tools** with the *Desktop development with C++* workload
- **Python** `3.11+` (installs the pinned toolchain)
- **Node.js** `20+` (optional: only for the helper scripts in `tools/`)
- Microsoft Edge **WebView2 Runtime** (ships with Windows 11)

### Setup

```powershell
# Clone
git clone https://github.com/katsodi-app/katsodi-desktop.git
cd katsodi-desktop

# A folder for the toolchain, outside the repository
$env:KATSODI_TOOLCHAIN = "C:\KatsodiToolchain"
py -m venv "$env:KATSODI_TOOLCHAIN\venv"
& "$env:KATSODI_TOOLCHAIN\venv\Scripts\pip" install cmake ninja

# Pinned Qt, LiveKit and WebView2 SDK (checked by SHA-256)
py tools/install-qt.py $env:KATSODI_TOOLCHAIN
py tools/install-livekit.py $env:KATSODI_TOOLCHAIN
py tools/install-webview2.py $env:KATSODI_TOOLCHAIN
```

### Running in development

```powershell
# Build and run the development preset
powershell -File tools/native.ps1 build windows-dev
powershell -File tools/native.ps1 run windows-dev
```

A development build talks to a local API server at `http://127.0.0.1:8787`. Start it from the [website repository](https://github.com/katsodi-app/katsodi-web) with `npm run native:api`, or set `KATSODI_API_ORIGIN` to another loopback origin. Release builds always use `https://katsodi.watch`.

---

## Testing

```powershell
# Unit tests (Qt Test)
powershell -File tools/native.ps1 test windows-dev
```

The live voice and screen checks (`tools/voice-live-check.mjs`, `tools/screen-live-check.mjs`) mint tokens for a throwaway LiveKit room. They run from the Katsodi monorepo, where they borrow the website's LiveKit server SDK and its `.env.local`.

---

## Building

```powershell
# Release build
powershell -File tools/native.ps1 build windows-release

# Installer: build/installer/Katsodi-Setup.exe (needs Inno Setup)
py tools/install-innosetup.py $env:KATSODI_TOOLCHAIN
powershell -File tools/native.ps1 installer windows-release
```

`tools/release-info.mjs <installer> <download URL>` prints the version, size and SHA-256 that the server's update feed needs.

---

## Other platforms

| Platform | Repository | Get it |
| --- | --- | --- |
| Web | [katsodi-app/katsodi-web](https://github.com/katsodi-app/katsodi-web) | [katsodi.watch](https://katsodi.watch) |
| Windows | this repository | [Katsodi-Setup.exe](https://github.com/katsodi-app/katsodi-desktop/releases/latest) |
| Linux | [katsodi-app/katsodi-linux](https://github.com/katsodi-app/katsodi-linux) | [AppImage](https://github.com/katsodi-app/katsodi-linux/releases/latest) (beta) |
| Android | [katsodi-app/katsodi-mobile-android](https://github.com/katsodi-app/katsodi-mobile-android) | [Katsodi.apk](https://github.com/katsodi-app/katsodi-mobile-android/releases/latest) (beta) |

There is no iOS version yet.

---

## Contributing

Ideas, bug reports and pull requests are welcome in [Issues](https://github.com/katsodi-app/katsodi-desktop/issues); see [CONTRIBUTING.md](./CONTRIBUTING.md), and report security problems privately as [SECURITY.md](./SECURITY.md) describes. Settings → About → **Copy details** gives the version and system information a bug report needs. Join the community on [Discord](https://discord.gg/hDpZq49wCU).

---

## License

**The code is released under the [GNU AGPL-3.0](./LICENSE) with the additional terms in [NOTICE](./NOTICE):** keep the author attribution "Based on Katsodi by Veracept" in the interface and the sources, mark a modified version as different from the original, and do not use the Katsodi name or logo. A modified version you distribute or run for others must be open under the same licence.

- **Covered:** the C++ and QML sources, shaders, build scripts and tests.
- **Not covered:** fandom posters and other images, and the fonts in `resources/fonts` (SIL Open Font License). Third-party components are listed in `resources/licenses/THIRD-PARTY-NOTICES.txt`; image sources are on [katsodi.watch/credits](https://katsodi.watch/credits).

<!-- Katsodi monorepo: desktop/, published as katsodi-desktop (README.linux.md becomes katsodi-linux's README). Obsidian vault index: [[docs/Home]] -->
