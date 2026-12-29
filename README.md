# Cuterfish

Extra features for **Cutefish 1.0** on Linux. Every feature lives in `features/<name>/` and can be installed on its own, so you pick what you want: all of them, the defaults, or a hand-picked set.

Cuterfish is not a new desktop. It starts from the Cutefish 1.0 projects and adds the Cuterfish overlay on top: a glass menu bar and panels, a built Control Center with standalone glass widgets, an overview, tiling, dock and Launchpad work, notifications, window controls, the MacShell login and lock screen, the Cutefish glass theme for other apps, the bundled MacOS-Like cursors, and two apps in the same look: **Cutefish Study** and **Aeri** (YouTube Music). Spotlight, the search overlay (Meta+Space), is a Cuterfish original and a separate addon: pick `spotlight` together with `desktop`, or add it later.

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
./install.sh --features macos-cursors,cutefish-study
./install.sh --all
./install.sh --default
./install.sh --remove cutefish-aeri          # features that ship a remove.sh
./install.sh --help
```

Build options for the desktop feature: `--full` (default, all apps), `--minimal` (core desktop), `--no-xwayland`, `--no-greeter` / `--keep-cutefish-greeter` (do not build the compositor for the MacShell login screen), `-d PATH` work directory (default `~/cuterfish-build`), `-j N` jobs, `--repo-base URL`, `--skip-deps`.

State lives in `~/.config/cuterfish/features.state` (one line per installed feature: id, date). Backups go to `~/.local/share/cutefish-enhancements/backups/<stamp>/<feature>/`. The library log of a run is `$WORKDIR/library.log`; the desktop build log is `$WORKDIR/install.log`.

Log out and back in (or reboot) after an install, so the desktop, the theme and the login screen pick up the new files.

## Features

| Feature | Category | Default | What it adds |
| --- | --- | --- | --- |
| `desktop` | Desktop | yes | Builds and installs Cutefish 1.0 from source with the Cuterfish overlay: toolkit, framework, icons, core, file manager (zoom in the browser and the file dialog, cards view in the file dialog), terminal, portal, settings, panel, all apps, wallpapers and the compositor. Spotlight is not built unless `spotlight` is selected too. |
| `spotlight` | Desktop | yes | The Spotlight search overlay (apps, windows, files, calculator and units, actions, the shell's clipboard history, emoji) on one glass card. A Cuterfish original, not part of upstream Cutefish. Rebuilds the compositor with it switched on; `remove.sh` switches it off again. |
| `glass-theme` | Theme | yes | The Cutefish glass look for the Cutefish apps, GTK 3 and 4 apps, Qt/KDE apps (Kvantum), the window buttons and Firefox, plus the SDDM Liquid Glass login theme. |
| `firefox-glass` | Theme | yes | The Firefox Glass layout (`userChrome.css`, `userContent.css`, `user.js`) in every Firefox profile. |
| `macshell-greeter` | Login | yes | The MacShell login and lock screen (greetd + sway + quickshell), its sync helper and autostart entry; greetd becomes the display manager. |
| `app-removal-helper` | Desktop | yes | `/usr/local/bin/cutefish-uninstall-app` and its narrow sudoers rule for the Launchpad's Delete App actions. |
| `update-guard` | Maintenance | yes | `cuterfish-guard` with the pacman hook, apt hook and systemd timer, so system updates and Firefox resets cannot undo the installed features. |
| `macos-cursors` | Theme | yes | The bundled MacOS-Like-Dark and MacOS-Like-Light cursor themes in `/usr/share/icons`; sets the Cutefish cursor to MacOS-Like-Dark. |
| `cutefish-study` | Apps | yes | Cutefish Study: notes with LaTeX previews, PDF editor, planner and calculator (Qt 6, dark and light, Cutefish glass look). Built from source. |
| `cutefish-aeri` | Apps | yes | Aeri: the YouTube Music player ytm-rs with the Cutefish look (Cutefish preset, glass round window buttons, sidebar, dark and light themes that follow Cutefish). Built from source. |

Each feature script also runs on its own:

```bash
bash features/macos-cursors/install.sh
bash features/cutefish-study/install.sh
```

## Layout

```
install.sh                 feature manager (menu, --features, --all, --default, --list, --remove, --dry-run)
lib/common.sh              shared helpers: output, packages, root, backups, feature state, feature.conf reader
features/<id>/feature.conf manifest: title, summary, category, depends, default, needs
features/<id>/install.sh   installs the feature (standalone or through install.sh)
features/<id>/remove.sh    removes it again (when removal is safe)
features/<id>/payload/     files the feature installs (theme, greeter, guard, cursor themes)
features/desktop/overlay/  the Cuterfish sources that are copied over the clean Cutefish 1.0 clones
```

### Desktop engine (`features/desktop/install.sh`)

The old all-in-one installer is now the `desktop` feature. It keeps its engine: package lists per package manager (pacman, apt, dnf, zypper), the pinned Skia/PDFium build, libghostty-vt, LZFSE, build levels, and the compositor options. The work directory default is still `~/cuterfish-build`; an existing work directory from the old installer can be reused (`./install.sh --features desktop -d ~/cuterfish-build`).

`features/desktop/overlay/` holds the Cuterfish sources for `cutefish-compositor`, `cutefish-toolkit`, `cutefish-core`, `cutefish-settings` and `filemanager`. The current compositor changes are included: the glass look with each Control Center module as its own glass (look packs can still ask for `grouped`), the always-visible level slider knob, the square music module whose cover grows with the tile and with an MPRIS player picker that works with every player, the bigger glass close button on the overview cards, the desk switch strip without the black gap, the tiling grid order that stays put across raises and menus, a faster right-click plate on the menu bar, the Control Center sound icon that mutes (and a sound bar that follows the mute state, also when the keyboard mute key was used), the viewfinder-with-sparkle screenshot icon, and the Spotlight addon sources (concentric search field, clipboard history from the shell's own `org.cutefish.ClipboardHistory`, drawn clipboard tab). The file manager overlay adds zoom (Ctrl+= / Ctrl+- / Ctrl+0, Ctrl+wheel, the zoom buttons and menu; larger or smaller grid cards, list icons and previews) to the browser and the select-files dialog, and the cards view to the select-files dialog.

### Spotlight addon (`features/spotlight`)

The Spotlight overlay is Cuterfish's own work: upstream Cutefish has no Spotlight, and its files are not in the upstream history. It lives in the compositor's sources under `src/shell/spotlight/` and is compiled through the `CUTEFISH_SPOTLIGHT` CMake option (default `ON`). The desktop feature passes `-DCUTEFISH_SPOTLIGHT=OFF` unless `spotlight` is selected in the same run or is already recorded as installed in `features.state`, so a desktop without the addon has none of it while a later desktop rebuild keeps an installed Spotlight. `features/spotlight/install.sh` switches the option on in the desktop feature's work directory, builds only `cutefish-compositor` (the option is a compile definition on that target only, so the switch rebuilds only its own sources and the Spotlight library), installs `/usr/bin/cutefish-compositor` and snapshots it with the update guard. It needs the desktop feature's work directory; `./install.sh --remove spotlight` (or `remove.sh`) builds the compositor without it again. The clipboard tab uses the shell's built-in clipboard history (no `cliphist`, `wl-copy` or `wl-paste`).

### Cursor themes

`features/macos-cursors/payload/icons/` bundles the cursor parts (`cursors/`, `index.theme`, `AUTHORS`, `COPYING`) of MacOS-Like-Dark and MacOS-Like-Light from [Scrimas/MacOS-Like](https://github.com/Scrimas/MacOS-Like) (GPL-3.0). They install offline, with no external installer.

### Apps

* **Cutefish Study** — source at [6erk/cutefish-study](https://github.com/6erk/cutefish-study). The feature clones it when no local checkout is found next to the library (`../cutefish-study`) or in `$CUTEFISH_STUDY_SRC`, then builds with CMake/Ninja and installs to `/usr/local`.
* **Aeri** — source at [6erk/cutefish-aeri](https://github.com/6erk/cutefish-aeri), a fork of ytm-rs. The feature clones it when no local checkout is found (`../cutefish-aeri` or `$CUTEFISH_AERI_SRC`), builds with `cargo build --release` and installs `/usr/local/bin/cutefish-aeri` with its menu entry and icon.

### Update guard

`cuterfish-guard` keeps a pristine copy of the files the features install. `restore` runs after package transactions (pacman hook, apt `DPkg::Post-Invoke`), at boot and hourly, and puts changed or missing files back. `forget` stops protecting paths, used by the remove scripts. `--remove update-guard` removes the guard itself.

```bash
sudo cuterfish-guard status      # protected files that differ
sudo cuterfish-guard restore     # put them back now
```
