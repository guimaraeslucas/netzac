<div align="center">

<img src="share/icons/netzac-throbber.svg" width="88" height="88" alt="Netzac Navigator animated logo">

# Netzac Navigator

**A fast, tracker-free classic web browser in native C++17 & Qt 6 WebEngine — inspired by Netscape Navigator 4.0 and Mac OS Platinum.**

[![Platforms](https://img.shields.io/badge/Platforms-Windows%20%7C%20Debian%20%7C%20ZacOS%209-685096?style=flat-square)](#cross-platform-support)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-3b2a5e?style=flat-square)](#building-from-source)
[![Qt 6.10 WebEngine](https://img.shields.io/badge/Qt-6.10%20WebEngine-8b72ba?style=flat-square)](#building-from-source)
[![License: GPL-3.0-or-later](https://img.shields.io/badge/License-GPL--3.0--or--later-8b3a82?style=flat-square)](LICENCE)

[Features](#features) • [Screenshots](#screenshots) • [Cross-Platform Support](#cross-platform-support) • [Building from Source](#building-from-source) • [Built-in Pages](#built-in-pages--resources) • [Credits](#credits--community)

</div>

---

**Netzac Navigator** (`netzac`, also installed as `zacos9-netzac`) is a lightweight, privacy-focused desktop web browser for **Windows**, **Debian Linux**, and **ZacOS 9**. Built natively in **C++17** with **Qt 6 WebEngine**, it combines modern Chromium web compatibility with the tactile Platinum look of classic **Netscape Navigator 4.0** for **Mac OS 7/8**, complete with `ZacOS 9 System` / `ZacOS 9 Views` typography, crisp pixel-art iconography, and zero telemetry.

<div align="center">
  <img src="docs/screenshots/welcome.png" width="760" alt="Netzac Navigator Welcome page (about:welcome) showing Platinum UI, left tab bar, Mac-style Sites Sidebar, and feature cards">
</div>

---

## Cross-Platform Support

Netzac runs on Windows, Debian Linux, and ZacOS 9. On Linux (including Debian Trixie and ZacOS 9), the **Flatpak package (`br.com.g3pix.netzac`) is the official release**, and the `.deb` package acts as a lightweight wrapper around it so the browser always runs the latest **QtWebEngine** for security and modern web feature compatibility:

| Platform | Packaging & Integration | Notes |
|---|---|---|
| **Windows (10 / 11 x64)** | Portable `.zip` & Inno Setup `.exe` installer | Native `StartMenuInternet` / Default Apps registration, Windows Credential Manager password storage, PowerShell/CMD terminal support, and `.qm` translations. |
| **Debian (Trixie / x86_64 & ARM64)** | Lightweight `.deb` wrapper for the official Flatpak (`zacos9-extra-netzac`) | Starting from `v1.0.18`, the `.deb` package is a wrapper that installs `netzac-launcher` (`/usr/bin/netzac` & `/usr/bin/zacos9-netzac`) linked only against Qt 6 Core/Gui/Widgets, sets up the official Flatpak repository on first launch (`--user` or `--system`), automatically migrates existing Debian user settings, bookmarks, history, and profile data, keeps Flatpak synced on `.deb` upgrades, and cleanly removes Flatpak on `apt remove`/`purge`. |
| **Linux Flatpak (x86_64 & ARM64)** | **Official Linux Release** — `.flatpak` bundle & signed OSTree repo (`br.com.g3pix.netzac`) | Keeps **QtWebEngine** on the latest supported release for timely security patches and modern web capabilities via Flathub's `org.kde.Platform` **6.11** runtime and `io.qt.qtwebengine.BaseApp`, with CUPS printing, GPU devices, host filesystem access, automatic daily updates, and the host shell integrated terminal via `flatpak-spawn --host`. |
| **ZacOS 9** | Native `zacos9` Platinum style & Flatpak / wrapper package | Built-in ZacOS Keychain integration, `zacos9-session` compositor support, global menu integration, and `ZacOS 9 System` / `ZacOS 9 Views` fonts. |

---

## Features

Taken directly from Netzac's built-in `about:welcome` guide and core engine:

- **Fast & Tracker-Free** — Focused on speed and privacy, with zero telemetry, no background analytics, and no built-in tracking scripts.
- **Multi-Tab Workspace** — Switch between a collapsible **left tab bar** (classic Internet Explorer 4.5 for Mac style) or a **top tab bar**, drag tabs to reorder, detach tabs into separate windows (preserving history), or merge tabs back into another window.
- **Integrated Terminal (`about:terminal`)** — Browse the web and run shell commands side by side in a tab, a separate window, or the slide-out sidebar (PowerShell / Command Prompt on Windows; PTY shell on Linux/ZacOS 9).
- **Mac-Style Sites Sidebar** — Keep favorite web apps, documentation, Wikipedia, Gemini, or `about:terminal` open in an Internet Explorer for Mac–inspired slide-out sidebar.
- **Bottom-Bar Quick Links** — Configure one-click status-bar shortcuts for your own Mail (`about:mail`), Chat (`about:chat`), and Git repositories (`about:git`).
- **Built-In Ad Blocker** — Block intrusive ads, trackers, and malicious domains natively using **EasyList**, **EasyPrivacy**, and **URLHaus** filter lists (auto-refreshed daily or on demand).
- **Calm Mode & Reader View** — Strip page clutter or switch to a clean `Readability.js` reader layout with per-site exclusions.
- **Energy Saver & Credential Storage** — Freeze and discard inactive background tabs automatically, and store saved passwords securely in **Windows Credential Manager** or **ZacOS Keychain**.
- **Localized in 11 Languages** — English (`en`), Arabic (`ar`), German (`de`), Spanish (`es`), Canadian French (`fr_CA`), French (`fr_FR`), Italian (`it`), Japanese (`ja`), Portuguese (`pt`), Russian (`ru`), and Simplified Chinese (`zh_CN`).

---

## Screenshots

<table>
  <tr>
    <td align="center" width="50%">
      <img src="docs/screenshots/navigator.png" alt="Netzac Navigator start page (about:navigator) with Platinum toolbar and search bar"><br>
      <sub><b>Navigator Start Page (<code>about:navigator</code>)</b> — Classic Platinum chrome, custom scrollbars, and quick search.</sub>
    </td>
    <td align="center" width="50%">
      <img src="docs/screenshots/terminal.png" alt="Netzac Navigator integrated terminal (about:terminal) running PowerShell inside a browser tab"><br>
      <sub><b>Integrated Terminal (<code>about:terminal</code>)</b> — Full interactive shell inside a tab, window, or sidebar.</sub>
    </td>
  </tr>
</table>

---

## Building from Source

### Debian Trixie / ZacOS 9

Starting from **v1.0.18**, the **Flatpak package (`br.com.g3pix.netzac`) is the official Linux version** of Netzac, and the Debian `.deb` package (`zacos9-extra-netzac`) is strictly a lightweight **wrapper** that installs, updates, and launches that Flatpak package. We require Flatpak as the primary runtime on Debian/ZacOS 9 because **QtWebEngine must always stay on the newest available version**—both for **security** (receiving up-to-date Chromium security fixes) and for **modern web features and compatibility**—whereas Debian Trixie's system repositories ship an older, static Qt 6 WebEngine release.

Building the native binary directly from source remains supported for local development and testing: 

Install build dependencies:

```sh
sudo apt install meson ninja-build pkg-config gettext libwayland-dev -y
sudo apt install -t trixie-backports qt6-base-dev qt6-webchannel-dev qt6-webengine-dev -y

dpkg-query -W -f='${Package} ${Version}\n' qt6-base-dev qt6-webengine-dev
```

Configure, compile, and run:

```sh
meson setup build
ninja -C build
./build/shell/netzac/zacos9-netzac
```

On Linux, after installation the browser is available as both `netzac` and `zacos9-netzac`.

To test translations before installing system-wide:

```sh
ninja -C build zacos9-netzac-gmo
DESTDIR="$PWD/stage" ninja -C build install
ZACOS9_LOCALEDIR="$PWD/stage/usr/local/share/locale" ./build/shell/netzac/zacos9-netzac
```

To install for the current user or build a `.deb` package:

```sh
# Install for the current user (~/.local/bin, ~/.local/share/applications)
./scripts/install-user.sh

# Build the lightweight Debian Flatpak wrapper package (build/packages/zacos9-extra-netzac_<version>_<arch>.deb)
./scripts/build-deb.sh 1.0.18
```

### Flatpak (Linux x86_64 & ARM64)

The Flatpak manifest uses the Flathub `org.kde.Platform` **6.11** runtime together with the matching `io.qt.qtwebengine.BaseApp`, so Qt 6 WebEngine is provided prebuilt and Chromium is not compiled locally.

```sh
flatpak remote-add --if-not-exists --user flathub https://flathub.org/repo/flathub.flatpakrepo
flatpak install --user -y flathub \
  org.kde.Platform//6.11 org.kde.Sdk//6.11 io.qt.qtwebengine.BaseApp//6.11

flatpak-builder --user --force-clean --disable-rofiles-fuse \
  --install-deps-from=flathub --repo=flatpak-repo flatpak-build-dir \
  packaging/flatpak/br.com.g3pix.netzac.yml

flatpak build-bundle --runtime-repo=https://flathub.org/repo/flathub.flatpakrepo \
  flatpak-repo netzac.flatpak br.com.g3pix.netzac master
  
flatpak install --user netzac.flatpak
```

The Flatpak exports `/app/bin/netzac`, and the app menu entry is shown as **Netzac**. Launch it from the desktop or with `flatpak run br.com.g3pix.netzac`.

Inside the Flatpak sandbox, `about:terminal` detects `/.flatpak-info` / `FLATPAK_ID`, starts the host shell with `flatpak-spawn --host`, and allocates the terminal on the host with `script(1)`. The host keeps its normal prompt, colors, job control, and window resizing, and `bash`, `ssh`, user keys, and host files behave as on a native install. Native Debian and Windows builds keep their existing shell launch path.

#### Flatpak repository with automatic updates

Netzac also ships a signed OSTree repository on GitHub Pages. Add it once, then update with `flatpak update`:

```sh
flatpak remote-add --user netzac https://guimaraeslucas.github.io/netzac/repo/netzac.flatpakrepo
flatpak install --user netzac br.com.g3pix.netzac
flatpak update
```

See [docs/flatpak-ostree-repo.md](docs/flatpak-ostree-repo.md). The repository is built by `.github/workflows/publish-flatpak-repo.yml` on every push to `main` that touches the Flatpak manifest and on version tags, and it is signed with GPG.

### Windows (MSVC 2022 + Qt 6 WebEngine)

Windows builds use **Meson + Ninja** with **MSVC 2022** and **Qt 6 WebEngine**, followed by `windeployqt` to produce a self-contained folder that runs without a Qt installation. `scripts\build-windows.ps1` can also generate a portable `.zip` archive (`-Zip`) and an Inno Setup 6 installer (`-Installer`, via `scripts\netzac.iss`).

Requirements:

- Visual Studio 2022 with the **Desktop development with C++** workload.
- Qt 6 for MSVC 2022 x64 with `qtwebengine`, `qtwebchannel`, and `qtpositioning`:

  ```bat
  aqt install-qt windows desktop 6.8.3 win64_msvc2022_64 -O C:\Qt -m qtwebengine qtwebchannel qtpositioning
  ```

- Meson and Ninja (`python -m pip install meson ninja`).
- [Inno Setup 6](https://jrsoftware.org/isinfo.php) (optional, only required when passing `-Installer`).

```powershell
# Build, deploy Qt runtime, and create a portable ZIP
scripts\build-windows.ps1 -Zip

# Build both the portable ZIP and the Inno Setup installer
scripts\build-windows.ps1 -QtDir C:\Qt\6.8.3\msvc2022_64 -Version 1.0.0 -Zip -Installer
```

The deployed folder is written to `build-windows\dist`. Use `-SkipDeploy` to compile only the executable and `.qm` translations.

---

## Project Structure

```text
netzac/
├── .github/workflows/
│   ├── publish-flatpak-repo.yml      # Signed OSTree repo to GitHub Pages
│   └── release-flatpak.yml           # Single-file .flatpak bundles
├── docs/
│   └── flatpak-ostree-repo.md        # OSTree repo: install, updates, design
├── meson.build
├── meson_options.txt
├── package.conf                      # ZacOS 9 Extras packaging metadata
├── packaging/
│   └── flatpak/br.com.g3pix.netzac.yml # Flathub KDE Qt 6 + QtWebEngine manifest
├── share/
│   ├── applications/netzac.desktop
│   ├── metainfo/br.com.g3pix.netzac.metainfo.xml
│   └── icons/
│       ├── netzac-throbber.svg       # Animated throbber SVG logo
│       ├── netzac.ico
│       └── hicolor/scalable/apps/netzac.svg
├── resources/html/
│   ├── en/                           # Built-in about: HTML pages (source)
│   └── <lang>/                       # ar, de, es, fr_CA, fr_FR, it, ja, pt, ru, zh_CN
├── po/
│   ├── LINGUAS
│   ├── zacos9-netzac.pot
│   └── *.po                          # Localized catalogs
├── scripts/
│   ├── build-deb.sh
│   ├── build-windows.ps1
│   ├── install-user.sh
│   └── netzac.iss                    # Inno Setup installer script
└── shell/netzac/
    ├── main.cpp
    ├── netzacwindow.h / .cpp
    ├── webview.h / .cpp
    ├── widgets.h / .cpp
    ├── dialogs.h / .cpp
    ├── preferences.h / .cpp
    ├── adblocker.h / .cpp
    ├── calmmode.h / .cpp
    ├── hibernation.h / .cpp
    ├── bookmarks.h / .cpp
    ├── history.h / .cpp
    ├── platinum.h / .cpp
    └── i18n.h
```

---

## Built-in Pages & Resources

Built-in `about:` pages are stored as plain HTML templates in `resources/html/<lang>/<filename>.html` and compiled into Qt resources via `shell/netzac/netzac.qrc`:

| Page / File | Route | Purpose |
|---|---|---|
| `index.html` | `about:navigator`, `about:netzac` | Navigator start page with brand heading and search form. |
| `retro-page.html` | — | Shared Platinum shell for built-in pages. |
| `welcome.html` | `about:welcome` | Welcome page with feature cards and credits. |
| `chat-quick-link.html` | `about:chat`, `about:news` | Quick-link guide for Chat / News. |
| `git-quick-link.html` | `about:git`, `about:composer` | Quick-link guide for Git repositories. |
| `mail-quick-link.html` | `about:mail` | Quick-link guide for webmail. |
| `keyboard-shortcuts.html` | `about:help` | Keyboard shortcut reference. |
| `unknown-location.html` | — | Fallback page for unknown `about:` routes. |

---

## Linux / Wayland / NVIDIA Notes

- **Software compositor (`WLR_RENDERER=pixman`)**: On VMs or non-3D GPUs under `zacos9-session`, `main.cpp` sets `Qt::AA_ShareOpenGLContexts` and defaults `QT_QUICK_BACKEND=software` and `QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu --disable-gpu-compositing` so resizing/maximizing remains responsive.
- **GPU-accelerated Wayland (`wlroots` with Mesa or NVIDIA)**: When Wayland and XWayland `DISPLAY` are both active (and `QT_QPA_PLATFORM` permits `xcb`), `main.cpp` selects `QT_QPA_PLATFORM=xcb` automatically to keep full GPU-accelerated web rendering without Wayland backing-store corruption. Pass `-platform wayland` or set `QT_QPA_PLATFORM=wayland` to force native Wayland.
- **Compatibility toggle**: You can toggle **Edit → Preferences → Navigator → Disable GPU hardware acceleration (compatibility mode, restart required)** at any time.

---

## Publishing a Release

GitHub Actions workflows automatically build and attach release artifacts with SHA-256 checksums:

- **Release Debian package**: builds the lightweight `zacos9-extra-netzac_<version>_amd64.deb` and `zacos9-extra-netzac_<version>_arm64.deb` Flatpak wrapper packages on Debian Trixie (`Qt6::Core`, `Qt6::Gui`, `Qt6::Widgets` only; zero WebEngine runtime dependency), pointing to the official Flatpak release.
- **Release Windows package**: builds `zacos9-netzac_<version>_windows-x64.zip` (portable) and `zacos9-netzac_<version>_windows-x64-setup.exe` (Inno Setup installer) on `windows-latest`, with built-in daily auto-update checks against GitHub Releases.
- **Release Flatpak bundle & OSTree repository**: `.github/workflows/publish-flatpak-repo.yml` compiles NetZac once per architecture (`x86_64` and `aarch64`), exports both the single-file `.flatpak` release bundles (`zacos9-netzac_<version>_x86_64.flatpak` and `zacos9-netzac_<version>_aarch64.flatpak`) and the signed OSTree repository to GitHub Pages (`https://guimaraeslucas.github.io/netzac/repo/`), so users receive updates automatically via `flatpak update` and the in-app daily Flatpak updater. See [docs/flatpak-ostree-repo.md](docs/flatpak-ostree-repo.md).

```sh
git tag v1.0.0
git push origin v1.0.0
```

---

## Credits & Community

Netzac started as an initial idea by **Lucas Guimarães**. Contributions, bug reports, and pull requests are welcome at:
<https://github.com/guimaraeslucas/netzac>

Special thanks to **Adam Lawson (@chromasystemprofessional)** for creating the **ZacOS 9** project.
