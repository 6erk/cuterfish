#!/usr/bin/env bash
#
# Feature: Cutefish Aeri, the YouTube Music player (a ytm-rs fork with the
# Cutefish look, dark and light themes that follow Cutefish).
#
# Debian 13 x86_64: installs the pre-built cutefish-aeri package.
# Other systems: builds the Rust project with cargo and installs it into
# /usr/local as `cutefish-aeri`. Source lookup, in order:
#   1. $CUTEFISH_AERI_SRC
#   2. ../cutefish-aeri next to this library (a source checkout)
#   3. $CUTERFISH_WORKDIR/cutefish-aeri (cloned from
#      https://github.com/6erk/cutefish-aeri when missing)
#
# Works on its own:  bash features/aeri/install.sh

set -Eeuo pipefail
FEATURE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
CUTERFISH_ROOT=$(cd "$FEATURE_DIR/../.." && pwd -P)
# shellcheck source=../../lib/common.sh
source "$CUTERFISH_ROOT/lib/common.sh"

if (( CUTERFISH_DRY_RUN )); then
    if prebuilt_enabled; then
        info "dry run: would install Cutefish Aeri from the pre-built Debian 13 package"
    else
        info "dry run: would build and install Cutefish Aeri into /usr/local"
    fi
    exit 0
fi

# Debian 13 x86_64: install the pre-built cutefish-aeri package (no cargo build).
if prebuilt_enabled; then
    prebuilt_dir=$(prebuilt_ensure aeri)
    init_root
    prebuilt_install "$prebuilt_dir" aeri
    [[ -x /usr/bin/cutefish-aeri ]] || die "The cutefish-aeri package did not install /usr/bin/cutefish-aeri."
    if [[ -x /usr/local/bin/cuterfish-guard ]]; then
        as_root /usr/local/bin/cuterfish-guard snapshot /usr/bin/cutefish-aeri \
            /usr/share/applications/cutefish-aeri.desktop \
            /usr/share/icons/hicolor/256x256/apps/cutefish-aeri.png >/dev/null 2>&1 || true
    fi
    info "Cutefish Aeri installed from the pre-built Debian 13 package: /usr/bin/cutefish-aeri (menu entry: Aeri)."
    exit 0
fi

AERI_URL=${CUTEFISH_AERI_URL:-https://github.com/6erk/cutefish-aeri.git}
INSTALL_DEPS=1
(( CUTERFISH_SKIP_DEPS )) && INSTALL_DEPS=0
init_root
work_tmpdir

# Aeri links GTK 3, WebKitGTK, libxdo, D-Bus and ALSA on Linux. Install the
# development packages when a pkg-config module is missing.
if (( INSTALL_DEPS )); then
    missing_aeri_deps=0
    for tool in pkg-config git curl cc; do
        command -v "$tool" >/dev/null 2>&1 || { missing_aeri_deps=1; break; }
    done
    if (( ! missing_aeri_deps )); then
        for module in gdk-3.0 gtk+-3.0 webkit2gtk-4.1 libsoup-3.0 libxdo dbus-1 alsa; do
            pkg-config --exists "$module" || { missing_aeri_deps=1; break; }
        done
    fi
    if (( missing_aeri_deps )); then
        info "Installing Aeri build dependencies"
        case $(pkg_manager || true) in
            pacman)
                aeri_deps=(gcc make git curl pkgconf perl gtk3 webkit2gtk-4.1\
                    xdotool dbus alsa-lib)
                ;;
            apt-get)
                aeri_deps=(build-essential git curl pkg-config perl libasound2-dev\
                    libgtk-3-dev libwebkit2gtk-4.1-dev libxdo-dev libdbus-1-dev)
                ;;
            dnf)
                aeri_deps=(gcc gcc-c++ make git curl pkgconf-pkg-config perl\
                    alsa-lib-devel gtk3-devel webkit2gtk4.1-devel libxdo-devel dbus-devel)
                ;;
            zypper)
                aeri_deps=(gcc gcc-c++ make git curl pkg-config perl alsa-devel\
                    gtk3-devel webkit2gtk3-devel libxdo-devel dbus-1-devel)
                ;;
            *)
                aeri_deps=()
                ;;
        esac
        if (( ${#aeri_deps[@]} > 0 )); then
            pkg_install_missing "${aeri_deps[@]}" || {
                warn "Installing the whole Aeri package set failed; trying each package alone."
                for dep in "${aeri_deps[@]}"; do
                    pkg_install_missing "$dep" >/dev/null 2>&1 || true
                done
            }
        fi
    fi
fi

# Rust: Aeri's locked dependencies need Rust 1.95 or newer.
if (( INSTALL_DEPS )); then
    ensure_rust 1 || die "Could not install Rust 1.95 or newer with rustup."
fi
ensure_rust 0 || die "Rust 1.95 or newer (cargo and rustc) is needed: install it with rustup (https://rustup.rs), then run the feature again."

# --- source -----------------------------------------------------------------
src=${CUTEFISH_AERI_SRC:-}
if [[ -z $src && -f $CUTERFISH_ROOT/../cutefish-aeri/Cargo.toml ]]; then
    src=$(cd "$CUTERFISH_ROOT/../cutefish-aeri" && pwd -P)
fi
if [[ -z $src ]]; then
    src="$CUTERFISH_WORKDIR/cutefish-aeri"
    if [[ ! -f $src/Cargo.toml ]]; then
        command -v git >/dev/null 2>&1 || die "git is missing and no local cutefish-aeri source was found."
        info "Cloning $AERI_URL"
        mkdir -p "$CUTERFISH_WORKDIR"
        retry git clone --depth 1 "$AERI_URL" "$src" || die "Could not clone $AERI_URL"
    fi
fi
[[ -f $src/Cargo.toml ]] || die "No Cargo.toml in the Cutefish Aeri source: $src"

# --- build and install ------------------------------------------------------
JOBS=$(default_jobs)
# The release profile uses fat LTO and one codegen unit. On a laptop that
# link takes many GiB of RAM and makes the whole desktop unusable, so source
# builds turn LTO off and use more codegen units.
rust_flags=(--config 'profile.release.lto=false' --config 'profile.release.codegen-units=16')
locked=()
if [[ -f $src/Cargo.lock ]]; then
    if (cd "$src" && cargo metadata --locked --no-deps --format-version 1 >/dev/null 2>&1); then
        locked=(--locked)
    else
        warn "Cargo.lock is out of date; building without --locked."
    fi
fi
info "Building Cutefish Aeri from $src (cargo, jobs: $JOBS)."
info "This can take a while on a laptop. The build runs at low priority and shows cargo progress below."
export CARGO_BUILD_JOBS="$JOBS"
( cd "$src" && run_low_priority cargo build --release "${locked[@]}" "${rust_flags[@]}" ) || \
    die "The Cutefish Aeri build failed. See the cargo output above."
bin="$src/target/release/ytm-rs"
[[ -x $bin ]] || bin="$src/target/release/cutefish-aeri"
[[ -x $bin ]] || die "The build finished but no ytm-rs binary was found under $src/target/release."

icon="$src/assets/icon/icon.png"
[[ -f $icon ]] || icon="$src/assets/icon/128x128.png"
as_root install -Dm755 "$bin" /usr/local/bin/cutefish-aeri
installed=(/usr/local/bin/cutefish-aeri)
if [[ -f $icon ]]; then
    as_root install -Dm644 "$icon" /usr/local/share/icons/hicolor/256x256/apps/cutefish-aeri.png
    installed+=(/usr/local/share/icons/hicolor/256x256/apps/cutefish-aeri.png)
fi
cat > "$CUTERFISH_WORKDIR/cutefish-aeri.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=Aeri
GenericName=YouTube Music Player
Comment=YouTube Music player with the Cutefish look
Exec=cutefish-aeri %U
Icon=cutefish-aeri
Terminal=false
Categories=AudioVideo;Audio;Player;
StartupWMClass=ytm-rs
EOF
as_root install -Dm644 "$CUTERFISH_WORKDIR/cutefish-aeri.desktop" /usr/local/share/applications/cutefish-aeri.desktop
installed+=(/usr/local/share/applications/cutefish-aeri.desktop)
if command -v update-desktop-database >/dev/null 2>&1; then
    as_root update-desktop-database /usr/local/share/applications >/dev/null 2>&1 || true
fi
if [[ -x /usr/local/bin/cuterfish-guard ]]; then
    as_root /usr/local/bin/cuterfish-guard snapshot "${installed[@]}" >/dev/null 2>&1 || true
fi
info "Cutefish Aeri installed: /usr/local/bin/cutefish-aeri (menu entry: Aeri)."
