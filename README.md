# Cuterfish

**Cuterfish** is Cutefish 1.0 Wayland with the changes made for the
macOS-like "MacShell" setup on a Surface Laptop 2 running CachyOS: a reworked
compositor, toolkit, settings app and core services, the Cutefish Study app,
the glass theme for Cutefish, GTK, Qt/KDE and Firefox, and the MacShell login
screen. One installer builds and installs all of it from source.

```bash
git clone https://github.com/6erk/cuterfish.git
cd cuterfish
./install.sh
```

> `install.sh` clones the Cutefish 1.0 repositories from
> `https://github.com/cutefishos` unless you pass `--repo-base` with your own
> forks (see [Forks and `--repo-base`](#forks-and---repo-base)).

The installer is `install.sh`. It detects the distribution and package
manager, installs the build dependencies, clones the Cutefish 1.0 repositories,
copies the Cuterfish sources over them, builds everything with CMake/Ninja and
installs it into `/usr`. Run it as your normal user; it calls `sudo` when it
needs to.

## What Cuterfish adds

### Desktop (compositor, toolkit, settings, core)

- **Glass desktop**: Cutefish 1.0 with its glass look: continuous corners,
  dock with smart hide, Cutefish icons, glass header buttons and monochrome
  circular window buttons (`ColoredWindowControls=false`) in Cutefish apps,
  the compositor, GTK 3/4, libadwaita, Qt/KDE (Kvantum `CutefishGlass`),
  Firefox and X11 apps under XWayland.
- **Control center**: sized layout in the grouped mode: every symbol-only tile
  is 56×56, the same height as the WLAN and Bluetooth cards, and a 2×2 block
  of symbol tiles is exactly the size of the 2×2 media tile. The free layout
  and saved sizes/orders are kept.
- **Launchpad**: both `Super` keys open the fullscreen app list; the dock
  yields while a window is maximized; the white menu bar stays readable on
  light content; the app info card follows light and dark mode.
- **Login screen (MacShell greeter)**: greetd starts a small sway session with
  the quickshell login screen (`macshell-greeter`): large glass clock, blurred
  wallpaper, avatar and password field. Tap-to-click on the login screen
  follows the Touchpad page of the system settings. Users without a picture
  show the single letter of their name in a coloured circle (the login
  profile stores `avatar: ""` and `avatarNone: true`).
- **Settings › General › Login Manager**: name, picture, wallpaper, 24-hour
  clock, language and clock style for the login screen, with a live preview.
  The Picture dialog has **No Picture** (single letter), stock pictures,
  **Choose File…**, **Cancel** and **Save**.
- **Lock screen**: shows the single letter when the profile has no picture.
- **Services**: dark/light mode follows the system setting and also sets the
  GTK theme (`Cutefish-Light` / Adwaita wrapper) so GTK apps get the glass look
  in both modes.

### Cutefish Study

A native Qt 6 app (no Electron, no WebEngine): notes with live LaTeX
(Tectonic), PDF annotate and organise (Poppler Qt6, Cairo, qpdf), planner with
exam countdowns and `.ics` export, offline study helper "Buffy" (F10) and a
CASIO fx-991DE CW calculator sideline (F9). The window is frameless with
Cutefish window buttons inside the top card, a collapsible nav rail whose
sidebar toggle sits on the rail itself, and a PDF editor with smooth natural
scrolling (eased touchpad scrolling with a short glide on release, one step
per notch for a mouse wheel). Shortcuts: `Ctrl+1..4`, `F8` sidebar, `F9`
calculator, `F10` helper.

### Theme scripts (`system/`)

`60-apply-theme.sh` (Cutefish glass, Kvantum `CutefishGlass`, KDE colours, GTK,
Firefox), `65-apply-all-app-buttons.sh` (window buttons in GTK/Firefox/Aeri
and the shared environment), `71-install-sddm-liquid-glass.sh` (Liquid Glass
SDDM theme, used when SDDM is the display manager), `apply-system.sh` (all
steps in order). Every step backs up what it changes under
`~/.local/share/cutefish-enhancements/backups/`.

## Requirements

- x86_64 Linux with systemd.
- A package manager: `pacman` (Arch Linux, CachyOS), `apt-get` (Debian,
  Ubuntu), `dnf` (Fedora) or `zypper` (openSUSE).
- About 15 GiB free disk space and a network connection (Skia, PDFium,
  libghostty-vt and the LaTeX bundle for Study are downloaded during the
  build).
- A display manager to log in: SDDM is installed and enabled when none is set
  up (disable with `--no-dm`).

## Installation

```bash
./install.sh                            # full desktop + Study + theme + greeter
./install.sh --minimal --jobs 4 --yes   # core desktop only
./install.sh --skip-desktop --skip-deps # only Study, theme and greeter
./install.sh --repo-base https://github.com/your-account   # build from your own forks
./install.sh --dry-run                  # show the plan, change nothing
```

A full build compiles Skia and PDFium and takes 30 minutes or more. Everything
is logged to `<work dir>/install.log` (default `~/cuterfish-build`). After the
install, log out or reboot and choose **Cutefish (Wayland)** at the login
screen.

### Flags

| Flag | What it does |
| --- | --- |
| `--full` | Default. Core desktop, all Cutefish desktop apps (file manager, terminal, text editor, calendar, calculator, clock, system monitor, video player, disk utility, preview, Qt plugins) and Cutefish Study. |
| `--minimal` | Core desktop only (toolkit, framework, icons, core, file manager, terminal, portal, settings, compositor, wallpapers). Does not build the extra apps or Study. |
| `--skip-desktop` | Do not clone, build or install Cutefish. Use it to install or update only Study, the theme and the greeter on a machine that already runs Cutefish. |
| `--skip-study` | Do not build and install Cutefish Study. |
| `--skip-enhancements` | Do not run the theme / GTK / SDDM setup scripts in `system/`. |
| `--no-greeter` | Do not install the MacShell login screen (greetd, sway, quickshell). |
| `--no-xwayland` | Build the compositor without XWayland and skip `xorg-xwayland` / `xwayland`. |
| `--no-dm` | Do not install or enable SDDM. An existing display manager is never changed. |
| `--skip-deps` | Do not install packages; expect every build dependency to be present already. |
| `--repo-base URL` | Git base URL for the Cutefish repositories (default `https://github.com/cutefishos`). Every repository is cloned from `URL/<repo>.git`. Set it to your fork. |
| `-j N`, `--jobs N` | Number of parallel compile jobs (default: CPU count, limited by RAM / 2 GiB). |
| `-d PATH`, `--dir PATH` | Build directory for the clones, the build trees and `install.log`. Default `~/cuterfish-build`. |
| `-y`, `--yes` | Do not ask; pass the non-interactive flag to the package manager. |
| `--dry-run` | Print the detected system, package manager and the plan, then exit without changing anything. Needs no `sudo`. |
| `-h`, `--help` | Show the help text. |

Environment variables: `CUTERFISH_SKIP_*` is not used; `CUTEFISH_SKIP_ENHANCEMENTS=1`
is accepted by the legacy scripts. `CUTEFISH_ALLOW_ROOT=1` allows root only
for automated container tests.

Exit codes: `0` ok, `1` error, `2` bad option, `130` stopped by the user.

### Forks and `--repo-base`

Cuterfish builds against clean clones of the Cutefish 1.0 repositories
(`cutefish-toolkit`, `cutefish-framework`, `icons`, `cutefish-core`,
`filemanager`, `terminal`, `xdg-desktop-portal-cutefish`, `settings`,
`cutefish-compositor`, `wallpapers`, plus the optional apps). The Cuterfish
changes live in `overlay/` and are copied over those clones before the build:

| Overlay directory | Copied into | Contains |
| --- | --- | --- |
| `overlay/cutefish-compositor/{src,data,tools}` | `cutefish-compositor/` | Compositor: shell, control center, launchpad, lock screen, app runtime, menu bar, smart-hide dock, touchpad sync to the login screen, `data/` resources and helper tools. |
| `overlay/cutefish-toolkit/src` | `cutefish-toolkit/src/` | Toolkit: glass header buttons, window controls, widgets. |
| `overlay/cutefish-settings/{src,CMakeLists.txt}` | `cutefish-settings/` | Settings app: Login Manager page with **No Picture**, all pages. |
| `overlay/cutefish-core/` | `cutefish-core/` | Core services: session, services (dark/light + GTK theme), polkit agent, screen recorder, runtime. |

If you keep your own forks on GitHub (for example
`https://github.com/your-account` with the same repository names), pass
`--repo-base https://github.com/your-account` so the installer clones your
forks and copies the overlay on top. To build
strictly from upstream with no overlay, empty `overlay/` or remove the four
directories listed above.

The installer does **not** apply the old `system/patches/*.patch` files: the
overlay already contains those changes.

## Other directories

| Path | Contents |
| --- | --- |
| `install.sh` | The all-distro installer (this is the release script). |
| `overlay/` | The Cuterfish sources copied over the Cutefish clones. |
| `greeter/` | MacShell login screen: `macshell-greeter` (greetd entry point that writes the sway config and starts the greeter), `run-greeter.sh`, `shell.qml`, `LockScreen.qml`, `Glyph.qml`, `I18n.js`, and `macshell-greeter-sync` (copies name, picture, wallpaper, clock and language into `/var/lib/macshell-greeter/users/<user>/profile.json`). |
| `study/` | Cutefish Study source (`CMakeLists.txt`, `src/`, `resources/`, `tests/`, `install-study.sh`). |
| `system/` | Theme and desktop scripts, patches, SDDM themes, GTK/Kvantum/Firefox theme files. |
| `docs/` | GitHub Pages site (`index.html`, `style.css`, screenshots). |

## What gets installed where

- `/usr/bin/cutefish-*`, `/usr/share/cutefish-*`, `/usr/share/wayland-sessions/cutefish-wayland.desktop`
  (Cutefish desktop and apps), `/usr/local/bin/cutefish-study` and its desktop
  entry and icon (Study).
- `/usr/local/bin/macshell-greeter`, `/usr/local/bin/macshell-greeter-sync`,
  `/usr/local/share/macshell-greeter/*` (login screen), `/var/lib/macshell-greeter/`
  (login screen state: `users/<user>/profile.json` and `touchpad`),
  `/etc/greetd/config.toml` (previous file kept as `config.toml.pre-cuterfish`)
  and `/etc/xdg/autostart/macshell-greeter-sync.desktop`.
- `/usr/share/sddm/themes/cutefish-liquid-glass`, `/etc/sddm.conf.d/99-cutefish-liquid-glass.conf`
  (Liquid Glass SDDM theme), GTK CSS, Kvantum `CutefishGlass`, Firefox profile
  tuning (theme scripts, Arch/CachyOS).
- The login screen shows the single-letter avatar when the Login Manager
  profile has no picture (`avatar: ""`, `avatarNone: true`).
- Tap-to-click on the login screen: the compositor writes the Touchpad page
  switch to `/var/lib/macshell-greeter/users/<user>/touchpad`
  (`tapToClick=true|false`) at start and on every change; `macshell-greeter`
  emits `input "type:touchpad" { tap enabled|disabled }` in the sway config.

## Verified and not verified

Verified on the CachyOS laptop (x86_64, Cutefish 1.0 Wayland, CachyOS):

- The Cuterfish compositor, settings, toolkit and core sources build and run
  as part of this session's desktop changes; the binaries were installed and
  the next login loads them.
- Cutefish Study builds and its app smoke test passes (`app_smoke`: 43 checks,
  0 failures). The PDF editor screenshots in `docs/img/` are from the
  installed build.
- `install.sh` passes `bash -n` and its `--dry-run`, `--help` and bad-option
  paths were run.

Not verified here:

- A complete `./install.sh` run from a clean machine was **not** executed
  after this script was written. The build steps and package names for Arch
  Linux/CachyOS come from the installer that built Cutefish 1.0 on the
  laptop; the package names for apt, dnf and zypper are best effort. If a
  package name differs on your distribution, install the matching development
  package yourself and rerun with `--skip-deps`.
- The theme scripts (`system/`) and `study/install-study.sh` are written for
  Arch/CachyOS (pacman). On other distributions the installer skips them with
  a warning; the theme files stay available in `system/themes/`.
- The MacShell login screen needs `greetd`, `sway` and `quickshell` (`qs`).
  When `qs` or `sway` is missing, the installer skips the greeter with a
  warning.
- The login screen itself, the lock screen letter avatar, tap-to-click on the
  login screen and the control center sizing need a new login and were checked
  in code and tests, not with a live screenshot.
- The upstream Cutefish repositories move (`main` branch). If an overlay file
  no longer matches upstream after a change, the build stops with a CMake or
  compile error; update the file in `overlay/` or pin the clone to the commit
  the overlay was made from.

## Release and GitHub page

- Repository: <https://github.com/6erk/cuterfish> (a fork of
  [cutefishos/cutefish](https://github.com/cutefishos/cutefish)).
- GitHub page: <https://6erk.github.io/cuterfish/> (served from `docs/` on `main`).
- Release `v1.0.0`: <https://github.com/6erk/cuterfish/releases/tag/v1.0.0> with
  the source archive `cuterfish-1.0.0.tar.gz`.

Short install from the release archive:

```bash
curl -fsSL https://github.com/6erk/cuterfish/releases/download/v1.0.0/cuterfish-1.0.0.tar.gz | tar xz
cd cuterfish-1.0.0 && ./install.sh
```

To publish a new version, update the files on `main`, then use **Releases →
Draft a new release** with a new tag and attach `cuterfish-<version>.tar.gz`.
