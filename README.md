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

<img src="docs/screenshot.png" alt="Cutefish Settings on Cuterfish, with the glass menu bar above it" width="920">

Cuterfish is a set of extra features for **Cutefish 1.0** on Linux. It is not a new desktop: it starts from the Cutefish 1.0 projects and adds the Cuterfish layer on top, so the desktop keeps its identity and gains a complete, consistent shell. Every feature lives in `features/<name>/` and can be installed on its own, so you pick what you want: everything, the defaults, or a hand-picked set. One installer handles packages, building, installation, updates and backups.

Cuterfish is made of this library and three apps with their own repositories: [Drop](#more-cuterfish-projects), [Aeri](#more-cuterfish-projects) and the [Cutefish login screen](#more-cuterfish-projects). A product website draft lives in [website/](website/) (open `website/index.html`).

<p align="center">
  <img src="docs/login.png" alt="Cutefish login screen in the MacShell style" width="49%">
  <img src="docs/control-center.png" alt="Cutefish Control Center with glass widgets" width="49%">
</p>

## Quick start

```bash
git clone https://github.com/6erk/cuterfish.git
cd cuterfish
./install.sh                # menu: pick features, then install
```

Run the installer as your normal user. It calls `sudo` when a feature needs root. On first use, `./install.sh` shows every feature with a `[x]` mark for the defaults. Enter a number to pick or unpick a feature, `a` = all, `n` = none, `d` = defaults, `i` = install, `q` = quit.

```bash
./install.sh --list                          # every feature, what it needs, what is installed
./install.sh --dry-run --all                 # print the plan, change nothing
./install.sh --features macos-cursors,cutefish-aeri
./install.sh --all
./install.sh --default
./install.sh --remove cutefish-aeri          # features that ship a remove.sh
./install.sh --help
```

Log out and back in (or reboot) after an install, so the desktop, the theme and the login screen pick up the new files.

## Features

### Desktop shell

- 🪟 **Glass menu bar and app menus** - A floating or docked glass bar with size, magnification, glass and style settings, a profile picture, a fast right-click menu, and app menus.
- 🎛️ **Control Center and glass widgets** - Wi-Fi, Bluetooth, sound, display brightness, dark mode, do not disturb, caffeine, screenshot, tiling, microphone, camera, power profile and a square media tile with a player picker. Each module is its own glass widget; slider knobs stay visible.
- 🗂️ **Overview** - Window cards with a larger close button, and a desk strip without a black gap.
- 🧩 **Tiling window management** - Tiles fit their exact cells. Two apps open side by side by default. Windows change the grid when you snap them to an edge, keep their order across raises and menus, and resize with a divider. Apps are resized natively where they can; apps that keep their own size are scaled evenly, never stretched, and their window buttons stay normal size.
- 🚀 **Dock** - A glass dock with running indicators, a separator and the trash; it auto-hides and moves out of the way for menus and popups.
- 🧮 **Launchpad and app management** - Fullscreen apps menu with search, folders, drag reorder and info cards. Single and bulk delete remove the icon immediately for instant feedback, run one passwordless batch uninstall for the whole selection, bring failed entries back with the reason, and show a trash-bin icon on the "Deleted" notification.
- 🔔 **Notifications** - Banners and a notification centre, image previews, clear-all and do not disturb. Drag an image from a notification (for example a screenshot) straight into Drop.
- 🖼️ **Window controls and icons** - Glass round window buttons, a viewfinder-style screenshot icon, and a refreshed icon set drawn in the Cutefish style.

### Search and apps

- 🔎 **Spotlight** - Press `Meta+Space` for one glass card that searches apps, windows and files, does calculator and unit conversions, runs actions, and shows the shell's clipboard history and emoji. Press Enter or click a result once to copy or open it.
- 📋 **Clipboard history** - Built into the shell, with real image previews in the picker and in Spotlight.
- 🗃️ **File manager** - Zoom the browser and file dialog (`Ctrl+=`, `Ctrl+-`, `Ctrl+0`, `Ctrl+wheel`, buttons and menu), a cards view in the file dialog, and **Send via Drop** in the context menu.
- 📨 **Drop** - A local file transfer app for Cutefish: send files, folders and messages to nearby devices with no account and no internet. Round orbit-ring logo, dark and light look, and a clean start without the old black window.
- 🎵 **Aeri** - A fast native YouTube Music player with a Cutefish theme: floating sidebar, rounded cards, blue play pills, pill player bar, synced lyrics and dark and light modes that follow the desktop.
- 💻 **Cutefish apps and desktop** - Toolkit, framework, core, terminal, portal, settings, all apps and wallpapers, built with the Cuterfish overlay.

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
| `desktop` | Desktop | yes | Builds and installs Cutefish 1.0 from source with the Cuterfish overlay: toolkit, framework, icons, core, file manager, terminal, portal, settings, panel, all apps, wallpapers and the compositor. Spotlight is built only when `spotlight` is selected too. |
| `spotlight` | Desktop | yes | The Spotlight search overlay on one glass card. A Cuterfish original. Rebuilds the compositor with it switched on; `remove.sh` switches it off again. |
| `glass-theme` | Theme | yes | The Cutefish glass look for Cutefish apps, GTK 3 and 4 apps, Qt/KDE apps (Kvantum), the window buttons and Firefox. |
| `firefox-glass` | Theme | yes | The Firefox Glass layout in every Firefox profile. |
| `cutefish-greeter` | Login | yes | SDDM with the Cutefish login theme in the MacShell style, `cutefish-greeter-sync`, the 1:1 live preview helper, and SDDM as the display manager. |
| `app-removal-helper` | Desktop | yes | `/usr/local/bin/cutefish-uninstall-app` and its narrow sudoers rule for the Launchpad's Delete App actions. |
| `update-guard` | Maintenance | yes | `cuterfish-guard` with the pacman hook, apt hook and systemd timer. |
| `macos-cursors` | Theme | yes | The bundled MacOS-Like-Dark and MacOS-Like-Light cursor themes; sets the Cutefish cursor to MacOS-Like-Dark. |
| `cutefish-aeri` | Apps | yes | Aeri: the YouTube Music player ytm-rs with the Cutefish look, built from source. |

Each feature script also runs on its own:

```bash
bash features/macos-cursors/install.sh
```

### Install options

Build options for the desktop feature: `--full` (default, all apps), `--minimal` (core desktop), `--no-xwayland`, `--no-greeter` / `--keep-cutefish-greeter` (obsolete MacShell greeter build flag; the SDDM login screen does not need it), `-d PATH` work directory (default `~/cuterfish-build`), `-j N` jobs, `--repo-base URL`, `--skip-deps`.

State lives in `~/.config/cuterfish/features.state` (one line per installed feature: id, date). Backups go to `~/.local/share/cutefish-enhancements/backups/<stamp>/<feature>/`. The library log of a run is `$WORKDIR/library.log`; the desktop build log is `$WORKDIR/install.log`.

## More Cuterfish projects

| Project | Repository | What it is |
| --- | --- | --- |
| **Drop** | [6erk/cutefish-drop](https://github.com/6erk/cutefish-drop) | Local file transfer app for Cutefish, a LocalSend fork with the Cutefish look and the round orbit-ring logo. |
| **Aeri** | [6erk/cutefish-aeri](https://github.com/6erk/cutefish-aeri) | Native YouTube Music player (ytm-rs fork) with the Cutefish theme. |
| **Cutefish login screen** | [6erk/cutefish-sddm-theme](https://github.com/6erk/cutefish-sddm-theme) | SDDM login theme in the MacShell style, with login screen settings sync, live preview and system cursor support. |

## Repository layout

```
install.sh                 feature manager (menu, --features, --all, --default, --list, --remove, --dry-run)
lib/common.sh              shared helpers: output, packages, root, backups, feature state, feature.conf reader
features/<id>/feature.conf manifest: title, summary, category, depends, default, needs
features/<id>/install.sh   installs the feature (standalone or through install.sh)
features/<id>/remove.sh    removes it again (when removal is safe)
features/<id>/payload/     files the feature installs (theme, greeter, guard, cursor themes)
features/desktop/overlay/  the Cuterfish sources that are copied over the clean Cutefish 1.0 clones
website/                   the product website draft (static files, no build step)
```

### Desktop engine (`features/desktop/install.sh`)

The old all-in-one installer is now the `desktop` feature. It keeps its engine: package lists per package manager (pacman, apt, dnf, zypper), the pinned Skia/PDFium build, libghostty-vt, LZFSE, build levels, and the compositor options. The work directory default is still `~/cuterfish-build`; an existing work directory from the old installer can be reused (`./install.sh --features desktop -d ~/cuterfish-build`).

`features/desktop/overlay/` holds the Cuterfish sources for `cutefish-compositor`, `cutefish-toolkit`, `cutefish-core`, `cutefish-settings` and `filemanager`. The compositor overlay includes the glass look with each Control Center module as its own glass (look packs can still ask for `grouped`), the always-visible level slider knob, the square music module whose cover grows with the tile and works with every MPRIS player, the bigger glass close button on the overview cards, the desk switch strip without the black gap, the tiling grid order that stays put across raises and menus, a faster right-click plate on the menu bar, the single-button sound popup, the Spotlight addon sources, and the refreshed icon set. The file manager overlay adds zoom (Ctrl+= / Ctrl+- / Ctrl+0, Ctrl+wheel, the zoom buttons and menu; larger or smaller grid cards, list icons and previews) to the browser and the select-files dialog, and the cards view to the select-files dialog.

### Spotlight addon (`features/spotlight`)

Spotlight is Cuterfish's own work: upstream Cutefish has no Spotlight, and its files are not in the upstream history. It lives in the compositor's sources under `src/shell/spotlight/` and is compiled through the `CUTEFISH_SPOTLIGHT` CMake option (default `ON`). The desktop feature passes `-DCUTEFISH_SPOTLIGHT=OFF` unless `spotlight` is selected in the same run or is already recorded as installed in `features.state`, so a desktop without the addon has none of it while a later desktop rebuild keeps an installed Spotlight. `features/spotlight/install.sh` switches the option on in the desktop feature's work directory, builds only `cutefish-compositor`, installs `/usr/bin/cutefish-compositor` and snapshots it with the update guard. The clipboard tab uses the shell's built-in clipboard history (no `cliphist`, `wl-copy` or `wl-paste`).

### Cursor themes

`features/macos-cursors/payload/icons/` bundles the cursor parts (`cursors/`, `index.theme`, `AUTHORS`, `COPYING`) of MacOS-Like-Dark and MacOS-Like-Light from [Scrimas/MacOS-Like](https://github.com/Scrimas/MacOS-Like) (GPL-3.0). They install offline, with no external installer.

### Apps

- **Aeri** - source at [6erk/cutefish-aeri](https://github.com/6erk/cutefish-aeri), a fork of ytm-rs. The feature clones it when no local checkout is found (`../cutefish-aeri` or `$CUTEFISH_AERI_SRC`), builds with `cargo build --release` and installs `/usr/local/bin/cutefish-aeri` with its menu entry and icon.
- **Drop** - source at [6erk/cutefish-drop](https://github.com/6erk/cutefish-drop), a fork of LocalSend with the Cutefish look, the name Drop and a round orbit-ring logo.

### Update guard

`cuterfish-guard` keeps a pristine copy of the files the features install. `restore` runs after package transactions (pacman hook, apt `DPkg::Post-Invoke`), at boot and hourly, and puts changed or missing files back. `forget` stops protecting paths, used by the remove scripts. `--remove update-guard` removes the guard itself.

```bash
sudo cuterfish-guard status      # protected files that differ
sudo cuterfish-guard restore     # put them back now
```

## License

Cuterfish is BSD-3-Clause; see [LICENSE](LICENSE). Bundled and forked parts keep their own licenses: the cursor themes are GPL-3.0, Drop is Apache-2.0 (LocalSend fork), Aeri is GPL-3.0 (ytm-rs fork), and the login screen is GPL-3.0 with MIT-licensed MacShell glass parts.
