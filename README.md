# Cuterfish

**Cuterfish** is Cutefish 1.0 Wayland with the changes made for the
macOS-like "MacShell" setup on a Surface Laptop 2 running CachyOS: a reworked
compositor, toolkit, settings app and core services, the glass theme for
Cutefish, GTK, Qt/KDE and Firefox, the **Firefox Glass** layout for Firefox,
the MacShell login screen and lock screen, and a full **German translation**
of everything Cuterfish adds. One installer builds and installs all of it from
source on Arch Linux/CachyOS, Debian/Ubuntu, Fedora and openSUSE.

New in this release: a **live menu bar** you configure in Settings, **window
tiling**, a **Launchpad that manages your apps** (info card, delete one or many
apps), a **notification center with one-click clear-all**, and a reworked
**Firefox Glass** layout with equal-width tabs, a clean URL bar and the system
accent colour.

Latest changes (28 December 2026):

- **Menu bar glass background switch** (Settings › Menu Bar): turn **Glass
  background** off and the bar becomes the classic solid bar across the top of
  the screen (theme window colour, no blur, no tint, no floating gap). The
  rest of the desktop — Firefox Glass, dock, tiling, Launchpad — stays as it
  is, so the menu bar can be switched back without giving anything else up.
  `MenuBar/GlassBackground=false` in `~/.config/cutefish/shell.conf` does the
  same.
- **MacShell greeter replaces the Cutefish lock screen**: the power button,
  idle lock, lock shortcuts and `ScreenSaver.Lock` now end the session so
  greetd shows the MacShell greeter instead of Cutefish's own lock screen. The
  compositor option `CUTEFISH_MACSHELL_GREETER` (ON by default, passed by
  `install.sh`) controls it; `./install.sh --keep-cutefish-greeter` builds it
  OFF and keeps Cutefish's lock screen and display manager.
- **MacShell greeter date**: the date line now reads e.g. “Sonntag,
  28. Dezember 2026” — the literal `EEEE` and the missing year are fixed
  (`I18n.js` used the ICU weekday token instead of Qt's `dddd`; the format now
  ends in `yyyy`).
- **Firefox Glass**: the reload button is hidden while the URL bar is focused
  or open and returns afterwards; the address pill stays centred with only the
  arrow at its end (new `userChrome.css`).
- **Faster installer**: repositories are cloned and Skia/PDFium fetched in
  parallel; the projects build in dependency levels (toolkit/icons/wallpapers →
  framework → core, apps, settings and compositor) with at most one compiler
  job per project and 3 jobs per 4 GiB RAM, and ccache/mold or lld are used
  when installed. The full build still compiles Skia and PDFium: on the 4-core
  test VM it took longer than 10 minutes. The 10-minute target needs a faster
  machine or prebuilt binaries.
- **Update guard**: `cuterfish-guard` snapshots every installed file and
  restores changed or missing ones after package transactions (pacman hook,
  apt `DPkg::Post-Invoke`, boot + hourly systemd timer) and puts greetd back as
  the display manager, so system or Firefox updates cannot undo the changes.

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

Screenshots, six feature videos and the full feature guide:
<https://6erk.github.io/cuterfish/>.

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
  glass toolbar. Follows the system light and dark mode. **Equal-width tabs**:
  every tab keeps the same length whatever their number, and the selected tab
  sits in a glass pill. **Clean URL bar**: clicking the pill expands
  it into a normal rounded address bar with a focus ring — no grey rectangle
  cuts its bottom edge — and the glass suggestion panel opens below it.
  **System accent colour**: the focus ring and the selected suggestion use the
  Cutefish accent colour instead of Firefox purple. `apply-firefox.sh`
  applies it to every Firefox profile (Thunderbird profiles are skipped).
- **Live menu bar**: the new **Settings › Menu Bar** page changes the running
  menu bar at once. Profile picture: profile photo, **Distro logo** or
  **Cutefish logo**. Menu bar items: Wi-Fi, Bluetooth, Battery, Sound,
  Caffeine, **Tiling** and **Screenshot** on or off; right-click an item in the
  bar to remove it. Size and Magnification sliders, Glass effect slider (more
  clear ↔ more tinted), style **Floating** (detached glass pill) or **Docked**,
  and the **Show menu bar background** switch.
- **Tiling and windows**: **Command+Ctrl+← / →** snaps the active window to the
  left or right half (Command is the Meta/Super key). The **Tiling** icon in the menu bar toggles tiling mode:
  new windows tile themselves (with three windows two share the top half and
  the newest spans the lower half); utility windows such as Calculator stay
  floating.
- **Notification center**: the clock opens a glass panel with the month
  calendar and the notification list. **Do Not Disturb** toggle: switched off,
  notifications pop up as banners in the top-right corner and collect in the
  list; switched on, banners stay away. The **trash button** clears all
  notifications with one click.
- **Launchpad app management**: right-click an app for New Window, New Private
  Window, Open Containing Folder, Pin to Dock, Run as Administrator, Move App
  to… and **Delete App**; the **info card** shows package, type, source,
  version, install date, size and desktop-file location (the new glass info
  card follows light and dark mode; it loads with the next login). **Bulk
  delete**: choose *Delete Multiple*, tick several apps and confirm
  “Delete N apps?”. Removal runs through the helper
  `/usr/local/bin/cutefish-uninstall-app` (installed by `install.sh` with a
  narrow `sudoers` rule; it removes the desktop file and the package via the
  system package manager and refuses critical system packages).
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
SDDM is the display manager), `apply-system.sh` (all steps in order). The scripts use `pkg_manager`/`pkg_install` from `system/lib/common.sh` and work
with pacman, apt-get, dnf and zypper. Every step backs up what it changes under
`~/.local/share/cutefish-enhancements/backups/`.

`system/tools/cutefish-uninstall-app` is the app-removal helper behind the
Launchpad's **Delete App** and **Delete Multiple** actions. `install.sh` copies
it to `/usr/local/bin/cutefish-uninstall-app` (root-owned, mode 755) and adds
the `sudoers` rule `/etc/sudoers.d/cutefish-uninstall-app` (mode 440, checked
with `visudo -cf` before it is enabled) that allows only
`cutefish-uninstall-app --root-delete <name>`. The helper removes the user's
desktop file and launcher, then uninstalls the package with pacman, apt-get,
dnf or zypper; it refuses a fixed list of critical system packages (for
example `coreutils`, `glibc`, `systemd`) so that a malformed desktop entry
cannot break the system.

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

A fresh source build compiles Skia and PDFium. The installer clones, fetches
and builds in parallel levels and uses ccache / mold or lld when installed, so
later runs reuse the work directory and prebuilt objects. A complete build on
the 3-vCPU test VM still took longer than 10 minutes (Skia alone compiles about
1,000 files); on a fast 8-core machine it is shorter, but 10 minutes is not
guaranteed for a source build. Everything
is logged to `<work dir>/install.log` (default `~/cuterfish-build`); per-project
logs are `build-<repo>.log` next to it. At the end the update guard snapshots
all installed files (see **Update guard** above). After the install, log out or
reboot: the MacShell greeter is the login screen.

### Flags

| Flag | What it does |
| --- | --- |
| `--full` | Default. Core desktop and all Cutefish desktop apps (file manager, terminal, text editor, calendar, calculator, clock, system monitor, video player, disk utility, preview, Qt plugins). |
| `--minimal` | Core desktop only (toolkit, framework, icons, core, file manager, terminal, portal, settings, compositor, wallpapers). Does not build the extra apps. |
| `--skip-desktop` | Do not clone, build or install Cutefish. Use it to install or update only the theme and the greeter on a machine that already runs Cutefish. |
| `--skip-enhancements` | Do not run the theme / GTK / SDDM setup scripts in `system/`. |
| `--no-greeter` | Do not install the MacShell login screen (greetd, sway, quickshell). The compositor is built with the Cutefish lock screen. |
| `--keep-cutefish-greeter` | Keep Cutefish's own greeter/lock screen: do not install the MacShell greeter, build the compositor with `CUTEFISH_MACSHELL_GREETER=OFF` and leave the display manager (SDDM) alone. |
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
|   `greeter/` | MacShell login screen: `macshell-greeter` (greetd entry point that writes the sway config and starts the greeter), `run-greeter.sh`, `shell.qml`, `LockScreen.qml`, `Glyph.qml`, `I18n.js` (German and Russian strings), `list.sh` / `net.sh` (users, sessions and network status for the greeter), `RectangularShadow.qml` (Qt 6.8 fallback), and `macshell-greeter-sync` (copies name, picture, wallpaper, clock and language into `/var/lib/macshell-greeter/users/<user>/profile.json`). |
| `system/` | Theme and desktop scripts, patches, SDDM themes, GTK/Kvantum/Firefox Glass theme files, and `system/tools/cutefish-uninstall-app` (the app-removal helper installed to `/usr/local/bin`). |
| `docs/` | GitHub Pages site (`index.html`, `style.css`, `img/` with English screenshots, `media/` with six feature videos and their posters). |

## What gets installed where

- `/usr/bin/cutefish-*`, `/usr/share/cutefish-*`, `/usr/share/wayland-sessions/cutefish-wayland.desktop`
  (Cutefish desktop and apps).
- `/usr/local/bin/cutefish-uninstall-app` and `/etc/sudoers.d/cutefish-uninstall-app`
  (app-removal helper for the Launchpad **Delete App** / **Delete Multiple** actions,
  installed by `install.sh`).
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

- The Cuterfish compositor (including the display-off handover and the
  MacShell greeter lock handover), toolkit, settings, greeter and core sources
  build and run as part of the desktop; the binaries and the compiled German
  `.mo` catalogs are installed. The newest compositor and settings binaries
  are installed and load at the next login.
- The German compositor and settings catalogs compile with `msgfmt` (224 and
  736 translated entries); the greeter's German dictionary has 14 entries.
- Firefox Glass was checked in Firefox with the Cutefish theme in dark and
  light mode: equal-width tabs, clean URL bar with the glass suggestion
  panel, system accent colour on the focus ring and the selected suggestion.
- The Launchpad delete actions removed two demo apps through
  `/usr/local/bin/cutefish-uninstall-app` (`~/.cache/cutefish-uninstall.log`).
  The helper refuses critical packages; `bash -n` passes for `install.sh`, and
  `python3 -m py_compile` passes for the helper; `--dry-run` covers the helper
  and `sudoers` install steps.
- `install.sh` passes `bash -n` and its `--dry-run`, `--help` and bad-option
  paths were run.
- The six feature videos and the screenshots in `docs/` come from the running
  laptop with the English UI (desktop 2): live menu bar, notification center,
  Launchpad app management, tiling, Settings appearance and dock, Firefox
  Glass.

Verified on Debian 13 (trixie), x86_64, in a KVM virtual machine:

- The **MacShell login screen** was installed and verified on a non-headless
  VM (KVM, virtio-gpu, 1280×800, software rendering): greetd starts sway 1.10
  and quickshell 0.3.0, the greeter loads and shows the date with weekday and
  year in German (“Montag, 28. Dezember 2026”) and English (“Monday, December
  28 2026”) — `docs/img/vm-greeter-de.png`, `docs/img/vm-greeter-en.png` and
  the product demo `docs/media/greeter-date.mp4`. On Debian 13 (Qt 6.8) this
  needed extra packages (`qt6-wayland`, `qml6-module-qtmultimedia`,
  `qml6-module-qtquick-effects`, now installed by `install.sh`), a local
  `RectangularShadow.qml` fallback for Qt 6.8, and the missing `list.sh` /
  `net.sh` scripts in `greeter/`.
- `./install.sh -y -j 3` was started from a clean system: dependency install
  with apt-get finished, all repositories were cloned and Skia/PDFium fetched;
  the source build was still running when the test window ended (first the
  Skia compile in `cutefish-toolkit`). So a complete install in this slow VM
  takes longer than 10 minutes and was not seen to finish here.

Not verified here:

- Fedora and openSUSE package names are best effort; the Debian/Ubuntu list
  was tested on Debian 13. If a package name differs on your distribution,
  install the matching development package yourself and rerun with
  `--skip-deps`.
- The new glass Launchpad info card and the newest compositor translation
  strings are compiled and installed; the running session loads them at the
  next login. The Launchpad video shows the previous info card with the same
  fields.
- The **Glass background** switch (compositor + Settings) was rebuilt and
  installed on the laptop; the running session loads the new compositor and
  settings binaries at the next login, so the live switch was not recorded.
- No new product demo was made for the control-center drag/rescale and
  menu-bar hold/shift clips; the existing laptop recordings still show them.
- The **update guard** is installed on the laptop; its first snapshot runs at
  the end of the next `install.sh` run (the laptop was offline during the last
  step). The installer itself runs `cuterfish-guard snapshot` at the end.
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
