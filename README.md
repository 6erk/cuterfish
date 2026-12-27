# Cuterfish

**Cuterfish** is Cutefish 1.0 Wayland with the changes made for the
macOS-like "MacShell" setup on a Surface Laptop 2 running CachyOS: a reworked
compositor, toolkit, settings app and core services, the glass theme for
Cutefish, GTK, Qt/KDE and Firefox, the **Firefox Glass** layout for Firefox,
the MacShell login screen and lock screen, and a full **German translation**
of everything Cuterfish adds. One installer builds and installs all of it from
source on Arch Linux/CachyOS, Debian/Ubuntu, Fedora and openSUSE.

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

Screenshots and a short tour video: <https://6erk.github.io/cuterfish/>.

## What Cuterfish adds

### Desktop (compositor, toolkit, settings, core)

- **Glass desktop**: Cutefish 1.0 with its glass look: continuous corners,
  dock with smart hide, Cutefish icons, glass header buttons and monochrome
  circular window buttons (`ColoredWindowControls=false`) in Cutefish apps,
  the compositor, GTK 3/4, libadwaita, Qt/KDE (Kvantum `CutefishGlass`),
  Firefox and X11 apps under XWayland.
- **Firefox Glass**: a Safari-style layout for Firefox written as
  `userChrome.css` (`system/themes/firefox/`): capsule tabs (28 px pills in a
  34 px strip), one glass URL pill with the reload button inside it, and **+**
  plus the tab overview at the end of the tab strip. The close, minimize and
  maximize buttons are Cutefish glass circles inside the Firefox window, on a
  glass toolbar. Follows the system light and dark mode. `apply-firefox.sh`
  applies it to every Firefox profile (Thunderbird profiles are skipped).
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
- **Automatic display-off ends in the MacShell login screen**: when the
  display turns off by itself (idle) and you wake it with a key or the mouse,
  the compositor ends the session through logind (`Terminate` on the session),
  so greetd shows the real MacShell login screen instead of the Cutefish
  greeter. Open apps are closed by this; save your work before the display
  turns off. The built-in lock screen stays as a fallback if the session cannot
  be ended, `Super+L` still locks without closing apps, and wake from suspend
  is not covered.
- **Settings › General › Login Manager**: name, picture, wallpaper, 24-hour
  clock, language and clock style for the login screen, with a live preview.
  The Picture dialog has **No Picture** (single letter), stock pictures,
  **Choose File…**, **Cancel** and **Save**.
- **Lock screen**: shows the single letter when the profile has no picture.
- **Services**: dark/light mode follows the system setting and also sets the
  GTK theme (`Cutefish-Light` / Adwaita wrapper) so GTK apps get the glass look
  in both modes.
- **German translations (`de_DE`)**: the compositor (`po/de.po`, domain
  `cutefish-compositor`), the settings app (`po/de.po`, domain
  `cutefish-settings`) and the MacShell login screen (`greeter/I18n.js`) ship
  complete German catalogs for the new interface. This includes the Launchpad
  delete menu (**App löschen**, **Mehrere löschen**, plural **„{n} Apps
  löschen?“**), the app info card (**Paket**, **Quelle**, **Installiert**,
  **Speicherort**, **Größe**), the menu bar settings, the control center tiles
  (**Koffein**, **Kacheln**, **Ruhezustand**), the Shortcuts descriptions,
  **Anmeldebildschirm**, **Kein Bild**, **Bildschirmfoto**, and the login
  screen strings **Ruhezustand**, **Neu starten**, **Ausschalten**,
  **Passwort eingeben**.

### Theme scripts (`system/`)

`60-apply-theme.sh` (Cutefish glass, Kvantum `CutefishGlass`, KDE colours, GTK,
Firefox Glass via `apply-firefox.sh`), `65-apply-all-app-buttons.sh` (window
buttons in GTK/Firefox/Aeri and the shared environment),
`71-install-sddm-liquid-glass.sh` (Liquid Glass SDDM theme, used when
SDDM is the display manager), `apply-system.sh` (all steps in order). The
scripts use `pkg_manager`/`pkg_install` from `system/lib/common.sh` and work
with pacman, apt-get, dnf and zypper. Every step backs up what it changes under
`~/.local/share/cutefish-enhancements/backups/`.

## Requirements

- x86_64 Linux with systemd.
- A package manager: `pacman` (Arch Linux, CachyOS), `apt-get` (Debian,
  Ubuntu), `dnf` (Fedora) or `zypper` (openSUSE).
- About 15 GiB free disk space and a network connection (Skia, PDFium and
  libghostty-vt are downloaded during the build).
- A display manager to log in: SDDM is installed and enabled when none is set
  up (disable with `--no-dm`).

## Installation

```bash
./install.sh                            # full desktop + theme + greeter
./install.sh --minimal --jobs 4 --yes   # core desktop only
./install.sh --skip-desktop --skip-deps # only theme and greeter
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
| `--full` | Default. Core desktop and all Cutefish desktop apps (file manager, terminal, text editor, calendar, calculator, clock, system monitor, video player, disk utility, preview, Qt plugins). |
| `--minimal` | Core desktop only (toolkit, framework, icons, core, file manager, terminal, portal, settings, compositor, wallpapers). Does not build the extra apps. |
| `--skip-desktop` | Do not clone, build or install Cutefish. Use it to install or update only the theme and the greeter on a machine that already runs Cutefish. |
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

Exit codes: `0` ok, `1` error, `2` bad option, `130` stopped by the user.

### Forks and `--repo-base`

Cuterfish builds against clean clones of the Cutefish 1.0 repositories
(`cutefish-toolkit`, `cutefish-framework`, `icons`, `cutefish-core`,
`filemanager`, `terminal`, `xdg-desktop-portal-cutefish`, `settings`,
`cutefish-compositor`, `wallpapers`, plus the optional apps). The Cuterfish
changes live in `overlay/` and are copied over those clones before the build:

| Overlay directory | Copied into | Contains |
| --- | --- | --- |
| `overlay/cutefish-compositor/{src,data,tools,po}` | `cutefish-compositor/` | Compositor: shell, control center, launchpad, lock screen, app runtime, menu bar, smart-hide dock, touchpad sync to the login screen, display-off handover to the MacShell login screen, `data/` resources, helper tools and the German catalog `po/de.po`. |
| `overlay/cutefish-toolkit/src` | `cutefish-toolkit/src/` | Toolkit: glass header buttons, window controls, widgets. |
| `overlay/cutefish-settings/{src,CMakeLists.txt,po}` | `cutefish-settings/` | Settings app: Login Manager page with **No Picture**, all pages, and the German catalog `po/de.po`. |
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
| `overlay/` | The Cuterfish sources copied over the Cutefish clones, including the `po/de.po` catalogs. |
| `greeter/` | MacShell login screen: `macshell-greeter` (greetd entry point that writes the sway config and starts the greeter), `run-greeter.sh`, `shell.qml`, `LockScreen.qml`, `Glyph.qml`, `I18n.js` (German and Russian strings), and `macshell-greeter-sync` (copies name, picture, wallpaper, clock and language into `/var/lib/macshell-greeter/users/<user>/profile.json`). |
| `system/` | Theme and desktop scripts, patches, SDDM themes, GTK/Kvantum/Firefox Glass theme files. |
| `docs/` | GitHub Pages site (`index.html`, `style.css`, `img/` with screenshots and the tour video `cuterfish-tour.mp4`). |

## What gets installed where

- `/usr/bin/cutefish-*`, `/usr/share/cutefish-*`, `/usr/share/wayland-sessions/cutefish-wayland.desktop`
  (Cutefish desktop and apps).
- `/usr/share/locale/de/LC_MESSAGES/cutefish-compositor.mo` and
  `cutefish-settings.mo` (German UI; a new login is needed for the running
  compositor to pick up its catalog).
- `/usr/local/bin/macshell-greeter`, `/usr/local/bin/macshell-greeter-sync`,
  `/usr/local/share/macshell-greeter/*` (login screen), `/var/lib/macshell-greeter/`
  (login screen state: `users/<user>/profile.json` and `touchpad`),
  `/etc/greetd/config.toml` (previous file kept as `config.toml.pre-cuterfish`)
  and `/etc/xdg/autostart/macshell-greeter-sync.desktop`.
- `/usr/share/sddm/themes/cutefish-liquid-glass`, `/etc/sddm.conf.d/99-cutefish-liquid-glass.conf`
  (Liquid Glass SDDM theme, where SDDM is used), GTK CSS, Kvantum
  `CutefishGlass`, Firefox Glass profile files (`chrome/userChrome.css`,
  `user.js`).
- The login screen shows the single-letter avatar when the Login Manager
  profile has no picture (`avatar: ""`, `avatarNone: true`).
- Tap-to-click on the login screen: the compositor writes the Touchpad page
  switch to `/var/lib/macshell-greeter/users/<user>/touchpad`
  (`tapToClick=true|false`) at start and on every change; `macshell-greeter`
  emits `input "type:touchpad" { tap enabled|disabled }` in the sway config.

## Verified and not verified

Verified on the CachyOS laptop (x86_64, Cutefish 1.0 Wayland, CachyOS):

- The Cuterfish compositor (including the display-off handover), toolkit,
  settings, greeter and core sources build and run as part of the desktop; the
  binaries and the compiled German `.mo` catalogs are installed.
- The German compositor and settings catalogs compile with `msgfmt` (224 and
  736 translated entries); the greeter's German dictionary has 14 entries.
- Firefox Glass was checked in Firefox with the Cutefish theme in dark and
  light mode, including the capsule tab pill when selected.
- `install.sh` passes `bash -n` and its `--dry-run`, `--help` and bad-option
  paths were run.
- The screenshots and the tour video in `docs/img/` come from the running
  laptop in German (desktop 2).

Verified on Debian 13 (trixie), x86_64, in a KVM virtual machine:

- `./install.sh -y -j 3` ran from a clean system: dependency install with
  apt-get (the pinned package list simulates clean), clones, overlay, build,
  install, MacShell login screen (greetd, sway, quickshell from Debian) and
  the theme scripts on apt (no pacman). The virtual machine's cloud kernel has
  no GPU/DRM driver, so the desktop itself was not started there.

Not verified here:

- Fedora and openSUSE package names are best effort; the Debian/Ubuntu list
  was tested on Debian 13. If a package name differs on your distribution,
  install the matching development package yourself and rerun with
  `--skip-deps`.
- The display-off handover and the new compositor translation strings are
  compiled, not yet seen running. They take effect after the next login (or
  reboot) on the laptop.
- Wake from suspend is not covered by the display-off handover.
- The upstream Cutefish repositories move (`main` branch). If an overlay file
  no longer matches upstream after a change, the build stops with a CMake or
  compile error; update the file in `overlay/` or pin the clone to the commit
  the overlay was made from.

## Release and GitHub page

- Repository: <https://github.com/6erk/cuterfish> (a fork of
  [cutefishos/cutefish](https://github.com/cutefishos/cutefish)).
- GitHub page: <https://6erk.github.io/cuterfish/> (served from `docs/` on `main`).
- Release `v1.1.0`: <https://github.com/6erk/cuterfish/releases/tag/v1.1.0> with
  the source archive `cuterfish-1.1.0.tar.gz`.

Short install from the release archive:

```bash
curl -fsSL https://github.com/6erk/cuterfish/releases/download/v1.1.0/cuterfish-1.1.0.tar.gz | tar xz
cd cuterfish-1.1.0 && ./install.sh
```

To publish a new version, update the files on `main`, then use **Releases →
Draft a new release** with a new tag and attach `cuterfish-<version>.tar.gz`.
