# Debian 13 pre-built packages

The pre-built Debian 13 (trixie) x86_64 packages live in the repository under
`prebuilt/debian13/` (and are also packed into the `Cuterfish 1.0.0` release
archive `cuterfish-1.0.0.tar.gz` as an offline copy).

On Debian 13 x86_64 (and on Cutefish, which is built on Debian 13) the
walkthrough asks whether you run the regular Debian-based CutefishOS; answer
`Y` to install those packages and build nothing:

```sh
curl -fsSL https://6erk.github.io/cuterfish/install.sh | bash
# walkthrough: answer Y to the CutefishOS question, pick features, review, confirm
```

Answer `n` to build from source instead. Unattended runs on Debian 13 x86_64
still use the packages by default.

The first run saves the installer in `~/.local/share/cuterfish` and links the
short command `cuterfish` in `~/.local/bin`, so later runs can use `cuterfish`
(or the saved copy, `~/.local/share/cuterfish/install.sh` by default). For
unattended runs pass a selection after `bash -s --`, for example
`curl -fsSL https://6erk.github.io/cuterfish/install.sh | bash -s -- --default`;
`cuterfish --help` lists every feature flag and what it bundles.

The standalone installer downloads only the feature files and the `.deb` files
of the selected features from `prebuilt/debian13/`, checks them against
`SHA256SUMS`, and runs `apt-get install` on them. Nothing is cloned or
compiled: not the Cutefish projects, not Skia or PDFium, not libghostty-vt or
LZFSE, not Aeri or Drop (no cargo build). Dependencies come from the normal
Debian 13 repositories. Other distributions, and Debian 13 with
`--from-source`, keep the source build.

Cases:

- A standalone run downloads the selected `.deb` files into
  `~/cuterfish-build/prebuilt/debian13/` and reuses them on later runs. The
  package index is refreshed on every run, so rebuilt packages are picked up.
- In a git checkout, `prebuilt/debian13/` is already there and used directly.
- `--prebuilt-dir PATH` installs from a local folder (offline use, testing).
- `--from-source` ignores the packages and builds from source as before.

Packages (all version `1.0.0`, architecture `amd64`):

`cutefish-toolkit`, `cutefish-framework`, `cutefish-qt-plugins`,
`cutefish-icons`, `cutefish-wallpapers`, `cutefish-core`,
`cutefish-filemanager`, `cutefish-terminal`, `cutefish-portal`,
`cutefish-settings`, `cutefish-system-monitor`, `cutefish-text-editor`,
`cutefish-video-player`, `cutefish-calendar`, `cutefish-calculator`,
`cutefish-clock`, `cutefish-disk-utility`, `cutefish-preview`,
`cutefish-compositor`, `cutefish-aeri`, `cutefish-drop`, plus the metapackages
`cutefish-desktop` (all of the desktop) and `cutefish-desktop-minimal` (the
core desktop).

The compositor package is built with the Cuterfish overlay, XWayland support and
Spotlight (`-DCUTEFISH_SPOTLIGHT=ON`), so the `spotlight` feature has nothing to
rebuild on Debian 13.

## How the packages are built

The scripts in this folder are meant to run inside Debian 13 (trixie) x86_64
with network access, for example a VM:

1. Install the build dependencies (the list is at the top of
   `build-packages.sh`; it includes the Qt private headers, `librsvg2-dev`,
   `libmpv-dev`, `libical-dev`, the XCB composite/sync headers and the Aeri
   libraries `libasound2-dev`, `libgtk-3-dev`, `libwebkit2gtk-4.1-dev`,
   `libxdo-dev`, `libdbus-1-dev`). Aeri's locked dependencies need Rust 1.95
   or newer, so `build-packages.sh` installs Rust stable with rustup when the
   system `cargo` is older (Debian 13 ships 1.85).
2. Put the Cuterfish overlay in `~/cf/overlay` (the
   `features/desktop/overlay/` folder of the cuterfish repository), the Aeri
   source in `~/cf/src/cutefish-aeri` and the Drop source in
   `~/cf/src/cutefish-drop`. Drop is the native C++20/Skia app: it needs Rust
   (`cargo`) for its protocol engine and its build deps are the C++20 compiler,
   `cmake`, `ninja-build` and the Cutefish Toolkit development files (installed
   by the toolkit build in the same tree).
3. Run `fetch-sources.sh`: it fetches the pinned Cutefish 1.0 revisions, applies
   the overlay, and fetches the pinned Skia and PDFium sources.
4. Run `build-packages.sh`: it builds libghostty-vt and LZFSE, builds every
   project in dependency order, stages each project with `DESTDIR`, builds Aeri
   with cargo, builds Drop with CMake/Ninja and cargo, and runs `make-debs.py`,
   which creates the `.deb` files with their shared-library dependencies, plus
   `Packages` and `SHA256SUMS`.

To rebuild only the compositor after an overlay update:

```sh
cd ~/cf/src/cutefish-compositor && git checkout -- .   # then re-apply overlay
bash ~/cf/build-packages.sh --only cutefish-compositor
```

## Publishing

Commit the rebuilt `.deb` files, `Packages` and `SHA256SUMS` under
`prebuilt/debian13/`; the installer fetches them from the repository. The
optional full offline archive is made by `make-release-tarball.sh`, which
copies the cuterfish repository, the `packaging/` folder and
`prebuilt/debian13/` into `cuterfish-1.0.0.tar.gz` for the `Cuterfish 1.0.0`
release (tag `v1.0.0`).
