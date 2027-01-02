<div align="center">

<img src="website/assets/logo.svg" alt="Cuterfish logo" width="128">

# Cuterfish

A complete refinement of Cutefish 1.0 on Linux: glass panels, tiling, Spotlight, a MacShell-style login screen, and apps with one consistent Cutefish look.

</div>

- [Quick start](#quick-start)
- [Features](#features)
- [Feature picker](#feature-picker)
- [More Cuterfish projects](#more-cuterfish-projects)
- [Repository layout](#repository-layout)
- [License](#license)

[![Tiling window management showcase](docs/tiling-showcase.gif)](https://6erk.github.io/cuterfish/)

Cuterfish is a set of extra features for **Cutefish 1.0** on Linux. It is not a new desktop: it starts from the Cutefish 1.0 projects and adds the Cuterfish layer on top, so the desktop keeps its identity and gains a complete, consistent shell. Every feature lives in `features/<name>/` and can be installed on its own, so you pick what you want: everything, the defaults, or a hand-picked set. One installer handles packages, installation, updates and backups.

Cuterfish is made of this library and three apps with their own repositories: [Drop](#more-cuterfish-projects), [Aeri](#more-cuterfish-projects) and the [Cutefish login screen](#more-cuterfish-projects).

<p align="center">
  <img src="docs/login.png" alt="Cutefish login screen in the MacShell style" width="58%">
  <img src="docs/control-center.png" alt="Cutefish Control Center with glass widgets" width="28%">
</p>

## Quick start

```bash
curl -fsSL https://6erk.github.io/cuterfish/install.sh | bash
```

That is the whole installer: one script, no clone. It downloads only the files of the features you pick, plus the pre-built packages for them on Debian 13 and Cutefish, or their sources on other systems.

Run it as your normal user. It calls `sudo` when a feature needs root. With no options it opens a walkthrough:

1. It asks `Are you running the regular CutefishOS based on Debian? (Y/n)`. `Y` installs the pre-built `.deb` packages and builds nothing; `n` builds from source. `--from-source` and `--prebuilt-dir` skip this question.
2. It lists every feature with nothing picked at first. Type feature numbers or names to pick or unpick them. You can type several at once (`1 3 7`, `1,3,7`, or `drop spotlight`). `a` = all, `n` = none, `d` = use the defaults, `s` = show details of the picked features, `i` = review, `q` = quit.
3. If `drop` is picked without `desktop` and the desktop is not installed yet, it asks `Install the Cutefish desktop too? [y/N]:`. Drop works on its own either way; answer `n` for just the app.
4. It lists your picks again and asks you to confirm before it changes anything.

The installer saves itself and the files of the picked features in `~/.local/share/cuterfish`, and links a short command, `cuterfish`, in `~/.local/bin`. Log out and back in once; after that, `cuterfish` opens the walkthrough again at any time. If the command is not found, run the saved copy, `~/.local/share/cuterfish/install.sh` by default.

```bash
cuterfish                       # walkthrough: pick features, review, install
cuterfish --help                # every feature flag with a short note on what it bundles
cuterfish --list                # every feature, what it needs, what is installed
cuterfish --dry-run --all       # print the plan only
cuterfish --features macos-cursors,aeri
cuterfish --all
cuterfish --default
cuterfish --default --exclude drop,aeri   # the defaults without these
cuterfish --all --exclude greeter,firefox-glass   # any selection can leave features out
cuterfish --all --exclude desktop --exclude spotlight   # repeatable; excludes win
cuterfish --remove aeri         # features that ship a remove.sh
```

To keep the script in your home folder, download it once and run it from there:

```bash
curl -fsSL -O https://6erk.github.io/cuterfish/install.sh
bash install.sh                 # walkthrough; run bash install.sh again later
```

`--help` explains what each feature flag (`--features desktop`, `--features drop`, ...) installs and which features `--all` and `--default` bundle. `--exclude` accepts a comma list or repeats, alone or with `--all`, `--default` or `--features`. An excluded feature always stays out. If a kept feature needs an excluded one, the installer stops and names both.

For scripts that cannot answer the walkthrough, pass a selection after `bash -s --`, for example `curl -fsSL https://6erk.github.io/cuterfish/install.sh | bash -s -- --default`.

Log out and back in (or reboot) after an install, so the desktop, the theme and the login screen pick up the new files.

### Debian 13 pre-built packages

On **Debian 13 (trixie, x86_64)** and on **Cutefish** (built on Debian 13), answer `Y` to the walkthrough question and the installer uses pre-built packages with `apt`. It downloads only the files and packages of the selected features: nothing is compiled from source, and features you did not pick are not downloaded. The desktop, compositor with Spotlight, Settings, Files, Terminal, the Cutefish apps, Aeri and Drop are all installed as packages. Answer `n`, or use `--from-source`, to build Cutefish 1.0 from source instead. Other distributions build from source with the same installer, and download only the sources and overlay files those features need. Unattended runs (no walkthrough) on Debian 13 x86_64 use the pre-built packages by default.

## Features

### Desktop shell

- 🪟 **Glass menu bar and app menus** - A floating or docked glass bar with size, magnification, glass and style settings, a profile picture, a fast right-click menu, and app menus.
- 🎛️ **Control Center and glass widgets** - Wi-Fi, Bluetooth, sound, display brightness, dark mode, do not disturb, caffeine, screenshot, tiling, microphone, camera, power profile and a square media tile with a player picker. Each module is its own glass widget; slider knobs stay visible.
- 🗂️ **Overview** - Window cards with a larger close button, and a desk strip without a black gap.
- 🧩 **Tiling window management** - Equal tiles for every layout: two windows get equal full-height columns, four get an even 2×2 grid and eight an even 4×2 grid. Drag a tiled window to a screen edge to reshape the whole layout, for any number of windows. Left or right gives the dragged window a full-height column and stacks all the other windows in the other column; top or bottom gives it a full-width row and puts all the other windows side by side in the other row. With three windows, for example, one window can take the top half at full width with two side by side below, or the left half at full height with two stacked on the right. Dragging a window onto another tile reorders the tiles, and dragging it onto a tile's outer edge splits that tile and puts the window on that side. The layout changes while you drag and stays after the drop. Windows keep their order across raises and menus, and resize with a divider. Windows are resized natively to their tile; an app that refuses the size is clipped to its tile, not scaled.
- 🚀 **Dock** - A glass dock with running indicators, a separator and the trash; it auto-hides and moves out of the way for menus and popups.
- 🧮 **Launchpad and app management** - Fullscreen apps menu with search, folders, drag reorder and info cards. Single and bulk delete remove the icon immediately for instant feedback, run one passwordless batch uninstall for the whole selection, bring failed entries back with the reason, and show a trash-bin icon on the "Deleted" notification.
- 🔔 **Notifications** - Banners and a notification centre, image previews, clear-all and do not disturb. Drag an image from a notification banner (for example a cached screenshot) straight into Drop.
- 🖼️ **Window controls** - Glass round window buttons and a viewfinder-style screenshot icon.

### Search and apps

- 🔎 **Spotlight** - Press `Meta+Space` for one glass card that searches apps, windows and files, does calculator and unit conversions, runs actions, and shows the shell's clipboard history and emoji. Press Enter or click a result once to copy or open it.
- 📋 **Clipboard history** - Built into the shell, with real image previews in the picker and in Spotlight.
- 🗃️ **File manager** - Zoom the browser and file dialog (`Ctrl+=`, `Ctrl+-`, `Ctrl+0`, `Ctrl+wheel`, buttons and menu), a cards view in the file dialog, and **Send via Drop** in the context menu.
- 📨 **Drop** - A local file transfer app for Cutefish: send files, folders and messages to nearby devices with no account and no internet. Round orbit-ring logo, dark and light look, and drag images from notifications or **Send via Drop** from Files.
- 🎵 **Aeri** - A fast native YouTube Music player with a Cutefish theme: floating sidebar, rounded cards, blue play pills, pill player bar, synced lyrics and dark and light modes that follow the desktop.
- 💻 **Cutefish apps and desktop** - Toolkit, framework, core, terminal, portal, settings, all apps and wallpapers, with the Cuterfish overlay. Pre-built on Debian 13; built from source elsewhere.

<p align="center">
  <img src="docs/file-manager.png" alt="File dialog with the Cuterfish cards view, opened from Drop" width="32%">
  <img src="docs/drop.png" alt="Drop sending a file to a nearby device" width="32%">
  <img src="docs/notifications.png" alt="Notification centre with a cached screenshot notification" width="32%">
</p>

### Look and feel

- 🎨 **Cutefish glass theme** - The glass look for Cutefish apps, GTK 3 and GTK 4 apps, Qt/KDE apps (Kvantum), window buttons and Firefox.
- 🦊 **Firefox Glass** - A glass Firefox layout (`userChrome.css`, `userContent.css`, `user.js`) in every Firefox profile.
- 🖱️ **MacOS-Like cursors** - Bundled MacOS-Like-Dark and MacOS-Like-Light cursor themes, installed offline; Cutefish uses MacOS-Like-Dark by default.
- 🔐 **Cutefish login screen (SDDM)** - A MacShell-style login screen with a Liquid Glass clock and date, account picture and name, glass password pill, user switcher, session and power chips, network and battery status. The Login Manager page in Settings shows a real 1:1 live preview of the login screen, and the login screen uses your system cursor theme and size.

### Maintenance

- 🧹 **Launchpad app removal helper** - `cutefish-uninstall-app` and a narrow sudoers rule let the Launchpad remove user applications, single or in bulk, without asking for a password for each app.
- 🛡️ **Update guard** - `cuterfish-guard` keeps a pristine copy of installed files. System and Firefox updates cannot undo the installed features.

## Feature picker

| Feature | Category | Default | What it adds |
| --- | --- | --- | --- |
| `desktop` | Desktop | yes | Cutefish 1.0 with the Cuterfish overlay: toolkit, framework, icons, core, file manager, terminal, portal, settings, panel, all apps, wallpapers and the compositor. On Debian 13 this installs pre-built packages; elsewhere it builds from source. Spotlight is included when `spotlight` is selected too. |
| `spotlight` | Desktop | yes | The Spotlight search overlay on one glass card: apps, windows, files, calculator and units, actions, clipboard history and emoji. Included in the pre-built Debian 13 desktop package. |
| `glass-theme` | Theme | yes | The Cutefish glass look for Cutefish apps, GTK 3 and 4 apps, Qt/KDE apps (Kvantum), the window buttons and Firefox. |
| `firefox-glass` | Theme | yes | The Firefox Glass layout in every Firefox profile. |
| `greeter` | Login | yes | SDDM with the Cutefish login theme in the MacShell style, `cutefish-greeter-sync`, the 1:1 live preview helper, and SDDM as the display manager. |
| `app-removal-helper` | Desktop | yes | `/usr/local/bin/cutefish-uninstall-app` and its narrow sudoers rule for the Launchpad's Delete App actions. |
| `update-guard` | Maintenance | yes | `cuterfish-guard` with the pacman hook, apt hook and systemd timer. |
| `macos-cursors` | Theme | yes | The bundled MacOS-Like-Dark and MacOS-Like-Light cursor themes; sets the Cutefish cursor to MacOS-Like-Dark. |
| `apple-emojis-ttf` | Theme | yes | Apple Color Emoji from samuelngs/apple-emoji-ttf, installed system-wide with a fontconfig rule so apps render emoji with the Apple font. |
| `aeri` | Apps | yes | Aeri: the YouTube Music player ytm-rs with the Cutefish look. Pre-built package on Debian 13; built from source elsewhere (LTO off, low priority, about one job per 2 GiB RAM so the computer stays usable). |
| `drop` | Apps | yes | Drop: the local file transfer app (a LocalSend fork with the Cutefish look, native C++20/Skia). Pre-built package on Debian 13; built from source with CMake/Ninja and Rust elsewhere. Works without the desktop; the source build builds the Cutefish Toolkit automatically when it is missing. |

In a source checkout of this repository, each feature script also runs on its own:

```bash
bash features/macos-cursors/install.sh
```

### Install options

Desktop options: `--full` (default, all apps), `--minimal` (core desktop), `--no-xwayland`, `-d PATH` work directory for source builds (default `~/cuterfish`, which also holds old work folders moved from the home folder), `-j N` jobs, `--repo-base URL`, `--skip-deps`. Source builds pick a safe job count from the RAM (about one job per 2 GiB, leaving 1 GiB for the desktop) and run compilers at low priority, so the computer stays responsive; `-j N` overrides the job count. The installer never runs a full system upgrade: it installs only missing packages with `pacman -S --needed` (or the system's package manager), skips the package step when everything is present, and shows a progress bar with the current build stage. When the `libsquashfs1` headers and library that the toolkit needs are missing and the system has no package for them (Arch and CachyOS), it builds `squashfs-tools-ng` 1.3.2 from source in the work directory. On Microsoft Surface laptops it also adds the Surface Aggregator and keyboard modules to `/etc/mkinitcpio.conf` and rebuilds the initramfs with `mkinitcpio -P`.

Tiling: click the tiling icon in the menu bar to turn tiling on or off. To change the layout, drag a tiled window to an edge of the screen: left or right gives it a full-height column with all the other windows stacked beside it; top or bottom gives it a full-width row with all the other windows side by side in the other row. This works for any number of windows: with three windows, one can take the top half at full width with two side by side below, or the left half at full height with two stacked on the right. Drag a window onto another tile to reorder it, or onto a tile's outer edge to split that tile and put the window on that side. The layout changes while you drag and stays after the drop.

State lives in `~/.config/cuterfish/features.state` (one line per installed feature: id, date). Backups go to `~/.local/share/cutefish-enhancements/backups/<stamp>/<feature>/`. A standalone install keeps the files of the features you picked in `~/.local/share/cuterfish`. The library log of a run is `$WORKDIR/library.log`; the desktop build log is `$WORKDIR/install.log`.

## More Cuterfish projects

| Project | Repository | What it is |
| --- | --- | --- |
| **Drop** | [6erk/cutefish-drop](https://github.com/6erk/cutefish-drop) | Local file transfer app for Cutefish, a LocalSend fork with the Cutefish look and the round orbit-ring logo. |
| **Aeri** | [6erk/cutefish-aeri](https://github.com/6erk/cutefish-aeri) | Native YouTube Music player (ytm-rs fork) with the Cutefish theme. |
| **Cutefish login screen** | [6erk/cutefish-sddm-theme](https://github.com/6erk/cutefish-sddm-theme) | SDDM login theme in the MacShell style, with login screen settings sync, live preview and system cursor support. |

## Repository layout

```
install.sh                 feature manager (walkthrough, --help, --list, --features, --all, --default, --exclude, --remove, --dry-run); links the cuterfish command on the first run
lib/common.sh              shared helpers: output, packages, root, backups, feature state, feature.conf reader
lib/library.sh             fetches only the selected features' files for a standalone install
features/<id>/feature.conf manifest: title, summary, category, depends, default, needs
features/<id>/install.sh   installs the feature (standalone or through install.sh)
features/<id>/remove.sh    removes it again (when removal is safe)
features/<id>/payload/     files the feature installs (theme, greeter, guard, cursor themes)
features/desktop/overlay/  the Cuterfish sources that are copied over the clean Cutefish 1.0 clones
prebuilt/debian13/         pre-built Debian 13 packages, downloaded only for the selected features
packaging/debian13/        scripts that build the Debian 13 packages inside Debian 13
website/                   the product website (static files, no build step)
docs/                      screenshots used by this README
```

### Desktop feature (`features/desktop`)

On Debian 13 the desktop feature installs the pre-built packages from `prebuilt/debian13/` (Cutefish 1.0 with the Cuterfish overlay, including the compositor with Spotlight) and makes no source build. The installer downloads only the packages of the features you picked; Aeri and Drop are installed from their own pre-built packages. On other distributions the desktop feature downloads its overlay, clones the Cutefish 1.0 projects, applies the overlay and builds them in dependency levels, with Skia and PDFium pinned and libghostty-vt and LZFSE built as needed.

`features/desktop/overlay/` holds the Cuterfish sources for `cutefish-compositor`, `cutefish-toolkit`, `cutefish-core`, `cutefish-settings` and `filemanager`. The compositor overlay includes the glass look with each Control Center module as its own glass, the always-visible level slider knob, the square music module whose cover grows with the tile and works with every MPRIS player, the bigger glass close button on the overview cards, the desk switch strip without the black gap, equal tiling with native resizing to fit the tile, the tiling grid order that stays put across raises and menus, a faster right-click plate on the menu bar, the single-button sound popup, drag-any-image notification banners, and Spotlight. The file manager overlay adds zoom (`Ctrl+=` / `Ctrl+-` / `Ctrl+0`, `Ctrl+wheel`, the zoom buttons and menu; larger or smaller grid cards, list icons and previews) to the browser and the select-files dialog, and the cards view to the select-files dialog.

### Spotlight

Spotlight lives in the compositor's sources under `src/shell/spotlight/` and is compiled into the compositor with the `CUTEFISH_SPOTLIGHT` CMake option. The pre-built Debian 13 compositor includes it. On source builds, select `spotlight` together with `desktop`, or add it later with `--features spotlight`, which rebuilds only `cutefish-compositor`. Clipboard history is built into the shell and needs no `cliphist`, `wl-copy` or `wl-paste`.

### Cursor themes

`features/macos-cursors/payload/icons/` bundles the cursor parts (`cursors/`, `index.theme`, `AUTHORS`, `COPYING`) of MacOS-Like-Dark and MacOS-Like-Light from [Scrimas/MacOS-Like](https://github.com/Scrimas/MacOS-Like) (GPL-3.0). They install offline, with no external installer.

### Apps

- **Aeri** - source at [6erk/cutefish-aeri](https://github.com/6erk/cutefish-aeri), a fork of ytm-rs. On Debian 13 the feature (`aeri`) installs the pre-built package. On other systems it uses a local checkout (`../cutefish-aeri` or `$CUTEFISH_AERI_SRC`) or clones the repository, builds with `cargo build --release` and installs `/usr/local/bin/cutefish-aeri` with its menu entry and icon. The source build turns LTO off, limits cargo to a RAM-safe job count, runs at low priority and shows cargo's progress.
- **Drop** - source at [6erk/cutefish-drop](https://github.com/6erk/cutefish-drop), a fork of LocalSend with the Cutefish look, the name Drop and a round orbit-ring logo. Install it with `--features drop`, or in a source checkout on its own with `bash features/drop/install.sh`. On Debian 13 and Cutefish the feature installs the pre-built `cutefish-drop` package (which brings `cutefish-toolkit`). On other systems it clones the repository (or uses `../cutefish-drop` / `$CUTEFISH_DROP_SRC`), builds the native C++20/Skia app with CMake, Ninja and Cargo, and installs `/usr/bin/cutefish-drop`, `/usr/share/cutefish-drop`, the menu entry, the icons and the D-Bus service. Drop works on its own without the desktop: when the Cutefish Toolkit is not installed, the feature clones and builds the toolkit (with Skia) first, then builds Drop. If `drop` is picked without `desktop` in the walkthrough, it asks whether to install the desktop too; answering `n` installs just Drop. `CUTEFISH_TOOLKIT_PREFIX` points at an existing toolkit, and `--features desktop,drop` installs the full desktop as before.

### Keyboard shortcuts

Window manager shortcuts: `Super+Left` and `Super+Right` switch to the previous or next workspace, `Super+Up` toggles the overview, `Super+Tab` also toggles the overview, `Super+Space` opens Spotlight, `Super+L` locks the screen, `Super+Down` minimizes the window and `Alt+BracketLeft` / `Alt+BracketRight` snaps the window left or right.

### Update guard

`cuterfish-guard` keeps a pristine copy of the files the features install. `restore` runs after package transactions (pacman hook, apt `DPkg::Post-Invoke`), at boot and hourly, and puts changed or missing files back. `forget` stops protecting paths, used by the remove scripts. `--remove update-guard` removes the guard itself.

```bash
sudo cuterfish-guard status      # protected files that differ
sudo cuterfish-guard restore     # put them back now
```

## License

Cuterfish is BSD-3-Clause; see [LICENSE](LICENSE). Bundled and forked parts keep their own licenses: the cursor themes are GPL-3.0, Drop is Apache-2.0 (LocalSend fork), Aeri is GPL-3.0 (ytm-rs fork), and the login screen is GPL-3.0 with MIT-licensed MacShell glass parts.
