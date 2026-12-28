#!/usr/bin/env bash
#
# Cuterfish: Cutefish 1.0 Wayland with the Cuterfish changes (Cutefish
# compositor, toolkit, settings, core services), the Cuterfish glass theme,
# the Firefox Glass layout for Firefox and the MacShell login screen.
#
# Cuterfish builds Cutefish 1.0 from source, copies the Cuterfish sources over
# the clean clones and installs the result into /usr. It supports Arch Linux,
# CachyOS, Debian/Ubuntu (apt), Fedora (dnf) and openSUSE (zypper).
#
# Run it as your normal user; it calls sudo when needed.
# Help: ./install.sh --help

set -Eeuo pipefail

readonly CUTERFISH_VERSION="1.0.0"
readonly GHOSTTY_VERSION="1.0.1"
readonly ZIG_VERSION="0.17.1"
readonly ZIG_KEY="RWSGOq2NVecA2UPNdBUZykf1CCb147pkmdtYxgb3Ti+JO/wCYvhbAb/U"
readonly GHOSTTY_KEY="RWQlAjJC23149WL2sEpT/l0QKy7hMIFhYdQOFy0Z7z7PbneUgvlsnYcV"
readonly LZFSE_VERSION="1.0"
readonly LZFSE_SHA256="cf85f373f09e9177c0b21dbfbb427efaedc02d035d2aade65eb58a3cbf9ad267"

SCRIPT_NAME=${0##*/}
SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
OVERLAY_DIR="$SCRIPT_DIR/overlay"
SYSTEM_DIR="$SCRIPT_DIR/system"
GREETER_DIR="$SCRIPT_DIR/greeter"
MODE=full
ENABLE_XWAYLAND=1
SETUP_DM=1
BUILD_DESKTOP=1
APPLY_ENHANCEMENTS=1
INSTALL_GREETER=1
KEEP_CUTEFISH_GREETER=0
INSTALL_DEPS=1
ASSUME_YES=0
DRY_RUN=0
JOBS=
WORKDIR="$HOME/cuterfish-build"
REPO_BASE="https://github.com/cutefishos"
LOG=
SUDO_KEEPALIVE_PID=
PKG=
DISTRO_ID=unknown
DISTRO_NAME=unknown
DISTRO_LIKE=
IS_ARCH=0

usage() {
    cat <<EOF
Cuterfish $CUTERFISH_VERSION installer: Cutefish 1.0 Wayland + Cuterfish changes.

Usage: $SCRIPT_NAME [options]

Mode:
  --full                Build the whole desktop and the desktop apps (default).
  --minimal             Core desktop only (no extra apps).
  --skip-desktop        Do not build Cutefish; install only theme / greeter.
  --skip-enhancements   Do not run the theme / GTK / SDDM setup scripts.
  --no-greeter          Do not install the MacShell login screen (greetd).
  --keep-cutefish-greeter
                        Keep Cutefish's own lock screen instead of letting the
                        MacShell greeter replace it (power button, idle lock,
                        lock shortcuts). Without this flag the MacShell greeter
                        is the one and only login and lock screen.
  --no-xwayland         Build the compositor without XWayland.
  --no-dm               Do not install or enable a display manager (SDDM).
  --skip-deps           Do not install packages; use what is already installed.
  --repo-base URL       Git base URL that holds the Cutefish repositories.
                        Default: $REPO_BASE
                        (use your fork, e.g. https://github.com/<you>)

Build:
  -j, --jobs N          Use N parallel compile jobs (default: CPU count, limited by RAM).
  -d, --dir PATH        Build directory (default: ~/cuterfish-build).
  -y, --yes             Do not ask; pass the non-interactive flag to packages.
  --dry-run             Print the plan and exit; change nothing.
  -h, --help            Show this help.

Examples:
  ./install.sh                          # full install from the default repos
  ./install.sh --repo-base https://github.com/you
  ./install.sh --minimal --jobs 4 --yes
  ./install.sh --skip-desktop --skip-deps     # only theme + greeter

Exit codes: 0 ok, 1 error, 2 bad option, 130 stopped by the user.

Cuterfish builds Cutefish from source. A fresh source build compiles Skia and
PDFium, which takes about 10 minutes or more on a fast machine; the installer
uses every usable CPU core in parallel and reuses the build directory on later
runs. Everything it changes outside the build directory is listed in the README
and backed up under ~/.local/share/cutefish-enhancements/backups/.
EOF
}

info() { printf '==> %s\n' "$*"; }
warn() { printf 'warning: %s\n' "$*" >&2; }
die() { printf 'error: %s\n' "$*" >&2; exit 1; }

on_error() {
    local rc=$?
    printf '\nerror: command failed with exit code %s at line %s.\n' "$rc" "$1" >&2
    if [[ -n ${LOG:-} ]]; then
        printf 'See the full log: %s\n' "$LOG" >&2
    fi
    exit "$rc"
}

cleanup() {
    if [[ -n ${SUDO_KEEPALIVE_PID:-} ]]; then
        kill "$SUDO_KEEPALIVE_PID" 2>/dev/null || true
    fi
}

retry() {
    local attempt=1
    until "$@"; do
        if (( attempt >= 3 )); then
            return 1
        fi
        warn "Command failed (attempt $attempt/3). Retrying in 5 seconds: $*"
        sleep 5
        attempt=$(( attempt + 1 ))
    done
}

# ---------------------------------------------------------------------------
# Options
# ---------------------------------------------------------------------------

while (( $# > 0 )); do
    case "$1" in
        --full)               MODE=full ;;
        --minimal)            MODE=minimal ;;
        --skip-desktop)       BUILD_DESKTOP=0 ;;
        --skip-enhancements)  APPLY_ENHANCEMENTS=0 ;;
        --no-greeter)         INSTALL_GREETER=0 ;;
        --keep-cutefish-greeter) KEEP_CUTEFISH_GREETER=1 ;;
        --no-xwayland)        ENABLE_XWAYLAND=0 ;;
        --no-dm)              SETUP_DM=0 ;;
        --skip-deps)          INSTALL_DEPS=0 ;;
        --repo-base)
            (( $# >= 2 )) || die "$1 needs a value."
            REPO_BASE=$2
            shift
            ;;
        --repo-base=*)        REPO_BASE=${1#*=} ;;
        -j|--jobs)
            (( $# >= 2 )) || die "$1 needs a value."
            JOBS=$2
            shift
            ;;
        --jobs=*)             JOBS=${1#*=} ;;
        -d|--dir)
            (( $# >= 2 )) || die "$1 needs a value."
            WORKDIR=$2
            shift
            ;;
        --dir=*)              WORKDIR=${1#*=} ;;
        -y|--yes)             ASSUME_YES=1 ;;
        --dry-run)            DRY_RUN=1 ;;
        -h|--help)            usage; exit 0 ;;
        --)                   shift; break ;;
        -*)                   printf 'error: unknown option: %s (try --help).\n' "$1" >&2; usage >&2; exit 2 ;;
        *)                    printf 'error: unexpected argument: %s (try --help).\n' "$1" >&2; usage >&2; exit 2 ;;
    esac
    shift
done
(( $# == 0 )) || { printf 'error: unexpected argument: %s (try --help).\n' "$1" >&2; exit 2; }
REPO_BASE=${REPO_BASE%/}
if [[ -n $JOBS ]]; then
    [[ $JOBS =~ ^[1-9][0-9]*$ ]] || die "--jobs must be a positive number."
fi

# ---------------------------------------------------------------------------
# Preflight: system, user, package manager
# ---------------------------------------------------------------------------

[[ -r /etc/os-release ]] || die "Cannot read /etc/os-release."
# shellcheck disable=SC1091
. /etc/os-release
DISTRO_ID=${ID:-unknown}
DISTRO_NAME=${PRETTY_NAME:-$DISTRO_ID}
DISTRO_LIKE=${ID_LIKE:-}
if [[ $DISTRO_ID == arch || $DISTRO_ID == cachyos || " $DISTRO_LIKE " == *" arch "* ]]; then
    IS_ARCH=1
fi

[[ $(uname -m) == x86_64 ]] || die "Cuterfish supports x86_64 only."

# Root is allowed only for automated container tests. Normal use must be a
# regular user so the source tree is not owned by root.
if (( EUID == 0 )); then
    [[ ${CUTEFISH_ALLOW_ROOT:-0} == 1 ]] || \
        die "Do not run this script as root. Run it as your normal user; it calls sudo when needed."
    as_root() { "$@"; }
else
    if (( DRY_RUN )); then
        as_root() { "$@"; }   # a dry run needs no root rights
    else
        command -v sudo >/dev/null 2>&1 || die "sudo is not installed."
        # A user with NOPASSWD sudo needs no password prompt (and has no
        # terminal in remote or automated runs).
        if ! sudo -n true 2>/dev/null; then
            sudo -v || die "sudo authentication failed."
        fi
        ( while kill -0 "$$" 2>/dev/null; do sleep 50; sudo -n true 2>/dev/null || exit 0; done ) &
        SUDO_KEEPALIVE_PID=$!
        as_root() { sudo "$@"; }
    fi
fi
trap cleanup EXIT
trap 'on_error "$LINENO"' ERR

for candidate in pacman apt-get dnf zypper; do
    if command -v "$candidate" >/dev/null 2>&1; then
        PKG=$candidate
        break
    fi
done
[[ -n $PKG ]] || die "No supported package manager found (pacman, apt-get, dnf or zypper)."
command -v systemctl >/dev/null 2>&1 || die "systemctl is not installed. Cutefish needs systemd."
command -v git >/dev/null 2>&1 || (( INSTALL_DEPS )) || die "git is not installed (omit --skip-deps to install it)."

case "$WORKDIR" in
    /*) ;;
    *) WORKDIR="$PWD/$WORKDIR" ;;
esac
[[ -n $WORKDIR && $WORKDIR != / ]] || die "Refusing to use '$WORKDIR' as the work directory."

if (( BUILD_DESKTOP )); then
    for dir in cutefish-compositor cutefish-toolkit cutefish-settings cutefish-core; do
        [[ -d $OVERLAY_DIR/$dir ]] || die "Missing overlay directory: $OVERLAY_DIR/$dir"
    done
fi
if (( APPLY_ENHANCEMENTS )); then
    [[ -d $SYSTEM_DIR ]] || die "Missing system directory: $SYSTEM_DIR"
    [[ -x $SYSTEM_DIR/60-apply-theme.sh ]] || die "Missing $SYSTEM_DIR/60-apply-theme.sh"
fi
if (( INSTALL_GREETER && ! KEEP_CUTEFISH_GREETER )); then
    for file in macshell-greeter macshell-greeter-sync run-greeter.sh shell.qml LockScreen.qml I18n.js; do
        [[ -f $GREETER_DIR/$file ]] || die "Missing greeter file: $GREETER_DIR/$file"
    done
fi

if (( DRY_RUN )); then
    info "Cuterfish $CUTERFISH_VERSION dry run: no changes were made."
    info "System: $DISTRO_NAME (package manager: $PKG)"
    info "Mode: $MODE | desktop: $BUILD_DESKTOP | theme: $APPLY_ENHANCEMENTS | greeter: $INSTALL_GREETER"
    info "Dependencies: $([[ $INSTALL_DEPS == 1 ]] && echo "install with $PKG" || echo "skipped (--skip-deps)")"
    info "Repositories: $REPO_BASE/<repo>.git"
    info "Work directory: $WORKDIR"
    info "Build jobs: ${JOBS:-auto}"
    exit 0
fi

mkdir -p "$WORKDIR" || die "Cannot create the work directory: $WORKDIR"
WORKDIR=$(cd "$WORKDIR" && pwd -P)
[[ $WORKDIR != / ]] || die "Refusing to use / as the work directory."

LOG="$WORKDIR/install.log"
exec > >(tee "$LOG") 2>&1
info "Cuterfish $CUTERFISH_VERSION installer on $DISTRO_NAME ($PKG)"
info "Mode: $MODE | work directory: $WORKDIR"

if (( ! INSTALL_DEPS )); then
    info "Skipping package installation (--skip-deps)."
fi

# ---------------------------------------------------------------------------
# Packages (one list per package manager)
# ---------------------------------------------------------------------------

ARCH_BUILD_PKGS=(
    base-devel git cmake ninja clang pkgconf python gettext curl minisign
    wayland wayland-protocols libglvnd libxkbcommon systemd-libs systemd mesa
    fontconfig freetype2 harfbuzz icu libpng libjpeg-turbo expat
    libwebp libtiff libheif libjxl lcms2 openjpeg2 highway abseil-cpp
    pipewire libdrm libva ffmpeg libinput seatd pam
    libarchive fuse3 libmtp smbclient libssh libzip
    libxcursor libxcrypt pcre2 gtk-update-icon-cache
)
ARCH_RUNTIME_PKGS=(
    seatd accountsservice polkit gsettings-desktop-schemas dconf glib2
    xdg-user-dirs xdg-utils jq
    networkmanager bluez bluez-utils upower power-profiles-daemon udisks2
    fuse3 pipewire pipewire-pulse wireplumber gnome-keyring
    xdg-desktop-portal xdg-desktop-portal-gtk
    adwaita-icon-theme desktop-file-utils hicolor-icon-theme shared-mime-info
    gvfs gvfs-smb
    e2fsprogs exfatprogs dosfstools ntfs-3g btrfs-progs xfsprogs
)
APT_BUILD_PKGS=(
    build-essential git cmake ninja-build clang pkg-config python3 gettext curl minisign
    libwayland-dev wayland-protocols libglvnd-dev libxkbcommon-dev libsystemd-dev
    libgl1-mesa-dev libegl-dev libgles-dev libgbm-dev mesa-common-dev
    libfontconfig-dev libfreetype-dev libharfbuzz-dev libicu-dev libpng-dev libjpeg-dev libexpat1-dev
    libwebp-dev libtiff-dev libheif-dev libjxl-dev liblcms2-dev libopenjp2-7-dev libhwy-dev libabsl-dev
    libpipewire-0.3-dev libdrm-dev libva-dev libavcodec-dev libavformat-dev libavutil-dev libswscale-dev
    libinput-dev libseat-dev libpam0g-dev
    libarchive-dev libfuse3-dev libmtp-dev libsmbclient-dev libssh-dev libzip-dev libcurl4-openssl-dev
    libxcursor-dev libcrypt-dev libpcre2-dev gtk-update-icon-cache
)
APT_RUNTIME_PKGS=(
    seatd accountsservice polkitd gsettings-desktop-schemas dconf-cli libglib2.0-bin
    xdg-user-dirs xdg-utils jq
    network-manager bluez upower power-profiles-daemon udisks2
    fuse3 pipewire pipewire-pulse wireplumber gnome-keyring
    xdg-desktop-portal xdg-desktop-portal-gtk
    adwaita-icon-theme desktop-file-utils hicolor-icon-theme shared-mime-info
    gvfs gvfs-backends
    e2fsprogs exfatprogs dosfstools ntfs-3g btrfs-progs xfsprogs
)
DNF_BUILD_PKGS=(
    gcc-c++ git cmake ninja-build clang pkgconf-pkg-config python3 gettext curl minisign
    wayland-devel wayland-protocols-devel libglvnd-devel libxkbcommon-devel systemd-devel
    mesa-libGL-devel mesa-libEGL-devel mesa-libGLES-devel mesa-libgbm-devel
    fontconfig-devel freetype-devel harfbuzz-devel libicu-devel libpng-devel libjpeg-turbo-devel expat-devel
    libwebp-devel libtiff-devel libheif-devel libjxl-devel lcms2-devel openjpeg2-devel highway-devel abseil-cpp-devel
    pipewire-devel libdrm-devel libva-devel ffmpeg-free-devel libinput-devel libseat-devel pam-devel
    libarchive-devel fuse3-devel libmtp-devel libsmbclient-devel libssh-devel libzip-devel libcurl-devel
    libXcursor-devel libxcrypt-devel pcre2-devel gtk-update-icon-cache
)
DNF_RUNTIME_PKGS=(
    seatd accountsservice polkit gsettings-desktop-schemas dconf glib2
    xdg-user-dirs xdg-utils jq
    NetworkManager bluez upower power-profiles-daemon udisks2
    fuse3 pipewire pipewire-pulseaudio wireplumber gnome-keyring
    xdg-desktop-portal xdg-desktop-portal-gtk
    adwaita-icon-theme desktop-file-utils hicolor-icon-theme shared-mime-info
    gvfs gvfs-smb
    e2fsprogs exfatprogs dosfstools ntfs-3g btrfs-progs xfsprogs
)
ZYPPER_BUILD_PKGS=(
    gcc-c++ git cmake ninja clang pkg-config python3 gettext-tools curl minisign
    wayland-devel wayland-protocols-devel libglvnd-devel libxkbcommon-devel systemd-devel
    Mesa-libGL-devel Mesa-libEGL-devel Mesa-libGLESv2-devel Mesa-libGLESv3-devel libgbm-devel
    fontconfig-devel freetype2-devel harfbuzz-devel libicu-devel libpng16-devel libjpeg8-devel libexpat-devel
    libwebp-devel libtiff-devel libheif-devel libjxl-devel liblcms2-devel openjpeg2-devel highway-devel abseil-cpp-devel
    pipewire-devel libdrm-devel libva-devel libinput-devel seatd-devel pam-devel
    libarchive-devel fuse3-devel libmtp-devel samba-devel libssh-devel libzip-devel libcurl-devel
    libXcursor-devel libxcrypt-devel pcre2-devel gtk2-tools
    'pkgconfig(libavcodec)' 'pkgconfig(libavformat)' 'pkgconfig(libavutil)' 'pkgconfig(libswscale)' 'pkgconfig(libswresample)'
)
ZYPPER_RUNTIME_PKGS=(
    seatd accountsservice polkit gsettings-desktop-schemas dconf glib2-tools
    xdg-user-dirs xdg-utils jq
    NetworkManager bluez upower power-profiles-daemon udisks2
    fuse3 pipewire pipewire-pulseaudio wireplumber gnome-keyring
    xdg-desktop-portal xdg-desktop-portal-gtk
    adwaita-icon-theme desktop-file-utils hicolor-icon-theme shared-mime-info
    gvfs gvfs-backends
    e2fsprogs exfatprogs dosfstools ntfs-3g btrfs-progs xfsprogs
)

if (( BUILD_DESKTOP )); then
    if [[ $MODE == full ]]; then
        case $PKG in
            pacman) ARCH_BUILD_PKGS+=(qt6-base qt6-declarative qt6-tools librsvg mpv libical) ;;
            # Qt private headers are a separate package on Debian/Ubuntu (Qt6::GuiPrivate).
            apt-get) APT_BUILD_PKGS+=(qt6-base-dev qt6-base-private-dev qt6-declarative-dev qt6-declarative-private-dev qt6-tools-dev qml6-module-qtquick-controls qml6-module-qtquick-templates qml6-module-qtquick-dialogs qml6-module-qtquick-layouts qml6-module-qtquick-window qml6-module-qtquick-shapes librsvg2-dev libmpv-dev libical-dev) ;;
            dnf) DNF_BUILD_PKGS+=(qt6-qtbase-devel qt6-qtbase-private-devel qt6-qtdeclarative-devel qt6-qttools-devel librsvg2-devel mpv-libs-devel libical-devel) ;;
            zypper) ZYPPER_BUILD_PKGS+=(qt6-base-devel qt6-base-private-devel qt6-declarative-devel qt6-declarative-private-devel qt6-tools-devel librsvg-devel mpv-devel libical-devel) ;;
        esac
    fi
    if (( ENABLE_XWAYLAND )); then
        case $PKG in
            pacman) ARCH_BUILD_PKGS+=(libxcb); ARCH_RUNTIME_PKGS+=(xorg-xwayland) ;;
            apt-get) APT_BUILD_PKGS+=(libxcb1-dev libxcb-composite0-dev libxcb-shape0-dev libxcb-sync-dev libxcb-xfixes0-dev); APT_RUNTIME_PKGS+=(xwayland) ;;
            dnf) DNF_BUILD_PKGS+=(libxcb-devel); DNF_RUNTIME_PKGS+=(xorg-x11-server-Xwayland) ;;
            zypper) ZYPPER_BUILD_PKGS+=(libxcb-devel); ZYPPER_RUNTIME_PKGS+=(xwayland) ;;
        esac
    fi
fi
install_deps() {
    local -a pkgs
    case $PKG in
        pacman)
            pkgs=("${ARCH_BUILD_PKGS[@]}" "${ARCH_RUNTIME_PKGS[@]}")
            info "Installing packages with pacman (a full system upgrade is included)."
            as_root pacman -Syu --needed --noconfirm "${pkgs[@]}"
            ;;
        apt-get)
            pkgs=("${APT_BUILD_PKGS[@]}" "${APT_RUNTIME_PKGS[@]}")
            info "Installing packages with apt-get."
            as_root env DEBIAN_FRONTEND=noninteractive apt-get update
            # Package names differ a little between Debian and Ubuntu; install one
            # by one if the whole set cannot be resolved.
            if ! as_root env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends "${pkgs[@]}"; then
                warn "Installing the whole package set failed; trying each package alone."
                for pkg in "${pkgs[@]}"; do
                    as_root env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends "$pkg" || \
                        warn "Package not available on this system: $pkg"
                done
            fi
            ;;
        dnf)
            pkgs=("${DNF_BUILD_PKGS[@]}" "${DNF_RUNTIME_PKGS[@]}")
            info "Installing packages with dnf."
            as_root dnf install -y "${pkgs[@]}"
            ;;
        zypper)
            pkgs=("${ZYPPER_BUILD_PKGS[@]}" "${ZYPPER_RUNTIME_PKGS[@]}")
            info "Installing packages with zypper."
            as_root zypper --non-interactive install --no-recommends "${pkgs[@]}"
            ;;
    esac
}

if (( INSTALL_DEPS )); then
    if [[ $IS_ARCH == 1 ]]; then
        old_pkgs=$(pacman -Qq 'cutefish-*' fishui libcutefish 2>/dev/null || true)
        if [[ -n $old_pkgs ]]; then
            while IFS= read -r pkg; do
                [[ -n $pkg ]] && printf '  %s\n' "$pkg" >&2
            done <<< "$old_pkgs"
            die "Old AUR Cutefish packages are installed (listed above). They conflict with Cutefish 1.0. Remove them first: sudo pacman -Rns <packages>"
        fi
        if pacman -Qq pulseaudio >/dev/null 2>&1 && ! pacman -Qq pipewire-pulse >/dev/null 2>&1; then
            die "pulseaudio conflicts with pipewire-pulse, which Cutefish needs. Replace it first: sudo pacman -Syu pipewire-pulse"
        fi
        if pacman -Qq pipewire-media-session >/dev/null 2>&1 && ! pacman -Qq wireplumber >/dev/null 2>&1; then
            die "pipewire-media-session conflicts with wireplumber, which Cutefish needs. Replace it first: sudo pacman -Syu wireplumber"
        fi
    fi
    info "Package set: $DISTRO_NAME, mode $MODE"
    install_deps || die "Package installation failed. Install the build dependencies yourself and rerun with --skip-deps."
fi

if (( BUILD_DESKTOP )); then
    for cmd in git cmake ninja clang pkg-config python3 curl minisign gettext msgfmt; do
        command -v "$cmd" >/dev/null 2>&1 || die "Required build command is missing: $cmd (rerun without --skip-deps or install it yourself)."
    done
    for module in 'wayland-client >= 1.23' 'wayland-protocols >= 1.39' 'libpipewire-0.3 >= 0.3.65' 'egl' 'glesv2' 'xkbcommon' 'libsystemd' 'gbm' 'libdrm' 'libinput' 'xcb'; do
        if [[ $module == xcb ]] && (( ! ENABLE_XWAYLAND )); then
            continue
        fi
        pkg-config --exists "$module" || die "Missing pkg-config module: $module"
    done
    info "All required build packages and pkg-config modules are present."
fi

# ---------------------------------------------------------------------------
# Disk space and jobs
# ---------------------------------------------------------------------------

free_kib=$(df -Pk "$WORKDIR" | awk 'NR == 2 { print $4 }')
if (( BUILD_DESKTOP )); then
    if [[ $MODE == full ]]; then min_free_kib=$(( 10 * 1024 * 1024 )); else min_free_kib=$(( 5 * 1024 * 1024 )); fi
    if (( free_kib < min_free_kib )); then
        die "Not enough free disk space in $WORKDIR: $(( free_kib / 1024 )) MiB available, $(( min_free_kib / 1024 )) MiB needed."
    elif (( free_kib < 15 * 1024 * 1024 )); then
        warn "Only $(( free_kib / 1024 )) MiB free in $WORKDIR. 15 GiB or more is recommended."
    fi
fi

if [[ -z $JOBS ]]; then
    cpus=$(nproc)
    mem_gib=$(awk '/^MemTotal:/ { print int($2 / 1048576) }' /proc/meminfo)
    # Each compile job needs about 0.7-1 GiB at peak (Skia, PDFium): allow
    # three jobs per 4 GiB so 8 GiB machines use 6 jobs, not 4.
    mem_jobs=$(( (mem_gib * 3) / 4 ))
    (( mem_jobs < 1 )) && mem_jobs=1
    JOBS=$cpus
    (( mem_jobs < JOBS )) && JOBS=$mem_jobs
    (( JOBS < 1 )) && JOBS=1
fi
info "Using $JOBS parallel compile job(s)."

# ---------------------------------------------------------------------------
# Cutefish desktop: clone, overlay, build
# ---------------------------------------------------------------------------

BASE_REPOS=(
    cutefish-toolkit cutefish-framework icons cutefish-core filemanager
    terminal xdg-desktop-portal-cutefish settings cutefish-compositor wallpapers
)
OPTIONAL_REPOS=(
    qt-plugins system-monitor text-editor video-player calendar calculator
    clock disk-utility preview
)
MINIMAL_ORDER=(
    cutefish-toolkit cutefish-framework icons cutefish-core filemanager terminal
    xdg-desktop-portal-cutefish settings cutefish-compositor wallpapers
)
FULL_ORDER=(
    cutefish-toolkit cutefish-framework qt-plugins icons cutefish-core filemanager
    terminal xdg-desktop-portal-cutefish settings system-monitor text-editor
    video-player calendar calculator clock disk-utility preview
    cutefish-compositor wallpapers
)
CLONE_REPOS=("${BASE_REPOS[@]}")
if [[ $MODE == full ]]; then
    CLONE_REPOS+=("${OPTIONAL_REPOS[@]}")
    BUILD_ORDER=("${FULL_ORDER[@]}")
else
    BUILD_ORDER=("${MINIMAL_ORDER[@]}")
fi

clone_or_update_repo() {
    local repo=$1
    local url="$REPO_BASE/$repo.git"
    local dest="$WORKDIR/$repo"

    if [[ -d "$dest/.git" ]]; then
        if ! git -C "$dest" diff --quiet || ! git -C "$dest" diff --cached --quiet; then
            # A rerun after an interrupted install: the overlay (or a failed
            # build step) left changes in the clone. Reset it; the overlay is
            # applied again right after. Downloaded sources (third_party) stay.
            info "Resetting $repo to the upstream state"
            git -C "$dest" reset --quiet --hard HEAD || die "Cannot reset $dest."
            git -C "$dest" clean -fdq -e third_party || die "Cannot clean $dest."
        fi
        info "Updating $repo"
        git -C "$dest" remote set-url origin "$url"
        retry git -C "$dest" fetch --depth 1 origin main
        if ! git -C "$dest" merge --ff-only FETCH_HEAD >/dev/null 2>&1; then
            # A --depth 1 clone shares no history with a newer upstream commit,
            # so a fast-forward is impossible: switch the shallow clone to it.
            info "Upstream moved; switching $repo to the latest commit"
            git -C "$dest" reset --quiet --hard FETCH_HEAD || \
                die "Cannot update $repo in $dest. Move it away, then rerun."
        fi
    elif [[ -e "$dest" ]]; then
        die "$dest exists but is not a git clone of $repo. Move it away, then rerun."
    else
        info "Cloning $repo"
        retry git clone --quiet --depth 1 --branch main "$url" "$dest"
    fi
}

apply_overlay() {
    local repo=$1
    local src="$OVERLAY_DIR/$repo"
    [[ -d "$src" ]] || return 0
    local dest="$WORKDIR/$repo"
    # Upstream calls the settings repository "settings"; the overlay directory is cutefish-settings.
    [[ $repo == cutefish-settings ]] && dest="$WORKDIR/settings"
    info "Applying the Cuterfish sources to $repo"
    # Copy only new or changed files and refresh their timestamps, so a second
    # run does not rebuild objects whose sources did not change.
    local rel
    while IFS= read -r -d '' rel; do
        rel=${rel#./}
        if [[ ! -f "$dest/$rel" ]] || ! cmp -s "$src/$rel" "$dest/$rel"; then
            mkdir -p "$(dirname "$dest/$rel")"
            cp -p "$src/$rel" "$dest/$rel"
            touch "$dest/$rel"
        fi
    done < <(cd "$src" && find . -type f -print0)
}

download_signed() {
    local file=$1 url=$2 key=$3 attempt

    for attempt in 1 2; do
        if [[ ! -f "$file" ]]; then
            info "Downloading $file"
            retry curl -fL --retry 3 --retry-delay 3 --connect-timeout 20 -o "$file.part" "$url"
            mv -f "$file.part" "$file"
        fi
        if [[ ! -f "$file.minisig" ]]; then
            retry curl -fL --retry 3 --retry-delay 3 --connect-timeout 20 -o "$file.minisig.part" "$url.minisig"
            mv -f "$file.minisig.part" "$file.minisig"
        fi
        if minisign -Vm "$file" -P "$key" >/dev/null 2>&1; then
            return 0
        fi
        warn "Signature check failed for $file. Downloading it again."
        rm -f "$file" "$file.minisig"
    done
    die "Could not download a valid copy of $file"
}

install_ghostty_vt() {
    local dir="$WORKDIR/ghostty-vt"
    local zigdir="zig-x86_64-linux-$ZIG_VERSION"
    local base="https://release.files.ghostty.org/libghostty-vt/$GHOSTTY_VERSION"
    local stage installed

    installed=$(pkg-config --modversion cutefish-ghostty-vt 2>/dev/null || true)
    if [[ $installed == "$GHOSTTY_VERSION" && \
          -f /usr/lib/cutefish-ghostty-vt/libghostty-vt.a && \
          -d /usr/include/cutefish-ghostty-vt ]]; then
        info "libghostty-vt $GHOSTTY_VERSION is already installed; skipping its build."
        return 0
    fi

    info "Building libghostty-vt $GHOSTTY_VERSION (static library for Terminal)"
    mkdir -p "$dir"
    cd "$dir"

    download_signed "$zigdir.tar.xz" "https://ziglang.org/download/$ZIG_VERSION/$zigdir.tar.xz" "$ZIG_KEY"
    download_signed "libghostty-vt-$GHOSTTY_VERSION.tar.gz" "$base/libghostty-vt-$GHOSTTY_VERSION.tar.gz" "$GHOSTTY_KEY"
    download_signed "libghostty-vt-$GHOSTTY_VERSION-deps.tar.gz" "$base/libghostty-vt-$GHOSTTY_VERSION-deps.tar.gz" "$GHOSTTY_KEY"

    if [[ ! -x "$zigdir/zig" ]]; then
        rm -rf "$zigdir"
        tar --no-same-owner -xJf "$zigdir.tar.xz"
    fi
    [[ -x "$zigdir/zig" ]] || die "Zig did not extract correctly in $dir."

    tar --no-same-owner -xzf "libghostty-vt-$GHOSTTY_VERSION.tar.gz"
    tar --no-same-owner -xzf "libghostty-vt-$GHOSTTY_VERSION-deps.tar.gz"
    rm -rf stage
    info "Compiling libghostty-vt (this can take several minutes)."

    (
        cd "libghostty-vt-$GHOSTTY_VERSION"
        DESTDIR="$dir/stage" "../$zigdir/zig" build --prefix /usr \
            --prefix-lib-dir lib/cutefish-ghostty-vt \
            --prefix-include-dir include/cutefish-ghostty-vt \
            --system "../libghostty-vt-$GHOSTTY_VERSION-deps" \
            -Doptimize=ReleaseFast
    )

    stage="$dir/stage/usr"
    [[ -f "$stage/lib/cutefish-ghostty-vt/libghostty-vt.a" ]] || \
        die "libghostty-vt build did not produce libghostty-vt.a."
    [[ -d "$stage/include/cutefish-ghostty-vt" ]] || \
        die "libghostty-vt build did not install its headers."

    as_root install -Dm644 "$stage/lib/cutefish-ghostty-vt/libghostty-vt.a" \
        /usr/lib/cutefish-ghostty-vt/libghostty-vt.a
    as_root rm -rf /usr/include/cutefish-ghostty-vt
    as_root install -d /usr/include/cutefish-ghostty-vt
    as_root cp -a "$stage/include/cutefish-ghostty-vt/." /usr/include/cutefish-ghostty-vt/

    cat > "$dir/cutefish-ghostty-vt.pc" <<EOF
libdir=/usr/lib/cutefish-ghostty-vt
includedir=/usr/include/cutefish-ghostty-vt

Name: cutefish-ghostty-vt
Description: libghostty-vt, static, for building Cutefish
Version: $GHOSTTY_VERSION
Cflags: -I\${includedir} -DGHOSTTY_STATIC
Libs: -L\${libdir} -lghostty-vt -lm
EOF
    as_root install -Dm644 "$dir/cutefish-ghostty-vt.pc" /usr/share/pkgconfig/cutefish-ghostty-vt.pc

    installed=$(pkg-config --modversion cutefish-ghostty-vt 2>/dev/null || true)
    [[ $installed == "$GHOSTTY_VERSION" ]] || \
        die "pkg-config found cutefish-ghostty-vt '$installed' after install; expected $GHOSTTY_VERSION."
    info "libghostty-vt $GHOSTTY_VERSION installed."
}

install_lzfse() {
    local dir="$WORKDIR/lzfse"
    local tarball="lzfse-$LZFSE_VERSION.tar.gz"
    local source="lzfse-lzfse-$LZFSE_VERSION"

    if [[ -f /usr/include/lzfse.h ]] && \
       { [[ -f /usr/lib/liblzfse.a ]] || [[ -f /usr/lib/liblzfse.so ]]; }; then
        info "LZFSE is already installed; skipping its build."
        return 0
    fi

    info "Building LZFSE $LZFSE_VERSION (needed by File Manager)"
    mkdir -p "$dir"
    cd "$dir"
    if [[ ! -f "$tarball" ]]; then
        retry curl -fL --retry 3 --retry-delay 3 --connect-timeout 20 -o "$tarball.part" \
            "https://github.com/lzfse/lzfse/archive/lzfse-$LZFSE_VERSION.tar.gz"
        mv -f "$tarball.part" "$tarball"
    fi
    printf '%s  %s\n' "$LZFSE_SHA256" "$tarball" | sha256sum -c - >/dev/null || {
        rm -f "$tarball"
        die "Checksum mismatch for $tarball. Run the script again to download it."
    }

    rm -rf "$source"
    tar --no-same-owner -xzf "$tarball"
    make -C "$source"
    [[ -f "$source/build/bin/liblzfse.a" && -f "$source/build/bin/lzfse" ]] || \
        die "LZFSE build did not produce liblzfse.a."

    as_root install -Dm755 "$source/build/bin/lzfse" /usr/bin/lzfse
    as_root install -Dm644 "$source/src/lzfse.h" /usr/include/lzfse.h
    as_root install -Dm644 "$source/build/bin/liblzfse.a" /usr/lib/liblzfse.a
    as_root install -Dm644 "$source/LICENSE" /usr/share/licenses/lzfse/LICENSE
    info "LZFSE $LZFSE_VERSION installed."
}

build_project() {
    local repo=$1
    local parallel=$2
    shift 2
    local src="$WORKDIR/$repo"
    local bld="$WORKDIR/build/$repo"

    [[ -f "$src/CMakeLists.txt" ]] || die "Missing source file: $src/CMakeLists.txt"
    info "Building $repo with $parallel job(s)"
    local flags=(-DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF)
    # A fast linker (mold, lld) cuts the long final link of the Qt and Skia
    # binaries; both are optional and only used when installed.
    if command -v mold >/dev/null 2>&1; then
        flags+=(-DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=mold -DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=mold)
    elif command -v ld.lld >/dev/null 2>&1; then
        flags+=(-DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld -DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=lld)
    fi
    # ccache makes a second install (or a rebuild after an update of the
    # sources) skip every object file that did not change.
    if command -v ccache >/dev/null 2>&1; then
        flags+=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
    fi
    cmake -S "$src" -B "$bld" -G Ninja "${flags[@]}" "$@"
    cmake --build "$bld" --parallel "$parallel"
    as_root cmake --install "$bld"
}

if (( BUILD_DESKTOP )); then
    # Clone and update the repositories at the same time; each one is a
    # network-bound shallow fetch, so doing them one after another only waits.
    info "Fetching the Cutefish repositories in parallel"
    clone_pids=()
    clone_failed=0
    for repo in "${CLONE_REPOS[@]}"; do
        clone_or_update_repo "$repo" > "$WORKDIR/clone-$repo.log" 2>&1 &
        clone_pids+=("$!")
    done
    for pid in "${clone_pids[@]}"; do
        wait "$pid" || clone_failed=1
    done
    if (( clone_failed )); then
        for repo in "${CLONE_REPOS[@]}"; do
            [[ -s $WORKDIR/clone-$repo.log ]] && tail -n 3 "$WORKDIR/clone-$repo.log"
        done
        die "Cloning or updating a Cutefish repository failed. See $WORKDIR/clone-*.log"
    fi
    for repo in cutefish-toolkit cutefish-settings cutefish-compositor cutefish-core; do
        apply_overlay "$repo"
    done

    # Skia and PDFium are independent downloads: fetch both at once.
    info "Fetching pinned Skia and PDFium sources in parallel"
    retry bash "$WORKDIR/cutefish-toolkit/scripts/fetch-skia.sh" > "$WORKDIR/fetch-skia.log" 2>&1 &
    fetch_skia_pid=$!
    retry bash "$WORKDIR/cutefish-framework/scripts/fetch-pdfium.sh" > "$WORKDIR/fetch-pdfium.log" 2>&1 &
    fetch_pdfium_pid=$!
    fetch_failed=0
    wait "$fetch_skia_pid" || { fetch_failed=1; tail -n 10 "$WORKDIR/fetch-skia.log"; }
    wait "$fetch_pdfium_pid" || { fetch_failed=1; tail -n 10 "$WORKDIR/fetch-pdfium.log"; }
    (( fetch_failed )) && die "Fetching Skia or PDFium failed. See $WORKDIR/fetch-*.log"

    # libghostty-vt and LZFSE do not depend on each other or on Cutefish.
    install_ghostty_vt > "$WORKDIR/ghostty-vt-build.log" 2>&1 &
    ghostty_pid=$!
    install_lzfse > "$WORKDIR/lzfse-build.log" 2>&1 &
    lzfse_pid=$!
    helper_failed=0
    wait "$ghostty_pid" || { helper_failed=1; tail -n 10 "$WORKDIR/ghostty-vt-build.log"; }
    wait "$lzfse_pid" || { helper_failed=1; tail -n 10 "$WORKDIR/lzfse-build.log"; }
    (( helper_failed )) && die "Building libghostty-vt or LZFSE failed. See the logs in $WORKDIR."

    # Build the repositories in dependency levels. Everything inside a level
    # only needs the levels before it, so the projects compile at the same
    # time and share the JOBS compile jobs instead of waiting in a long chain.
    # Level 0: toolkit (Skia), icon theme, wallpapers. Level 1: framework
    # (PDFium). Level 2: core, apps, settings and the compositor. The optional
    # apps stay in archive order.
    level2=()
    for repo in "${BUILD_ORDER[@]}"; do
        case $repo in
            cutefish-toolkit|icons|wallpapers|cutefish-framework) ;;
            *) level2+=("$repo") ;;
        esac
    done
    build_level() {
        local -a repos=("$@")
        local count=${#repos[@]}
        local per=$(( JOBS / count ))
        (( per < 1 )) && per=1
        local -a pids=()
        local failed=0 repo pid extra_args
        for repo in "${repos[@]}"; do
            # At most JOBS projects compile at the same time, each with one job:
            # a 4 GiB machine with JOBS=3 never starts twelve compilers at once.
            while (( ${#pids[@]} >= JOBS )); do
                wait "${pids[0]}" || failed=1
                pids=("${pids[@]:1}")
            done
            extra_args=()
            if [[ $repo == cutefish-compositor ]]; then
                if (( ENABLE_XWAYLAND )); then
                    extra_args+=(-DCUTEFISH_ENABLE_XWAYLAND=ON)
                else
                    extra_args+=(-DCUTEFISH_ENABLE_XWAYLAND=OFF)
                fi
                # The MacShell greeter replaces Cutefish's own lock screen unless
                # the user asked to keep the Cutefish greeter (or no greeter).
                if (( INSTALL_GREETER && ! KEEP_CUTEFISH_GREETER )); then
                    extra_args+=(-DCUTEFISH_MACSHELL_GREETER=ON)
                else
                    extra_args+=(-DCUTEFISH_MACSHELL_GREETER=OFF)
                fi
            fi
            if [[ $repo == qt-plugins ]]; then
                qtpaths=$(command -v qtpaths6 || true)
                if [[ -z $qtpaths && -x /usr/lib/qt6/bin/qtpaths6 ]]; then
                    qtpaths=/usr/lib/qt6/bin/qtpaths6
                fi
                [[ -n $qtpaths ]] || die "qtpaths6 was not found. Install Qt 6 (qt6-base / qt6-qtbase-devel)."
                extra_args+=(-DQT_PATHS_EXECUTABLE="$qtpaths")
            fi
            (
                build_project "$repo" "$per" "${extra_args[@]}"
            ) > "$WORKDIR/build-$repo.log" 2>&1 &
            pids+=("$!")
        done
        for pid in "${pids[@]}"; do
            wait "$pid" || failed=1
        done
        if (( failed )); then
            for repo in "${repos[@]}"; do
                [[ -s $WORKDIR/build-$repo.log ]] && { info "Last lines of $repo:"; tail -n 12 "$WORKDIR/build-$repo.log"; }
            done
            die "A build in this step failed. The full output of each project is in $WORKDIR/build-<repo>.log."
        fi
    }
    info "Building in parallel: toolkit, icons, wallpapers (level 0)"
    build_level cutefish-toolkit icons wallpapers
    info "Building in parallel: framework (level 1)"
    build_level cutefish-framework
    info "Building in parallel: core, settings, apps and compositor (level 2)"
    build_level "${level2[@]}"

    for file in \
        /usr/bin/cutefish-compositor \
        /usr/bin/cutefish-session \
        /usr/bin/cutefish-wayland-session \
        /usr/bin/cutefish-filemanager \
        /usr/share/wayland-sessions/cutefish-wayland.desktop; do
        [[ -e $file ]] || die "Install finished, but this file is missing: $file"
    done
    missing_libs=$(ldd /usr/bin/cutefish-compositor 2>/dev/null | awk '/not found/ {print $1}' | sort -u || true)
    if [[ -n $missing_libs ]]; then
        warn "The Cutefish compositor is missing shared libraries:"
        while IFS= read -r lib; do
            [[ -n $lib ]] && warn "  $lib"
        done <<< "$missing_libs"
        warn "Install the packages that provide them (libseat.so.1 comes from seatd), then log in again."
    fi
    info "Core session files are installed."
fi

# ---------------------------------------------------------------------------
# MacShell login screen (greetd + sway + quickshell)
# ---------------------------------------------------------------------------

install_greeter() {
    # quickshell runs on Wayland and loads QtMultimedia + QtQuick.Effects QML modules.
    # Debian and Ubuntu split them into their own packages; without them the login
    # screen exits at once ("Could not find the Qt platform plugin wayland",
    # "module QtMultimedia is not installed").
    local need_pkgs=0
    { command -v qs >/dev/null 2>&1 && command -v sway >/dev/null 2>&1; } || need_pkgs=1
    if ! find /usr/lib /usr/lib64 -maxdepth 7 -name 'libqwayland-generic.so' -print -quit 2>/dev/null | grep -q .; then
        need_pkgs=1
    fi
    if (( need_pkgs )) && (( INSTALL_DEPS )); then
        info "Installing the login screen packages (greetd, sway, quickshell)."
        case $PKG in
            pacman) as_root pacman -S --needed --noconfirm greetd sway quickshell jq 2>/dev/null || true ;;
            apt-get) as_root env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends greetd sway quickshell jq qt6-wayland qml6-module-qtmultimedia qml6-module-qtquick-effects 2>/dev/null || true ;;
            dnf) as_root dnf install -y greetd sway quickshell jq qt6-qtwayland qt6-qtmultimedia 2>/dev/null || true ;;
            zypper) as_root zypper --non-interactive install --no-recommends greetd sway quickshell jq qt6-wayland libQt6Multimedia6 qt6-multimedia-imports 2>/dev/null || true ;;
        esac
    fi
    if ! command -v qs >/dev/null 2>&1 || ! command -v sway >/dev/null 2>&1; then
        warn "quickshell (qs) or sway is not installed: the MacShell login screen was skipped."
        warn "Install greetd, sway and quickshell, then rerun: ./install.sh --skip-desktop --skip-enhancements"
        return 0
    fi
    info "Installing the MacShell login screen"
    as_root install -Dm755 "$GREETER_DIR/macshell-greeter" /usr/local/bin/macshell-greeter
    as_root install -Dm755 "$GREETER_DIR/macshell-greeter-sync" /usr/local/bin/macshell-greeter-sync
    # Every file of the greeter: the QML pages, the shaders, the fonts and the
    # run script (the lock screen is made of several files; a missing shader or
    # font leaves the greeter blank, so copy the whole directory).
    local stage
    stage=$(mktemp -d)
    cp -a "$GREETER_DIR/." "$stage/"
    rm -f "$stage/macshell-greeter" "$stage/macshell-greeter-sync"
    as_root rm -rf /usr/local/share/macshell-greeter
    as_root install -d -m 755 /usr/local/share/macshell-greeter
    as_root cp -a "$stage/." /usr/local/share/macshell-greeter/
    as_root chown -R root:root /usr/local/share/macshell-greeter
    as_root find /usr/local/share/macshell-greeter -type d -exec chmod 755 {} +
    as_root find /usr/local/share/macshell-greeter -type f -exec chmod 644 {} +
    as_root chmod 755 /usr/local/share/macshell-greeter/run-greeter.sh
    rm -rf "$stage"
    if ! id greeter >/dev/null 2>&1; then
        local greeter_shell=/usr/sbin/nologin
        [[ -x $greeter_shell ]] || greeter_shell=/usr/bin/nologin
        as_root useradd --system --no-create-home --shell "$greeter_shell" --comment "MacShell login screen" greeter
    fi
    as_root install -d -m 1777 /var/lib/macshell-greeter /var/lib/macshell-greeter/state /var/lib/macshell-greeter/users
    # greetd starts the login screen; keep an existing greetd config as backup.
    if [[ -f /etc/greetd/config.toml && ! -f /etc/greetd/config.toml.pre-cuterfish ]]; then
        as_root cp -a /etc/greetd/config.toml /etc/greetd/config.toml.pre-cuterfish
    fi
    as_root install -d /etc/greetd
    printf '%s\n' \
        '# Written by the Cuterfish installer: greeter -> MacShell login screen.' \
        '[terminal]' \
        'vt = 1' \
        '' \
        '[default_session]' \
        'command = "/usr/local/bin/macshell-greeter"' \
        'user = "greeter"' \
        > "$WORKDIR/greetd-config.toml"
    as_root install -m 644 "$WORKDIR/greetd-config.toml" /etc/greetd/config.toml
    # Refresh the login profile of the installing user, and on every login.
    target_user=${SUDO_USER:-${USER:-}}
    if [[ -n $target_user && $target_user != root && $target_user != greeter ]]; then
        as_root install -d -m 755 "/var/lib/macshell-greeter/users/$target_user"
        as_root install -d -o "$target_user" -g "$target_user" -m 755 "/var/lib/macshell-greeter/users/$target_user"
        # The installer runs as the normal user: su/runuser need root.
        as_root su -s /bin/sh "$target_user" -c /usr/local/bin/macshell-greeter-sync </dev/null >/dev/null 2>&1 || \
            as_root runuser -u "$target_user" -- /usr/local/bin/macshell-greeter-sync </dev/null >/dev/null 2>&1 || \
            warn "Could not run macshell-greeter-sync for $target_user now; it runs at the next login."
    fi
    cat > "$WORKDIR/macshell-greeter-sync.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=MacShell login screen sync
Comment=Copy the name, picture and wallpaper to the login screen
Exec=/usr/local/bin/macshell-greeter-sync
OnlyShowIn=Cutefish;
NoDisplay=true
X-GNOME-Autostart-enabled=true
EOF
    as_root install -Dm644 "$WORKDIR/macshell-greeter-sync.desktop" /etc/xdg/autostart/macshell-greeter-sync.desktop
    # greetd is the display manager: it takes the display-manager.service link
    # over from SDDM, GDM, LightDM and friends, so the MacShell greeter is the
    # only login screen (at boot, on log out, and after every lock handover).
    as_root systemctl enable --force greetd.service >/dev/null 2>&1 || \
        warn "Could not enable greetd.service; enable it yourself: sudo systemctl enable --force greetd"
    info "MacShell login screen installed (greetd -> /usr/local/bin/macshell-greeter)."
}
# The Launchpad's "Delete App" action removes an app through this helper.
install_app_removal_helper() {
    local helper="$SYSTEM_DIR/tools/cutefish-uninstall-app"
    if [[ ! -f $helper ]]; then
        warn "Missing $helper: the Launchpad's Delete App action will not work."
        return 0
    fi
    info "Installing the Launchpad app removal helper"
    as_root install -Dm755 "$helper" /usr/local/bin/cutefish-uninstall-app
    local rule="$WORKDIR/cutefish-uninstall-app.sudoers"
    printf '%s\n' 'ALL ALL=(root) NOPASSWD: /usr/local/bin/cutefish-uninstall-app --root-delete [A-Za-z0-9_.+@-]*' > "$rule"
    if command -v visudo >/dev/null 2>&1 && ! visudo -cf "$rule" >/dev/null 2>&1; then
        warn "The sudoers rule for cutefish-uninstall-app did not validate; system-wide apps will need a password prompt."
        return 0
    fi
    as_root install -Dm440 "$rule" /etc/sudoers.d/cutefish-uninstall-app
}

if (( BUILD_DESKTOP )); then
    install_app_removal_helper || warn "The Launchpad app removal helper could not be installed."
fi

if (( INSTALL_GREETER && ! KEEP_CUTEFISH_GREETER )); then
    if install_greeter; then
        as_root rm -f /etc/cutefish/keep-cutefish-greeter
    else
        warn "The MacShell login screen could not be installed."
    fi
elif (( KEEP_CUTEFISH_GREETER )); then
    info "Keeping the Cutefish greeter (--keep-cutefish-greeter): the MacShell login screen was not installed."
    as_root install -d /etc/cutefish
    as_root touch /etc/cutefish/keep-cutefish-greeter
    # If greetd was the display manager from an earlier Cuterfish install,
    # hand it back to SDDM (the Cutefish greeter's usual login manager).
    if command -v sddm >/dev/null 2>&1; then
        as_root systemctl enable --force sddm.service >/dev/null 2>&1 || true
    fi
fi

# ---------------------------------------------------------------------------
# Cuterfish theme and desktop enhancements
# ---------------------------------------------------------------------------

if (( APPLY_ENHANCEMENTS )); then
    info "Applying the Cuterfish theme and desktop enhancements"
    export CUTEFISH_RUN_TS=${CUTEFISH_RUN_TS:-$(date +%Y%m%d-%H%M%S)}
    export CUTEFISH_SETUP_DM=$SETUP_DM
    export CUTEFISH_ALLOW_ROOT=${CUTEFISH_ALLOW_ROOT:-0}
    bash "$SYSTEM_DIR/60-apply-theme.sh" || warn "Theme setup reported an error; see the log above."
    if (( INSTALL_GREETER && ! KEEP_CUTEFISH_GREETER )); then
        info "MacShell greeter replaces Cutefish's lock screen; the SDDM theme step was skipped."
    elif [[ $IS_ARCH == 1 ]] || command -v sddm >/dev/null 2>&1; then
        CUTEFISH_SETUP_DM=$SETUP_DM bash "$SYSTEM_DIR/71-install-sddm-liquid-glass.sh" || \
            warn "SDDM theme setup reported an error; see the log above."
    else
        info "SDDM is not installed; the SDDM theme step was skipped."
    fi
fi

# ---------------------------------------------------------------------------
# Display manager
# ---------------------------------------------------------------------------

if (( INSTALL_GREETER && ! KEEP_CUTEFISH_GREETER )) && command -v greetd >/dev/null 2>&1; then
    # The MacShell greeter is the only login and lock screen; the compositor was
    # built with CUTEFISH_MACSHELL_GREETER for it.
    as_root systemctl enable --force greetd.service >/dev/null 2>&1 || true
    DM_MESSAGE="Reboot. The MacShell login screen (greetd) starts at boot; the power button and idle lock open it too."
elif (( SETUP_DM && BUILD_DESKTOP )); then
    enabled_dm=
    for unit in sddm gdm lightdm greetd ly cosmic-greeter lemurs regreet; do
        if systemctl is-enabled --quiet "$unit.service" 2>/dev/null; then
            enabled_dm=$unit
            break
        fi
    done
    if [[ -z $enabled_dm && ( -e /etc/systemd/system/display-manager.service || -L /etc/systemd/system/display-manager.service ) ]]; then
        enabled_dm=$(basename "$(readlink -f /etc/systemd/system/display-manager.service)" .service)
    fi
    if [[ -n $enabled_dm ]]; then
        info "Display manager '$enabled_dm' is already enabled. It was not changed."
        if [[ $enabled_dm == sddm ]]; then
            DM_MESSAGE="Log out or reboot. Log in with the Cutefish Liquid Glass SDDM theme, then choose \"Cutefish (Wayland)\"."
        else
            DM_MESSAGE="Log out. Choose \"Cutefish (Wayland)\" in the login screen, then log in."
        fi
    else
        if ! command -v sddm >/dev/null 2>&1 && (( INSTALL_DEPS )); then
            info "No enabled display manager was found. Installing SDDM."
            case $PKG in
                pacman) as_root pacman -S --needed --noconfirm sddm ;;
                apt-get) as_root env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends sddm ;;
                dnf) as_root dnf install -y sddm ;;
                zypper) as_root zypper --non-interactive install --no-recommends sddm ;;
            esac
        fi
        if command -v sddm >/dev/null 2>&1; then
            as_root systemctl enable sddm.service && DM_MESSAGE="Reboot. Choose \"Cutefish (Wayland)\" in SDDM, then log in."
        else
            DM_MESSAGE="No display manager is enabled. Install and enable one (for example SDDM), then choose \"Cutefish (Wayland)\"."
        fi
    fi
elif (( ! SETUP_DM )); then
    DM_MESSAGE="No display manager was touched (--no-dm). Enable one yourself before you log in."
else
    DM_MESSAGE="No desktop was built (--skip-desktop)."
fi

# ---------------------------------------------------------------------------
# Update guard: keep the changes across system updates
# ---------------------------------------------------------------------------

install_update_guard() {
    local guard="$SYSTEM_DIR/tools/cuterfish-guard"
    if [[ ! -f $guard ]]; then
        warn "Missing $guard: system updates can undo the Cuterfish changes."
        return 0
    fi
    info "Installing the update guard (keeps the changes across system updates)"
    as_root install -Dm755 "$guard" /usr/local/bin/cuterfish-guard
    if [[ $IS_ARCH == 1 ]]; then
        as_root install -d /etc/pacman.d/hooks
        as_root tee /etc/pacman.d/hooks/90-cuterfish-guard.hook >/dev/null <<'HOOK'
[Trigger]
Operation = Install
Operation = Upgrade
Operation = Remove
Type = Package
Target = *

[Action]
Description = Keeping the Cuterfish changes in place...
When = PostTransaction
Exec = /usr/local/bin/cuterfish-guard restore
HOOK
    fi
    if [[ $PKG == apt-get ]]; then
        as_root tee /etc/apt/apt.conf.d/99-cuterfish-guard >/dev/null <<'APT'
DPkg::Post-Invoke { "/usr/local/bin/cuterfish-guard restore >/dev/null 2>&1 || true"; };
APT
    fi
    if command -v systemctl >/dev/null 2>&1; then
        as_root tee /etc/systemd/system/cuterfish-guard.service >/dev/null <<'UNIT'
[Unit]
Description=Keep the Cuterfish changes in place
After=local-fs.target

[Service]
Type=oneshot
ExecStart=/usr/local/bin/cuterfish-guard restore
UNIT
        as_root tee /etc/systemd/system/cuterfish-guard.timer >/dev/null <<'TIMER'
[Unit]
Description=Check the Cuterfish changes after updates

[Timer]
OnBootSec=2min
OnUnitActiveSec=1h
Persistent=true

[Install]
WantedBy=timers.target
TIMER
        as_root systemctl daemon-reload >/dev/null 2>&1 || true
        as_root systemctl enable --now cuterfish-guard.timer >/dev/null 2>&1 || \
            warn "Could not enable cuterfish-guard.timer; run: sudo systemctl enable --now cuterfish-guard.timer"
    fi
    local list
    list=$(mktemp)
    {
        for manifest in "$WORKDIR"/build/*/install_manifest.txt; do
            [[ -f $manifest ]] && cat "$manifest"
        done
        printf '%s\n' \
            /usr/local/bin/cuterfish-guard \
            /usr/local/share/macshell-greeter /usr/local/bin/macshell-greeter \
            /usr/local/bin/macshell-greeter-sync /etc/greetd/config.toml \
            /etc/xdg/autostart/macshell-greeter-sync.desktop \
            /usr/local/bin/cutefish-uninstall-app /etc/sudoers.d/cutefish-uninstall-app \
            /usr/share/cutefish-enhancements /usr/share/Kvantum/CutefishGlass \
            /usr/share/sddm/themes/cutefish-liquid-glass /etc/sddm.conf.d \
            /usr/share/wayland-sessions/cutefish-wayland.desktop \
            /usr/share/icons/Cutefish
        # Firefox Glass in every user's profiles: a Firefox update or a reset
        # profile gets the files back.
        for home in /home/* /root; do
            for profile in "$home"/.mozilla/firefox/* "$home"/.config/mozilla/firefox/*; do
                [[ -d $profile/chrome ]] || continue
                for f in userChrome.css userContent.css user.js; do
                    [[ -f $profile/chrome/$f ]] && printf '%s\n' "$profile/chrome/$f"
                done
            done
        done
    } | sort -u > "$list"
    as_root xargs -d '\n' -r /usr/local/bin/cuterfish-guard snapshot < "$list"
    rm -f "$list"
}

install_update_guard || warn "The update guard could not be installed completely."

info "Cuterfish $CUTERFISH_VERSION finished on $DISTRO_NAME."
cat <<EOF

Next steps:
  $DM_MESSAGE
  If the session fails, read $LOG.
  Sources and build files stay in: $WORKDIR
  Backups of changed files: ~/.local/share/cutefish-enhancements/backups/
EOF
