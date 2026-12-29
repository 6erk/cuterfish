#!/usr/bin/env bash
#
# Feature: Cutefish Study (notes, PDF, planner, calculator).
#
# Builds Cutefish Study from source with CMake and Qt 6 and installs it into
# /usr/local. Source lookup, in order:
#   1. $CUTEFISH_STUDY_SRC
#   2. ../cutefish-study next to this library (a source checkout)
#   3. $CUTERFISH_WORKDIR/cutefish-study (cloned from
#      https://github.com/6erk/cutefish-study when missing)
#
# Works on its own:  bash features/cutefish-study/install.sh

set -Eeuo pipefail
FEATURE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
CUTERFISH_ROOT=$(cd "$FEATURE_DIR/../.." && pwd -P)
# shellcheck source=../../lib/common.sh
source "$CUTERFISH_ROOT/lib/common.sh"

(( CUTERFISH_DRY_RUN )) && { info "dry run: would build and install Cutefish Study into /usr/local"; exit 0; }

STUDY_URL=${CUTEFISH_STUDY_URL:-https://github.com/6erk/cutefish-study.git}
INSTALL_DEPS=1
(( CUTERFISH_SKIP_DEPS )) && INSTALL_DEPS=0

# --- packages ---------------------------------------------------------------
need_pkgs=()
command -v cmake >/dev/null 2>&1 || need_pkgs+=(cmake)
command -v ninja >/dev/null 2>&1 || need_pkgs+=(ninja)
command -v c++ >/dev/null 2>&1 || need_pkgs+=(c++)
have_qt6=0
if command -v pkg-config >/dev/null 2>&1 && pkg-config --exists Qt6Widgets 2>/dev/null; then
    have_qt6=1
elif [[ -d /usr/lib/cmake/Qt6Widgets || -d /usr/lib64/cmake/Qt6Widgets || -d /usr/lib/x86_64-linux-gnu/cmake/Qt6Widgets ]]; then
    have_qt6=1
fi
(( have_qt6 )) || need_pkgs+=(qt6)
if (( ${#need_pkgs[@]} > 0 )); then
    if (( INSTALL_DEPS )); then
        info "Installing the Cutefish Study build packages: ${need_pkgs[*]}"
        pkg=$(pkg_manager || true)
        case $pkg in
            pacman) pkg_install base-devel cmake ninja qt6-base qt6-svg ;;
            apt-get) pkg_install cmake ninja-build g++ pkg-config qt6-base-dev libqt6svg6-dev ;;
            dnf) pkg_install cmake ninja-build gcc-c++ pkgconf-pkg-config qt6-qtbase-devel qt6-qtsvg-devel ;;
            zypper) pkg_install cmake ninja gcc-c++ pkg-config qt6-base-devel qt6-svg-devel ;;
            *) warn "Install by hand: cmake ninja a C++ compiler and Qt 6 Widgets." ;;
        esac || die "Could not install the build packages for Cutefish Study."
    else
        warn "Missing build packages (${need_pkgs[*]}) and --skip-deps is set."
    fi
fi
command -v cmake >/dev/null 2>&1 || die "cmake is missing: install cmake and run again (or drop --skip-deps)."
if (( ! have_qt6 )) && ! { command -v pkg-config >/dev/null 2>&1 && pkg-config --exists Qt6Widgets 2>/dev/null; }; then
    # Give the package manager's Qt 6 a second chance after a possible install.
    if command -v pkg-config >/dev/null 2>&1 && pkg-config --exists Qt6Widgets 2>/dev/null; then :; else
        warn "Qt 6 Widgets development files were not found; CMake below reports the exact package name it needs."
    fi
fi

# --- source -----------------------------------------------------------------
src=${CUTEFISH_STUDY_SRC:-}
if [[ -z $src && -f $CUTERFISH_ROOT/../cutefish-study/src/CMakeLists.txt ]]; then
    src=$(cd "$CUTERFISH_ROOT/../cutefish-study" && pwd -P)
fi
if [[ -z $src ]]; then
    src="$CUTERFISH_WORKDIR/cutefish-study"
    if [[ ! -f $src/CMakeLists.txt ]]; then
        command -v git >/dev/null 2>&1 || die "git is missing and no local cutefish-study source was found."
        info "Cloning $STUDY_URL"
        mkdir -p "$CUTERFISH_WORKDIR"
        retry git clone --depth 1 "$STUDY_URL" "$src" || die "Could not clone $STUDY_URL"
    fi
fi
[[ -f $src/CMakeLists.txt ]] || die "No CMakeLists.txt in the Cutefish Study source: $src"

# --- build and install ------------------------------------------------------
JOBS=${CUTERFISH_JOBS:-$(nproc 2>/dev/null || echo 2)}
build_dir="$CUTERFISH_WORKDIR/build/cutefish-study"
mkdir -p "$CUTERFISH_WORKDIR/build"
info "Building Cutefish Study from $src (jobs: $JOBS)"
cmake -S "$src" -B "$build_dir" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr/local || die "CMake configure failed for Cutefish Study."
cmake --build "$build_dir" --parallel "$JOBS" || die "Cutefish Study build failed."
init_root
as_root cmake --install "$build_dir" || die "Installing Cutefish Study failed."
if command -v update-desktop-database >/dev/null 2>&1; then
    as_root update-desktop-database /usr/local/share/applications >/dev/null 2>&1 || true
fi
if [[ -x /usr/local/bin/cuterfish-guard ]]; then
    list=$(mktemp)
    {
        [[ -f $build_dir/install_manifest.txt ]] && cat "$build_dir/install_manifest.txt"
    } | sort -u > "$list"
    as_root xargs -d '\n' -r /usr/local/bin/cuterfish-guard snapshot < "$list" || true
    rm -f "$list"
fi
info "Cutefish Study installed: /usr/local/bin/cutefish-study (menu entry: Cutefish Study)."
