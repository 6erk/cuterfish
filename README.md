# Cuterfish

**Cuterfish** is Cutefish 1.0 Wayland with a reworked compositor, toolkit,
settings app and core services, the glass theme for Cutefish, GTK, Qt/KDE and
Firefox, the **Firefox Glass** layout for Firefox, the MacShell login screen
and lock screen, and localisation in every language Cutefish offers. One
installer builds and installs all of it from source on Arch Linux/CachyOS,
Debian/Ubuntu, Fedora and openSUSE.

New in this release: a **live glass menu bar** you configure in Settings (with
a switch back to the stock Cutefish bar), **window tiling**, a **Launchpad that
manages your apps** (info card, delete one or many), a **notification center
with one-click clear-all**, a free **Control Center tile layout**, and a
reworked **Firefox Glass** layout with equal-width tabs, a clean URL bar and
the system accent colour.

Highlights:

- **Menu bar glass background switch** (Settings › Menu Bar): turn **Glass
  background** off and the glass is removed — the bar becomes the stock
  Cutefish bar: full width, 100% transparent over the wallpaper, no tint, no
  blur lenses, no glass drop when moving an item and no floating gap. **Show menu
  bar background** adds the stock blurred fill behind the bar and checked or
  open items keep the stock plate. The rest of the desktop — Firefox Glass,
  dock, tiling, Launchpad — stays as it is. `MenuBar/GlassBackground=false`
  in `~/.config/cutefish/shell.conf` does the same.
- **Hold and move menu bar items**: hold an icon still, drag it along the bar
  and drop it in a new place; the other items part to show where it lands and
  the order is saved (`MenuBar/Order`).
- **MacShell greeter replaces the Cutefish lock screen**: the power button,
  idle lock, lock shortcuts and `ScreenSaver.Lock` end the session so greetd
  shows the MacShell greeter instead of Cutefish's own lock screen. The
  compositor is built with `CUTEFISH_MACSHELL_GREETER=ON` by default;
  `./install.sh --keep-cutefish-greeter` builds it OFF and keeps Cutefish's
  lock screen and display manager.
- **MacShell greeter date**: the date line uses the locale's own long or short
  date format (`Date.toLocaleDateString`), so weekday and year are correct in
  every language (no literal `EEEE`, no missing year).
- **MacShell greeter cursor**: the login screen uses the Cutefish cursor theme
  and size chosen in Settings (`CursorTheme`, `CursorSize` in
  `~/.config/cutefish/services.conf`). `macshell-greeter-sync` copies a cursor
  theme that is installed only for the user to
  `/var/lib/macshell-greeter/users/<user>/icons/<theme>/` and writes
  `users/<user>/cursor`; `macshell-greeter` writes
  `seat * xcursor_theme <theme> <size>` into its sway config and exports
  `XCURSOR_THEME`, `XCURSOR_SIZE` and `XCURSOR_PATH` for the login screen.
- **Firefox Glass**: the reload button is hidden while the URL bar is focused
  or open and returns afterwards; the address pill stays centred with only the
  go arrow at its end. A closing tab shrinks away at once instead of holding
  its place for about three seconds, so the `+` button moves next to the last
  tab as soon as a tab is closed.
- **Run the installer again: Update or Rebuild**: the installer records what
  it applied in `<work dir>/.cuterfish-state`. Run it again and it compares the
  sources in `overlay/`, `greeter/`, `system/` and `install.sh` with that
  record; when something changed it lists the changes and asks: **1) Update**
  applies only those changes (it rebuilds only the changed Cutefish projects,
  re-copies the login screen, re-applies Firefox Glass, and so on; installed
  apps and untouched projects stay as they are) or **2) Rebuild** builds
  Cutefish again from scratch (`build/` is cleaned first). When nothing
  changed it stops and changes nothing. An install made with the 1.0.0
  installer, which has no state file yet, is compared with the 1.0.0 files: an
  Update on it installs the new login screen (with the cursor), Firefox Glass
  and the installer steps, and rebuilds nothing. If the work directory has no
  Cutefish clones or build trees from the earlier install yet (for example a
  new folder given with `-d`), the installer warns that an Update would clone
  and build the whole desktop again there, and offers only **1) Rebuild**
  (build from scratch in this folder) or **2) Cancel** (default). `--update`,
  `-y` and a run without a terminal stop with an error instead; it names
  `-d <earlier work directory>` and `--rebuild` as the two ways out.
- **Faster installer**: repositories are cloned and Skia/PDFium fetched in
  parallel; the projects build in dependency levels (toolkit/icons/wallpapers →
  framework → core, apps, settings and compositor) with at most one compiler
  job per project and 3 jobs per 4 GiB RAM, and ccache/mold or lld are used
  when installed. Build trees are reused on later runs. Skia is the renderer
  of the Cutefish toolkit and PDFium renders PDFs in the Cutefish framework;
  both are dependencies of Cutefish 1.0 itself, so the installer builds them.
- **Update guard**: `cuterfish-guard` snapshots every installed file at the
  end of the install and restores changed or missing ones after package
  transactions (pacman hook, apt `DPkg::Post-Invoke`, boot + hourly systemd
  timer) and puts greetd back as the display manager, so system or Firefox
  updates cannot undo the changes.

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

Screenshots, feature videos and the full feature guide:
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
  34 px strip), one glass URL pill, and **+** plus the tab overview at the end
  of the tab strip. The close, minimize and maximize buttons are Cutefish
  glass circles inside the Firefox window, on a glass toolbar. Follows the
  system light and dark mode. **Equal-width tabs**: every tab keeps the same
  length whatever their number, and the selected tab sits in a glass pill.
  **Clean URL bar**: clicking the pill expands it into a normal rounded
  address bar with a focus ring — no grey rectangle cuts its bottom edge — and
  the glass suggestion panel opens below it; the reload button steps aside
  while the bar is focused or open. **System accent colour**: the focus ring
  and the selected suggestion use the Cutefish accent colour instead of
  Firefox purple. `apply-firefox.sh` applies it to every Firefox profile
  (Thunderbird profiles are skipped).
- **Live menu bar**: the **Settings › Menu Bar** page changes the running menu
  bar at once. Profile picture: profile photo, **Distro logo** or **Cutefish
  logo**. Menu bar items: Wi-Fi, Bluetooth, Battery, Sound, Caffeine,
  **Tiling** and **Screenshot** on or off; right-click an item in the bar to
  remove it. Size and Magnification sliders, Glass effect slider (more clear ↔
  more tinted), style **Floating** (detached glass pill) or **Docked**, the
  **Show menu bar background** switch and the **Glass background** switch
  (on: the floating glass bar; off: the stock Cutefish bar with no glass).
- **Hold and move bar items**: hold a bar icon and drag it along the bar to
  change its order; the other items slide aside to show where it lands. Works
  for sound, Bluetooth, Wi-Fi, battery, Control Center, Caffeine, Tiling,
  Screenshot and the clock.
- **Tiling and windows**: **Command+Ctrl+← / →** snaps the active window to the
  left or right half (Command is the Meta/Super key). The **Tiling** icon in
  the menu bar toggles tiling mode: new windows tile themselves (with three
  windows two share the top half and the newest spans the lower half); utility
  windows such as Calculator stay floating.
- **Notification center**: the clock opens a glass panel with the month
  calendar and the notification list. **Do Not Disturb** toggle: switched off,
  notifications pop up as banners in the top-right corner and collect in the
  list; switched on, banners stay away. The **trash button** clears all
  notifications with one click.
- **Control Center**: sized layout in the grouped mode: every symbol-only tile
  is 56×56, the same height as the WLAN and Bluetooth cards, and a 2×2 block
  of symbol tiles is exactly the size of the 2×2 media tile. The free layout
  lets you click a tile's round grip to switch a card to a symbol-only tile,
  drag the grip to resize a tile and drag tiles to new places; saved sizes
  and orders are kept.
- **Launchpad app management**: right-click an app for New Window, New Private
  Window, Open Containing Folder, Pin to Dock, Run as Administrator, Move App
  to… and **Delete App**; the **info card** shows package, type, source,
  version, install date, size and desktop-file location and follows light and
  dark mode. **Bulk delete**: choose *Delete Multiple*, tick several apps and
  confirm “Delete N apps?”. Removal runs through the helper
  `/usr/local/bin/cutefish-uninstall-app` (installed by `install.sh` with a
  narrow `sudoers` rule; it removes the desktop file and the package via the
  system package manager and refuses critical system packages).
- **Launchpad**: both `Super` keys open the fullscreen app list; the dock
  yields while a window is maximized; the white menu bar stays readable on
  light content.
- **Login screen (MacShell greeter)**: greetd starts a small sway session with
  the quickshell login screen (`macshell-greeter`): large glass clock, blurred
  wallpaper, avatar and password field. Tap-to-click on the login screen
  follows the Touchpad page of the system settings. The pointer on the login
  screen uses the Cutefish cursor theme and size of the last user who logged
  in (Settings › Cursor Style; `CursorTheme` / `CursorSize` in
  `services.conf`); a theme that is installed only in the user's own folder is
  copied to the login screen's state folder, because the greeter account
  cannot read your home folder. Users without a picture
  show the single letter of their name in a coloured circle (the login
  profile stores `avatar: ""` and `avatarNone: true`). The date line uses the
  locale's own long or short date (weekday and year in every language).
- **Lock handover**: the power button, lock shortcuts, `ScreenSaver.Lock` and
  the automatic display-off lock end the session through logind (`Terminate`
  on the session), so greetd shows the MacShell login screen instead of the
  Cutefish lock screen; open apps are closed by this. If the session cannot be
  ended, the built-in lock screen stays as a fallback. Wake from suspend is
  not covered.
- **Settings › General › Login Manager**: name, picture, wallpaper, 24-hour
  clock, language and clock style for the login screen, with a live preview.
  The Picture dialog has **No Picture** (single letter), stock pictures,
  **Choose File…**, **Cancel** and **Save**.
- **Services**: dark/light mode follows the system setting and also sets the
  GTK theme (`Cutefish-Light` / Adwaita wrapper) so GTK apps get the glass look
  in both modes.
- **Languages**: Cutefish ships 23 languages, from Arabic and Chinese to
  Japanese, Russian, Spanish and Vietnamese. The Cuterfish interface additions
  use the same gettext catalogs, and the MacShell login screen follows the
  chosen language for its labels and date.

### Theme scripts (`system/`)

`60-apply-theme.sh` (Cutefish glass, Kvantum `CutefishGlass`, KDE colours, GTK,
Firefox Glass via `apply-firefox.sh`), `65-apply-all-app-buttons.sh` (window
buttons in GTK/Firefox/Aeri and the shared environment),
`71-install-sddm-liquid-glass.sh` (Liquid Glass SDDM theme, used when
SDDM is the display manager), `apply-system.sh` (all steps in order). The
scripts use `pkg_manager`/`pkg_install` from `system/lib/common.sh` and work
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
  up (disable with `--no-dm`). greetd, sway and quickshell are installed for
  the MacShell login screen where the distribution packages them.

## Installation

```bash
./install.sh                            # full desktop + theme + greeter
./install.sh --minimal --jobs 4 --yes   # core desktop only
./install.sh --skip-desktop --skip-deps # only theme and greeter
./install.sh --repo-base https://github.com/your-account   # build from your own forks
./install.sh --dry-run                  # show the plan, change nothing
./install.sh --update                   # apply only what changed since the last install
./install.sh --rebuild                  # clean rebuild of Cutefish from scratch
```

Run the installer again after an update of Cuterfish: if something changed
since the last install it lists the changes and asks **1) Update** (apply only
those changes) or **2) Rebuild** (clean build trees, everything again). If
nothing changed it stops without touching the system and needs no `sudo`.
With `-y` or without a terminal it chooses Update; `--update` and `--rebuild`
skip the question. `--dry-run` prints which action it would take. If you point
`-d` at a folder that has no Cutefish clones or build trees from the earlier
install yet, the installer warns you: an Update would clone and build the whole
desktop again in that folder. It then offers only Rebuild or Cancel (default),
and `--update` stops with an error; use `-d` with the earlier work directory to
update that install.

A fresh source build compiles Skia and PDFium. The installer clones, fetches
and builds in parallel levels and uses ccache / mold or lld when installed, so
later runs reuse the work directory and prebuilt objects. Everything is logged
to `<work dir>/install.log` (default `~/cuterfish-build`); per-project logs are
`build-<repo>.log` next to it. At the end the update guard snapshots all
installed files (see **Update guard** above). After the install, log out or
reboot and choose **Cutefish (Wayland)** at the login screen.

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
| `--update` | Apply only the changes since the last install, without asking. Does nothing when nothing changed. When an earlier install is found but the work directory has no clones or build trees yet, stops with an error (`--dry-run --update` prints `Update is not offered` instead). |
| `--rebuild` | Build Cutefish again from scratch (clean `build/` trees, all steps), without asking. Also the way to build in a new work directory without an Update. |
| `-j N`, `--jobs N` | Number of parallel compile jobs (default: CPU count, limited by RAM: 3 jobs per 4 GiB). |
| `-d PATH`, `--dir PATH` | Build directory for the clones, the build trees, `install.log` and the installer state `.cuterfish-state`. Default `~/cuterfish-build`. Use the same directory as the last install so the installer finds it. |
| `-y`, `--yes` | Do not ask; choose Update when the installer asks Update or Rebuild, and pass the non-interactive flag to the package manager. When an earlier install is found but the work directory has no clones or build trees yet, stops with an error. |
| `--dry-run` | Print the detected system, package manager, the changes since the last install and the action (install, Update, Rebuild, Update not offered or nothing to do), then exit without changing anything. Needs no `sudo`. |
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
| `overlay/cutefish-compositor/{src,data,tools,po}` | `cutefish-compositor/` | Compositor: shell, control center, launchpad, lock screen, app runtime, menu bar, smart-hide dock, touchpad sync to the login screen, lock handover to the MacShell login screen, `data/` resources, helper tools and the `po/de.po` catalog. |
| `overlay/cutefish-toolkit/src` | `cutefish-toolkit/src/` | Toolkit: glass header buttons, window controls, widgets. |
| `overlay/cutefish-settings/{src,CMakeLists.txt,po}` | `cutefish-settings/` | Settings app: Login Manager page with **No Picture**, all pages, and the translation catalogs. |
| `overlay/cutefish-core/` | `cutefish-core/` | Core services: session, services (dark/light + GTK theme), polkit agent, screen recorder, runtime. |

If you keep your own forks on GitHub (for example
`https://github.com/your-account` with the same repository names), pass
`--repo-base https://github.com/your-account` so the installer clones your
forks and copies the overlay on top. To build strictly from upstream with no
overlay, empty `overlay/` or remove the four directories listed above.

The installer does **not** apply the old `system/patches/*.patch` files: the
overlay already contains those changes.

## Other directories

| Path | Contents |
| --- | --- |
| `install.sh` | The all-distro installer (this is the release script). |
| `overlay/` | The Cuterfish sources copied over the Cutefish clones, including the translation catalogs. |
| `greeter/` | MacShell login screen: `macshell-greeter` (greetd entry point that writes the sway config, including the Cutefish cursor theme and size, and starts the greeter), `run-greeter.sh`, `shell.qml`, `LockScreen.qml`, `Glyph.qml`, `I18n.js` (login screen labels; dates use the Qt locale), `list.sh` / `net.sh` (users, sessions and network status for the greeter), `RectangularShadow.qml` (Qt 6.8 fallback), and `macshell-greeter-sync` (copies name, picture, wallpaper, clock, language, keyboard layout and the cursor theme/size into `/var/lib/macshell-greeter/users/<user>/`). |
| `system/` | Theme and desktop scripts, patches, SDDM themes, GTK/Kvantum/Firefox Glass theme files, and `system/tools/cutefish-uninstall-app` (the app-removal helper installed to `/usr/local/bin`). |
| `docs/` | GitHub Pages site (`index.html`, `style.css`, `img/` with screenshots, `media/` with feature videos, product demos and their posters). |

## What gets installed where

- `/usr/bin/cutefish-*`, `/usr/share/cutefish-*`, `/usr/share/wayland-sessions/cutefish-wayland.desktop`
  (Cutefish desktop and apps).
- `/usr/local/bin/cutefish-uninstall-app` and `/etc/sudoers.d/cutefish-uninstall-app`
  (app-removal helper for the Launchpad **Delete App** / **Delete Multiple**
  actions, installed by `install.sh`).
- `/usr/share/locale/<lang>/LC_MESSAGES/cutefish-*.mo` (translations in every
  Cutefish language; a new login is needed for the running compositor to pick
  up a new catalog).
- `/usr/local/bin/macshell-greeter`, `/usr/local/bin/macshell-greeter-sync`,
  `/usr/local/share/macshell-greeter/*` (login screen), `/var/lib/macshell-greeter/`
  (login screen state: `users/<user>/profile.json`, `touchpad`, `cursor` and
  `icons/<theme>/` for a cursor theme from the user's own folder),
  `/etc/greetd/config.toml` (previous file kept as `config.toml.pre-cuterfish`)
  and `/etc/xdg/autostart/macshell-greeter-sync.desktop`.
- `<work dir>/.cuterfish-state`: what the installer applied (version, date,
  options and one fingerprint per component), so a later run knows what
  changed. Written after a successful install or update.
- `/usr/share/sddm/themes/cutefish-liquid-glass`, `/etc/sddm.conf.d/99-cutefish-liquid-glass.conf`
  (Liquid Glass SDDM theme, where SDDM is used), GTK CSS, Kvantum
  `CutefishGlass`, Firefox Glass profile files (`chrome/userChrome.css`,
  `user.js`).
- `/usr/local/bin/cuterfish-guard` and its pristine snapshot under
  `/usr/local/share/cuterfish-guard` (update guard).
- Tap-to-click on the login screen: the compositor writes the Touchpad page
  switch to `/var/lib/macshell-greeter/users/<user>/touchpad`
  (`tapToClick=true|false`) at start and on every change; `macshell-greeter`
  emits `input "type:touchpad" { tap enabled|disabled }` in the sway config.

## Verified

- **Installer**: `install.sh` ran to the end with the 1.0.0 sources on two
  non-headless KVM virtual machines (2 vCPU, 1280×800): openSUSE Tumbleweed
  (log: `==> Cuterfish 1.0.0 finished on openSUSE Tumbleweed.`) and Fedora
  Linux 43 Cloud Edition (log: `==> Cuterfish 1.0.0 finished on Fedora Linux
  43 (Cloud Edition).`); the compositor was compiled and installed from the
  new sources on both. A first build from source took about 1.5–2 hours in the
  2-vCPU virtual machines; a later run that reuses the build trees installs in
  a few minutes.
- **Menu bar glass switch** (CachyOS laptop, real hardware, 2256×1504 display):
  Settings › Menu Bar — Style Floating/Docked, the profile picture (Distro Logo
  / Cutefish Logo) and the Glass background switch change the running bar at
  once. Glass background off makes the bar 100% transparent over the wallpaper
  — the stock Cutefish bar with no glass; on again brings the glass bar back.
  `MenuBar/GlassBackground`, `MenuBar/GlassTint` and `MenuBar/Style` in
  `~/.config/cutefish/shell.conf` follow.
- **Menu bar hold and move** (laptop and openSUSE Tumbleweed and Fedora 43
  VMs): hold an icon still, drag it along the bar and drop it — the order
  changes and `MenuBar/Order` in `shell.conf` is rewritten at once; holding and
  dragging it back changes it again.
- **Control Center tile editor** (CachyOS laptop; dragging and resizing tiles
  also on the openSUSE Tumbleweed and Fedora 43 VMs): right-click the Control
  Center icon → **Edit Controls**; a click on a tile's round grip turns a card
  into a symbol-only tile, dragging a tile moves it in the grid, and **Done**
  keeps the layout after closing and reopening the panel.
- **Product demos**: the two 1080×1080 demos on the website
  (`docs/media/menubar-settings-hold` and `docs/media/control-center-edit`)
  were recorded on the CachyOS laptop (2256×1504 display).
- **Running the installer again** (CachyOS laptop, installed with the 1.0.0
  installer in `~/cutefish`, plus simulated installs in the sandbox): the new
  installer compared the old install with the 1.0.0 file fingerprints and
  listed only `MacShell login screen`, `Firefox Glass theme` and `Installer
  steps`. `--update` installed the login screen, re-applied Firefox Glass,
  reinstalled the app removal helper and the update guard, left the compositor
  binary and the build trees untouched, and wrote `.cuterfish-state`. A second
  run reported `Nothing changed since that install` and exited with code 0
  without asking for `sudo`. The question (1 = Update, 2 = Rebuild, invalid
  input asks again, empty input = Update), `--dry-run`, `--rebuild`, `-y`, a
  change in one overlay directory, a mode change and an up-to-date state (dry
  runs) were checked in the sandbox. A fresh install, a Rebuild and an Update
  that rebuilds a Cutefish project were not run again on a virtual machine in
  this round.
- **Update in a new work directory** (CachyOS laptop: the real install
  markers and an empty folder for `-d`, plus sandbox runs with simulated 1.0.0
  markers): the installer said `Earlier Cuterfish install found on this
  system`, printed the warning that the work directory has no Cutefish clones
  or build trees from the earlier install yet, and listed `Cutefish desktop
  apps` among the changes. `--dry-run` and `--dry-run --update` printed
  `Action: Update is not offered` (exit code 0); `--update` and `-y` (also
  without `--dry-run`) stopped with the error that names `-d` and `--rebuild`
  (exit code 1); the interactive question offered only 1) Rebuild or 2) Cancel, and
  `2`, `c` and empty input cancelled with exit code 0, while invalid input
  asked again. No folder or log file was created when cancelled. The real
  work directory `~/cutefish` (with clones and build trees) showed no warning
  and still offered Update, `--skip-desktop` was not blocked, and a work
  directory with at least one clone kept the normal Update/Rebuild question.
  Selecting 1) Rebuild in the sandbox printed `Selected: Rebuild`; a Rebuild
  from the prompt was not run on the laptop.
- **Firefox Glass tab close** (CachyOS laptop, Firefox 162.0.2, scratch
  profile): with the old stylesheet the `+` button stayed 380 px (one tab
  slot) to the right for more than 2.5 s after `Ctrl+W` closed a tab and moved
  next to the remaining tab only after about 3 s. With the new rule in
  `userChrome.css` it was next to the remaining tab in the first screenshot
  250 ms after the close, and further closes moved it along at once.
- **Login screen cursor** (CachyOS laptop, updated from 1.0.0):
  `macshell-greeter-sync` wrote `theme=MacOS-Like-Dark`, `size=24`,
  `path=/var/lib/macshell-greeter/users/berk/icons`, copied the user-only
  theme there (124 cursors, 8.2 MB; a second run skips the copy), and the
  `greeter` account can read the files. `sway -C` accepts the generated
  `seat * xcursor_theme MacOS-Like-Dark 24` (sway 1.12), and the greeter
  passes `XCURSOR_THEME=MacOS-Like-Dark`, `XCURSOR_SIZE=24` and
  `XCURSOR_PATH=/var/lib/macshell-greeter/users/berk/icons:/usr/local/share/icons:/usr/share/icons:/usr/share/pixmaps`
  to sway. The pointer on the running login screen was not viewed.
