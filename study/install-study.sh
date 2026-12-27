#!/usr/bin/env bash
# Build and install Cutefish Study (the native notes/LaTeX, PDF, planner and
# CASIO fx-991DE CW app) on Arch Linux or CachyOS.
#
# Usage: ./install-study.sh [--build-dir PATH] [--no-deps]

set -Eeuo pipefail

STUDY_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
# shellcheck source-path=SCRIPTDIR
# shellcheck source=../system/lib/common.sh
source "$STUDY_DIR/../system/lib/common.sh"

BUILD_DIR=${XDG_CACHE_HOME:-$HOME/.cache}/cutefish-study-build
INSTALL_DEPS=1
while (( $# > 0 )); do
    case "$1" in
        --build-dir)
            (( $# >= 2 )) || die "--build-dir needs a path."
            BUILD_DIR=$2
            shift
            ;;
        --build-dir=*)
            BUILD_DIR=${1#*=}
            ;;
        --no-deps)
            INSTALL_DEPS=0
            ;;
        -h|--help)
            cat <<EOF
Usage: ${0##*/} [options]

Options:
  --build-dir PATH  Put the CMake build tree in PATH.
                    Default: \${XDG_CACHE_HOME:-\$HOME/.cache}/cutefish-study-build
  --no-deps         Do not install Arch packages first.
  -h, --help        Show this help.

Run as your normal user. The script uses sudo to install packages and files
under /usr. Tectonic downloads its LaTeX bundle on the first formula compile,
so the first math preview needs a network connection.
EOF
            exit 0
            ;;
        *) die "Unknown option: $1 (try --help)." ;;
    esac
    shift
done

init_sudo
command -v pacman >/dev/null 2>&1 || die "pacman is not installed."
[[ -f "$STUDY_DIR/CMakeLists.txt" ]] || die "Missing $STUDY_DIR/CMakeLists.txt."

if (( INSTALL_DEPS )); then
    packages=(
        base-devel cmake ninja pkgconf
        qt6-base qt6-svg
        poppler-qt6 cairo
        qpdf tectonic
    )
    if pacman -Si inter-font >/dev/null 2>&1; then
        packages+=(inter-font)
    fi
    info "Installing study app dependencies: ${packages[*]}"
    as_root pacman -S --needed --noconfirm "${packages[@]}" || die "Could not install study app dependencies."
fi

mkdir -p "$BUILD_DIR"
info "Building Study in $BUILD_DIR"
cmake -S "$STUDY_DIR" -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr \
    -DBUILD_TESTING=OFF
cmake --build "$BUILD_DIR" --parallel "$(nproc)"

info "Installing Study to /usr"
as_root cmake --install "$BUILD_DIR"
if command -v update-desktop-database >/dev/null 2>&1; then
    as_root update-desktop-database /usr/share/applications >/dev/null 2>&1 || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1 && [[ -d /usr/share/icons/hicolor ]]; then
    as_root gtk-update-icon-cache -q /usr/share/icons/hicolor >/dev/null 2>&1 || true
fi

info "Study installed. Start it from the dock (Study) or run: cutefish-study"
info "Data folder: ~/Documents/Cutefish Study (notes, PDFs, study.db, settings.ini)"
