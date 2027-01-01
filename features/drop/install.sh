#!/usr/bin/env bash
# Feature: Drop, the local file transfer app for Cutefish (a LocalSend fork
# with the Cutefish look and the round orbit-ring logo).
#
# Debian 13 x86_64: installs the pre-built cutefish-drop package.
# Other systems: builds the native C++20/Skia app from source with CMake,
# Ninja and Cargo (the Rust protocol engine is a static library), then installs
# /usr/bin/cutefish-drop, /usr/share/cutefish-drop, the desktop entry, the
# hicolor icons and the D-Bus service. Source lookup, in order:
#   1. $CUTEFISH_DROP_SRC
#   2. ../cutefish-drop next to this library (a source checkout)
#   3. $CUTERFISH_WORKDIR/cutefish-drop (cloned from
#      https://github.com/6erk/cutefish-drop when missing)
#
# Works on its own:  bash features/drop/install.sh

set -Eeuo pipefail
FEATURE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
CUTERFISH_ROOT=$(cd "$FEATURE_DIR/../.." && pwd -P)
_prebuilt_given=${CUTERFISH_PREBUILT:+1}
# shellcheck source=../../lib/common.sh
source "$CUTERFISH_ROOT/lib/common.sh"

# Run on its own on Debian 13 x86_64: use the pre-built package like the
# library manager does. CUTERFISH_PREBUILT=0 or --from-source still builds
# from source.
if [[ -z $_prebuilt_given && ${CUTERFISH_FROM_SOURCE:-0} != 1 ]] && \
   is_debian13 && [[ $(uname -m) == x86_64 ]]; then
    CUTERFISH_PREBUILT=1
fi

(( CUTERFISH_DRY_RUN )) && { info "dry run: would install Drop (/usr/bin/cutefish-drop)"; exit 0; }

DROP_FILES=(/usr/bin/cutefish-drop
            /usr/share/cutefish-drop
            /usr/share/applications/cutefish-drop.desktop
            /usr/share/icons/hicolor/512x512/apps/cutefish-drop.png
            /usr/share/icons/hicolor/256x256/apps/cutefish-drop-256.png
            /usr/share/dbus-1/services/org.cutefish.Drop.service)

# Debian 13 x86_64: install the pre-built cutefish-drop package.
if prebuilt_enabled; then
    prebuilt_dir=$(prebuilt_ensure drop)
    init_root
    prebuilt_install "$prebuilt_dir" drop
    [[ -x /usr/bin/cutefish-drop ]] || die "The cutefish-drop package did not install /usr/bin/cutefish-drop."
    if [[ -x /usr/local/bin/cuterfish-guard ]]; then
        as_root /usr/local/bin/cuterfish-guard snapshot "${DROP_FILES[@]}" >/dev/null 2>&1 || true
    fi
    info "Drop installed from the pre-built Debian 13 package: /usr/bin/cutefish-drop (menu entry: Drop)."
    exit 0
fi

DROP_URL=${CUTEFISH_DROP_URL:-https://github.com/6erk/cutefish-drop.git}
INSTALL_DEPS=1
(( CUTERFISH_SKIP_DEPS )) && INSTALL_DEPS=0

# --- source -----------------------------------------------------------------
src=${CUTEFISH_DROP_SRC:-}
if [[ -z $src && -f $CUTERFISH_ROOT/../cutefish-drop/CMakeLists.txt ]]; then
    src=$(cd "$CUTERFISH_ROOT/../cutefish-drop" && pwd -P)
fi
if [[ -z $src ]]; then
    src="${CUTERFISH_WORKDIR:-$HOME/cuterfish-build}/cutefish-drop"
    if [[ ! -f $src/CMakeLists.txt ]]; then
        command -v git >/dev/null 2>&1 || die "git is missing and no local cutefish-drop source was found."
        info "Cloning $DROP_URL"
        mkdir -p "${CUTERFISH_WORKDIR:-$HOME/cuterfish-build}"
        retry git clone --depth 1 "$DROP_URL" "$src" || die "Could not clone $DROP_URL"
    fi
fi
[[ -f $src/CMakeLists.txt ]] || die "No CMakeLists.txt in the cutefish-drop source: $src"

# --- tools ------------------------------------------------------------------
if (( INSTALL_DEPS )); then
    for tool in cmake ninja g++ pkg-config git; do
        command -v "$tool" >/dev/null 2>&1 && continue
        info "Installing build dependency: $tool"
        case $tool in
            g++) pkg_install build-essential g++ ;;
            ninja) pkg_install ninja-build ;;
            *) pkg_install "$tool" ;;
        esac || true
    done
fi
command -v cmake >/dev/null 2>&1 || die "cmake is missing: install CMake, then run the feature again."
command -v ninja >/dev/null 2>&1 || command -v make >/dev/null 2>&1 || die "ninja or make is missing."

# cargo: use rustup's default location when it is not on PATH.
if [[ -d ${CARGO_HOME:-$HOME/.cargo}/bin ]]; then
    export PATH="${CARGO_HOME:-$HOME/.cargo}/bin:$PATH"
fi
if ! command -v cargo >/dev/null 2>&1; then
    if (( INSTALL_DEPS )); then
        info "Installing Rust with rustup (minimal profile)"
        command -v curl >/dev/null 2>&1 || pkg_install curl || true
        curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs | sh -s -- -y --profile minimal || true
        export PATH="${CARGO_HOME:-$HOME/.cargo}/bin:$PATH"
    fi
fi
command -v cargo >/dev/null 2>&1 || die "cargo is missing: install Rust (https://rustup.rs), then run the feature again."

# --- build ------------------------------------------------------------------
build=${CUTEFISH_DROP_BUILD_DIR:-$src/build-linux}
generator=()
command -v ninja >/dev/null 2>&1 && generator=(-G Ninja)
toolkit_prefix=${CUTEFISH_TOOLKIT_PREFIX:-/usr}
if ! cmake -S "$src" -B "$build" "${generator[@]}" \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
        -DCMAKE_PREFIX_PATH="$toolkit_prefix"; then
    die "Drop needs the Cutefish Toolkit (find_package(CutefishToolkit)); install cutefish-toolkit or set CUTEFISH_TOOLKIT_PREFIX to its prefix."
fi
info "Building Drop (C++20 + Skia toolkit + Rust engine)"
cmake --build "$build" -j "${CUTERFISH_JOBS:-$(nproc 2>/dev/null || echo 2)}" || die "The Drop build failed."
[[ -x $build/cutefish-drop ]] || die "The Drop build finished but no binary was found at $build/cutefish-drop."

# --- install ----------------------------------------------------------------
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
DESTDIR="$stage" cmake --install "$build" --prefix /usr || die "Could not stage the Drop install."
init_root
backup_dir=$(make_backup_dir drop)
backup_path /usr/share/cutefish-drop "$backup_dir"
as_root rm -rf /usr/lib/cutefish-drop
as_root cp -a "$stage/usr/." /usr/
as_root install -Dm644 "$src/data/icons/cutefish-drop.png" /usr/share/icons/hicolor/512x512/apps/cutefish-drop.png
as_root install -Dm644 "$src/data/icons/cutefish-drop-256.png" /usr/share/icons/hicolor/256x256/apps/cutefish-drop-256.png
if command -v update-desktop-database >/dev/null 2>&1; then
    as_root update-desktop-database /usr/share/applications >/dev/null 2>&1 || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    as_root gtk-update-icon-cache -q -t -f /usr/share/icons/hicolor >/dev/null 2>&1 || true
fi
if [[ -x /usr/local/bin/cuterfish-guard ]]; then
    as_root /usr/local/bin/cuterfish-guard snapshot "${DROP_FILES[@]}" >/dev/null 2>&1 || true
fi
info "Drop installed: /usr/bin/cutefish-drop (menu entry: Drop)."
