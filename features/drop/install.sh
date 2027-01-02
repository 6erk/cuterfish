#!/usr/bin/env bash
# Feature: Drop, the local file transfer app for Cutefish (a LocalSend fork
# with the Cutefish look and the round orbit-ring logo).
#
# Debian 13 x86_64: installs the pre-built cutefish-drop package.
# Other systems: builds the native C++20/Skia app from source with CMake,
# Ninja and Cargo (the Rust protocol engine is a static library), then installs
# /usr/bin/cutefish-drop, /usr/share/cutefish-drop, the desktop entry, the
# hicolor icons and the D-Bus service. Drop works on its own: when the
# Cutefish Toolkit is not installed, this script builds and installs the
# toolkit first (no desktop feature needed). Source lookup, in order:
#   1. $CUTEFISH_DROP_SRC
#   2. ../cutefish-drop next to this library (a source checkout)
#   3. $CUTERFISH_WORKDIR/cutefish-drop (cloned from
#      https://github.com/6erk/cutefish-drop when missing)
#
# Works on its own:  bash features/drop/install.sh

set -Eeuo pipefail
FEATURE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
CUTERFISH_ROOT=$(cd "$FEATURE_DIR/../.." && pwd -P)
# shellcheck source=../../lib/common.sh
source "$CUTERFISH_ROOT/lib/common.sh"

if (( CUTERFISH_DRY_RUN )); then
    if prebuilt_enabled; then
        info "dry run: would install Drop from the pre-built Debian 13 package"
    else
        info "dry run: would build Drop (and the Cutefish Toolkit when missing) and install /usr/bin/cutefish-drop"
    fi
    exit 0
fi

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
work_tmpdir

# --- source -----------------------------------------------------------------
src=${CUTEFISH_DROP_SRC:-}
if [[ -z $src && -f $CUTERFISH_ROOT/../cutefish-drop/CMakeLists.txt ]]; then
    src=$(cd "$CUTERFISH_ROOT/../cutefish-drop" && pwd -P)
fi
if [[ -z $src ]]; then
    src="${CUTERFISH_WORKDIR:-$HOME/cuterfish}/cutefish-drop"
    if [[ ! -f $src/CMakeLists.txt ]]; then
        command -v git >/dev/null 2>&1 || die "git is missing and no local cutefish-drop source was found."
        info "Cloning $DROP_URL"
        mkdir -p "${CUTERFISH_WORKDIR:-$HOME/cuterfish}"
        retry git clone --depth 1 "$DROP_URL" "$src" || die "Could not clone $DROP_URL"
    fi
fi
[[ -f $src/CMakeLists.txt ]] || die "No CMakeLists.txt in the cutefish-drop source: $src"

# --- toolkit and tools ------------------------------------------------------
toolkit_prefix=${CUTEFISH_TOOLKIT_PREFIX:-/usr}
toolkit_present() {
    local config
    for config in \
        "$toolkit_prefix/lib/cmake/CutefishToolkit/CutefishToolkitConfig.cmake" \
        "$toolkit_prefix/lib64/cmake/CutefishToolkit/CutefishToolkitConfig.cmake" \
        "$toolkit_prefix"/lib/*/cmake/CutefishToolkit/CutefishToolkitConfig.cmake \
        "$toolkit_prefix/share/cmake/CutefishToolkit/CutefishToolkitConfig.cmake"; do
        [[ -f $config ]] && return 0
    done
    return 1
}
need_toolkit=0
toolkit_present || need_toolkit=1
JOBS=$(default_jobs)

init_root
# cargo: use rustup's default location when it is not on PATH.
if [[ -d ${CARGO_HOME:-$HOME/.cargo}/bin ]]; then
    export PATH="${CARGO_HOME:-$HOME/.cargo}/bin:$PATH"
fi
if (( INSTALL_DEPS )); then
    missing_drop_deps=0
    drop_tools=(cmake pkg-config git curl g++)
    if (( need_toolkit )); then
        drop_tools+=(ninja clang clang++ python3)
    fi
    for tool in "${drop_tools[@]}"; do
        command -v "$tool" >/dev/null 2>&1 || { missing_drop_deps=1; break; }
    done
    if (( ! missing_drop_deps && ! need_toolkit )) && \
       ! command -v ninja >/dev/null 2>&1 && ! command -v make >/dev/null 2>&1; then
        missing_drop_deps=1
    fi
    if (( ! missing_drop_deps && need_toolkit )); then
        for module in wayland-client wayland-egl egl glesv2 fontconfig xkbcommon \
            libsystemd icu-uc icu-i18n libpng libwebp libwebpdemux libtiff-4 \
            libheif zlib libjxl libjxl_threads freetype2 harfbuzz libjpeg \
            expat 'wayland-protocols >= 1.39'; do
            pkg-config --exists "$module" || { missing_drop_deps=1; break; }
        done
    fi
    if (( missing_drop_deps )); then
        info "Installing Drop build dependencies"
        case $(pkg_manager || true) in
            pacman)
                drop_deps=(gcc make cmake ninja pkgconf git curl)
                if (( need_toolkit )); then
                    drop_deps+=(clang python gettext wayland wayland-protocols
                        libglvnd libxkbcommon systemd-libs mesa fontconfig
                        freetype2 harfbuzz icu libpng libjpeg-turbo expat
                        libwebp libtiff libheif libjxl zlib)
                fi
                ;;
            apt-get)
                drop_deps=(build-essential cmake ninja-build pkg-config git curl)
                if (( need_toolkit )); then
                    drop_deps+=(clang python3 gettext libwayland-dev
                        wayland-protocols libegl-dev libgles-dev libglvnd-dev
                        libxkbcommon-dev libsystemd-dev libfontconfig-dev
                        libfreetype-dev libharfbuzz-dev libicu-dev libpng-dev
                        libjpeg-dev zlib1g-dev libexpat1-dev libwebp-dev
                        libtiff-dev libheif-dev libjxl-dev)
                fi
                ;;
            dnf)
                drop_deps=(gcc-c++ make cmake ninja-build pkgconf-pkg-config git curl)
                if (( need_toolkit )); then
                    drop_deps+=(clang python3 gettext wayland-devel
                        wayland-protocols-devel libglvnd-devel libxkbcommon-devel
                        systemd-devel mesa-libEGL-devel mesa-libGLES-devel
                        fontconfig-devel freetype-devel harfbuzz-devel
                        libicu-devel libpng-devel libjpeg-turbo-devel zlib-devel
                        expat-devel libwebp-devel libtiff-devel libheif-devel
                        libjxl-devel)
                fi
                ;;
            zypper)
                drop_deps=(gcc-c++ make cmake ninja pkg-config git curl)
                if (( need_toolkit )); then
                    drop_deps+=(clang python3 gettext-tools wayland-devel
                        wayland-protocols-devel libglvnd-devel libxkbcommon-devel
                        systemd-devel Mesa-libEGL-devel Mesa-libGLESv2-devel
                        fontconfig-devel freetype2-devel harfbuzz-devel
                        libicu-devel libpng16-devel libjpeg8-devel zlib-devel
                        libexpat-devel libwebp-devel libtiff-devel libheif-devel
                        libjxl-devel)
                fi
                ;;
            *) drop_deps=() ;;
        esac
        if (( ${#drop_deps[@]} > 0 )); then
            pkg_install_missing "${drop_deps[@]}" || {
                warn "Installing the whole Drop package set failed; trying each package alone."
                for dep in "${drop_deps[@]}"; do
                    pkg_install_missing "$dep" >/dev/null 2>&1 || true
                done
            }
        fi
    fi
fi
command -v cmake >/dev/null 2>&1 || die "cmake is missing: install CMake, then run the feature again."
if (( need_toolkit )); then
    command -v ninja >/dev/null 2>&1 || die "ninja is missing: install Ninja to build the Cutefish Toolkit."
    command -v clang >/dev/null 2>&1 || die "clang is missing: install Clang to build Skia for the Cutefish Toolkit."
    command -v python3 >/dev/null 2>&1 || die "python3 is missing: install Python 3 to fetch Skia."
else
    command -v ninja >/dev/null 2>&1 || command -v make >/dev/null 2>&1 || die "ninja or make is missing."
fi

# Rust: Drop's protocol engine needs Rust 1.95 or newer.
if (( INSTALL_DEPS )); then
    ensure_rust 1 || die "Could not install Rust 1.95 or newer with rustup."
fi
ensure_rust 0 || die "Rust 1.95 or newer (cargo and rustc) is needed: install it with rustup (https://rustup.rs), then run the feature again."

# --- Cutefish Toolkit (standalone Drop) -------------------------------------
if (( need_toolkit )); then
    toolkit_src=
    if [[ -f $CUTERFISH_WORKDIR/cutefish-toolkit/CMakeLists.txt ]]; then
        toolkit_src=$CUTERFISH_WORKDIR/cutefish-toolkit
    elif [[ -f $CUTERFISH_ROOT/../cutefish-toolkit/CMakeLists.txt ]]; then
        toolkit_src=$(cd "$CUTERFISH_ROOT/../cutefish-toolkit" && pwd -P)
    fi
    if [[ -z $toolkit_src ]]; then
        toolkit_src="$CUTERFISH_WORKDIR/cutefish-toolkit"
        if [[ ! -f $toolkit_src/CMakeLists.txt ]]; then
            command -v git >/dev/null 2>&1 || die "git is missing and the Cutefish Toolkit is not installed."
            info "Cloning the Cutefish Toolkit (needed by Drop; the desktop is not installed)"
            mkdir -p "$CUTERFISH_WORKDIR"
            retry git clone --depth 1 "$CUTERFISH_REPO_BASE/cutefish-toolkit.git" "$toolkit_src" || \
                die "Could not clone the Cutefish Toolkit. Install cutefish-toolkit or set CUTEFISH_TOOLKIT_PREFIX."
        fi
    fi
    [[ -f $toolkit_src/CMakeLists.txt ]] || die "No CMakeLists.txt in the Cutefish Toolkit source: $toolkit_src"
    info "Fetching Skia for the Cutefish Toolkit (first build only)"
    ( cd "$toolkit_src" && retry bash scripts/fetch-skia.sh ) || \
        die "Fetching Skia failed. Check the network connection and run the feature again."
    toolkit_build=$CUTERFISH_WORKDIR/build/cutefish-toolkit
    toolkit_flags=(-DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DCMAKE_INSTALL_PREFIX="$toolkit_prefix")
    if command -v mold >/dev/null 2>&1; then
        toolkit_flags+=(-DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=mold -DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=mold)
    elif command -v ld.lld >/dev/null 2>&1; then
        toolkit_flags+=(-DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld -DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=lld)
    fi
    if command -v ccache >/dev/null 2>&1; then
        toolkit_flags+=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
    fi
    skia_ninja=
    if command -v ninja >/dev/null 2>&1; then
        # Skia runs its own ninja from an ExternalProject; cap it to JOBS too.
        skia_ninja=$(work_temp_file skia-ninja)
        printf '#!/bin/sh\nexec ninja -j %s "$@"\n' "$JOBS" > "$skia_ninja"
        chmod +x "$skia_ninja"
        toolkit_flags+=(-DSKIA_NINJA="$skia_ninja")
    fi
    info "Building the Cutefish Toolkit and Skia with $JOBS job(s)."
    info "This is the long part of a standalone Drop build. It runs at low priority and shows progress below."
    cmake -S "$toolkit_src" -B "$toolkit_build" -G Ninja "${toolkit_flags[@]}" || \
        die "Configuring the Cutefish Toolkit failed."
    run_low_priority cmake --build "$toolkit_build" --parallel "$JOBS" || \
        die "Building the Cutefish Toolkit failed."
    as_root cmake --install "$toolkit_build" || die "Installing the Cutefish Toolkit failed."
    if [[ -n $skia_ninja ]]; then rm -f "$skia_ninja"; fi
    toolkit_present || die "The Cutefish Toolkit was built, but its CMake package config is missing under $toolkit_prefix."
    info "Cutefish Toolkit installed under $toolkit_prefix."
fi

# --- build ------------------------------------------------------------------
build=${CUTEFISH_DROP_BUILD_DIR:-$CUTERFISH_WORKDIR/build/cutefish-drop}
generator=()
command -v ninja >/dev/null 2>&1 && generator=(-G Ninja)
if ! cmake -S "$src" -B "$build" "${generator[@]}" \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
        -DCMAKE_PREFIX_PATH="$toolkit_prefix" \
        -DCARGO_EXECUTABLE="$(command -v cargo)"; then
    die "Drop needs the Cutefish Toolkit (find_package(CutefishToolkit)); install cutefish-toolkit or set CUTEFISH_TOOLKIT_PREFIX to its prefix."
fi
info "Building Drop (C++20 + Skia toolkit + Rust engine) with $JOBS job(s)"
export CARGO_BUILD_JOBS="$JOBS"
run_low_priority cmake --build "$build" -j "$JOBS" || die "The Drop build failed."
[[ -x $build/cutefish-drop ]] || die "The Drop build finished but no binary was found at $build/cutefish-drop."

# --- install ----------------------------------------------------------------
stage=$(work_temp_dir drop)
trap 'rm -rf "$stage"; kill "${CUTERFISH_SUDO_KEEPALIVE_PID:-}" 2>/dev/null || true' EXIT
DESTDIR="$stage" cmake --install "$build" --prefix /usr || die "Could not stage the Drop install."
backup_dir=$(make_backup_dir drop)
backup_path /usr/share/cutefish-drop "$backup_dir"
as_root rm -rf /usr/lib/cutefish-drop
as_root cp -a --remove-destination "$stage/usr/." /usr/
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
