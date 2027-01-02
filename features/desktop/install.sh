#!/usr/bin/env bash
#
# Feature: Cutefish 1.0 desktop from source with the Cuterfish overlay
# (compositor, toolkit, settings, core services and the optional apps).
#
# Builds the Cutefish 1.0 projects in the work directory, copies the Cuterfish
# sources over the clean clones and installs everything into /usr. This is the
# engine of the old all-in-one installer: the package lists, the pinned
# Skia/PDFium, libghostty-vt, the build levels and the compositor options are
# unchanged. You normally start it through the library:
#
#   ./install.sh --features desktop
#
# or run it on its own:  bash features/desktop/install.sh
#
# Settings come from the library manager as environment variables:
#   CUTERFISH_MODE=full|minimal          CUTERFISH_XWAYLAND=1|0
#   CUTERFISH_INSTALL_GREETER=1|0        CUTERFISH_KEEP_CUTEFISH_GREETER=1|0
#   CUTERFISH_SKIP_DEPS=1|0              CUTERFISH_YES=1|0
#   CUTERFISH_JOBS, CUTERFISH_WORKDIR, CUTERFISH_REPO_BASE
# The overlay supplies the Cuterfish sources (glass theme, Control Center,
# overview, tiling, dock, Launchpad, MacShell login handover, notification and
# core changes) on top of the upstream Cutefish 1.0 repositories.

set -Eeuo pipefail

FEATURE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
CUTERFISH_ROOT=$(cd "$FEATURE_DIR/../.." && pwd -P)
# shellcheck source=../../lib/common.sh
source "$CUTERFISH_ROOT/lib/common.sh"

(( CUTERFISH_DRY_RUN )) && { info "dry run: would build Cutefish 1.0 plus the overlay in $CUTERFISH_WORKDIR"; exit 0; }

readonly CUTERFISH_VERSION="1.1.0"
readonly GHOSTTY_VERSION="1.0.1"
readonly ZIG_VERSION="0.17.1"
readonly ZIG_KEY="RWSGOq2NVecA2UPNdBUZykf1CCb147pkmdtYxgb3Ti+JO/wCYvhbAb/U"
readonly GHOSTTY_KEY="RWQlAjJC23149WL2sEpT/l0QKy7hMIFhYdQOFy0Z7z7PbneUgvlsnYcV"
readonly LZFSE_VERSION="1.0"
readonly LZFSE_SHA256="cf85f373f09e9177c0b21dbfbb427efaedc02d035d2aade65eb58a3cbf9ad267"
readonly SQUASHFS_VERSION="1.3.2"
readonly SQUASHFS_SHA256="ef619b49efb9f792d80c777fdd2d639ed2839da98bffe8b4754c8e5ce61592fb"

MODE=$CUTERFISH_MODE
ENABLE_XWAYLAND=$CUTERFISH_XWAYLAND
INSTALL_GREETER=$CUTERFISH_INSTALL_GREETER
KEEP_CUTEFISH_GREETER=$CUTERFISH_KEEP_CUTEFISH_GREETER
INSTALL_DEPS=1
(( CUTERFISH_SKIP_DEPS )) && INSTALL_DEPS=0
BUILD_DESKTOP=1
ASSUME_YES=$CUTERFISH_YES
DRY_RUN=0
JOBS=$CUTERFISH_JOBS
WORKDIR=$CUTERFISH_WORKDIR
REPO_BASE=$CUTERFISH_REPO_BASE
OVERLAY_DIR="$FEATURE_DIR/overlay"
LOG=
SUDO_KEEPALIVE_PID=
DO_FULL=1
UPD_DESKTOP=0
UPD_DO_HELPER=0
UPD_DO_THEME=0
UPD_DO_FIREFOX=0
UPD_DO_GREETER=0
UPD_DO_KEEP_GREETER=0
UPD_DO_INSTALLER=0
UPD_DO_GUARD=0
UPD_REPOS=()
GIT_USER_NAME=${GIT_USER_NAME:-}

[[ $MODE == full || $MODE == minimal ]] || die "Unknown mode: $MODE (use full or minimal)."

# Desktop runtime packages. The pre-built .deb files list linked libraries in
# their Depends, but these session services and tools (portals, gsettings/dconf,
# NetworkManager, PipeWire, keyring and so on) are not linked libraries.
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

# Debian 13 x86_64: install the pre-built packages from the release instead of
# building the Cutefish projects. Nothing is cloned or compiled here.
if prebuilt_enabled; then
    prebuilt_dir=$(prebuilt_ensure "$MODE")
    init_root
    prebuilt_install "$prebuilt_dir" "$MODE"
    if (( INSTALL_DEPS )); then
        info "Installing desktop runtime packages with apt-get."
        as_root env DEBIAN_FRONTEND=noninteractive apt-get update -qq || \
            warn "apt-get update failed; trying the package lists that are already present."
        if ! as_root env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends "${APT_RUNTIME_PKGS[@]}"; then
            warn "Installing the whole runtime package set failed; trying each package alone."
            for pkg in "${APT_RUNTIME_PKGS[@]}"; do
                as_root env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends "$pkg" || \
                    warn "Package not available on this system: $pkg"
            done
        fi
    fi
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
    fi
    if [[ -x /usr/local/bin/cuterfish-guard ]]; then
        as_root /usr/local/bin/cuterfish-guard snapshot /usr/bin/cutefish-compositor \
            /usr/bin/cutefish-session /usr/bin/cutefish-wayland-session \
            /usr/bin/cutefish-filemanager >/dev/null 2>&1 || true
    fi
    info "Cutefish 1.0 desktop installed from pre-built Debian 13 packages ($MODE)."
    info "Log out and back in (or reboot) and choose \"Cutefish (Wayland)\" at the login screen."
    exit 0
fi

# The state of the old all-in-one installer is gone; the library keeps feature
# state in ~/.config/cuterfish/features.state. The build engine still calls
# set_new_fp() at its end, so keep it as a no-op here.
set_new_fp() { :; }

# ---------------------------------------------------------------------------
# Preflight: system, package manager, work directory
# ---------------------------------------------------------------------------

[[ -r /etc/os-release ]] || die "Cannot read /etc/os-release."
# shellcheck disable=SC1091
. /etc/os-release
DISTRO_ID=${ID:-unknown}
DISTRO_NAME=${PRETTY_NAME:-$DISTRO_ID}
DISTRO_LIKE=${ID_LIKE:-}
IS_ARCH=0
if [[ $DISTRO_ID == arch || $DISTRO_ID == cachyos || " $DISTRO_LIKE " == *" arch "* ]]; then
    IS_ARCH=1
fi
[[ $(uname -m) == x86_64 ]] || die "Cuterfish supports x86_64 only."
if (( EUID == 0 )); then
    [[ ${CUTERFISH_ALLOW_ROOT:-0} == 1 ]] || \
        die "Do not run this script as root. Run it as your normal user; it calls sudo when needed."
fi
PKG=$(pkg_manager || true)
[[ -n $PKG ]] || die "No supported package manager found (pacman, apt-get, dnf or zypper)."
command -v systemctl >/dev/null 2>&1 || die "systemctl is not installed. Cutefish needs systemd."
command -v git >/dev/null 2>&1 || (( INSTALL_DEPS )) || die "git is not installed (omit --skip-deps to install it)."
[[ -d $OVERLAY_DIR/cutefish-compositor ]] || die "Missing overlay directory: $OVERLAY_DIR/cutefish-compositor"

case "$WORKDIR" in
    /*) ;;
    *) WORKDIR="$PWD/$WORKDIR" ;;
esac
[[ -n $WORKDIR && $WORKDIR != / ]] || die "Refusing to use '$WORKDIR' as the work directory."

# ---------------------------------------------------------------------------
# The Cutefish repositories for the selected mode, in build order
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

info "Cuterfish desktop engine $CUTERFISH_VERSION on $DISTRO_NAME ($PKG)"
info "Mode: $MODE | MacShell greeter: $INSTALL_GREETER | work directory: $WORKDIR"
init_root
migrate_legacy_workdirs "$WORKDIR"
mkdir -p "$WORKDIR" || die "Cannot create the work directory: $WORKDIR"
WORKDIR=$(cd "$WORKDIR" && pwd -P)
[[ $WORKDIR != / ]] || die "Refusing to use / as the work directory."
work_tmpdir "$WORKDIR"
LOG="$WORKDIR/install.log"
exec > >(tee "$LOG") 2>&1
if (( ! INSTALL_DEPS )); then
    info "Skipping package installation (--skip-deps)."
fi

ARCH_BUILD_PKGS=(
    gcc make git cmake ninja clang pkgconf python gettext curl minisign
    wayland wayland-protocols libglvnd libxkbcommon systemd-libs systemd mesa
    fontconfig freetype2 harfbuzz icu libpng libjpeg-turbo expat
    libwebp libtiff libheif libjxl lcms2 openjpeg2 highway abseil-cpp
    pipewire libdrm libva ffmpeg libinput seatd pam
    libarchive fuse3 libmtp smbclient libssh libzip
    libxcursor libxcrypt pcre2 gtk-update-icon-cache
    zlib xz zstd lz4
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
    libsquashfs-dev zlib1g-dev liblzma-dev liblz4-dev libzstd-dev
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
    squashfs-tools-ng-devel zlib-devel xz-devel lz4-devel libzstd-devel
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
    squashfs-tools-ng-devel zlib-devel xz-devel liblz4-devel libzstd-devel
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
    local -a pkgs missing
    local pkg
    case $PKG in
        pacman)
            pkgs=("${ARCH_BUILD_PKGS[@]}" "${ARCH_RUNTIME_PKGS[@]}")
            mapfile -t missing < <(pacman -T "${pkgs[@]}" 2>/dev/null || true)
            if (( ${#missing[@]} == 0 )); then
                info "All required packages are already installed; skipping package installation."
                return 0
            fi
            info "Installing only the missing packages with pacman (no system upgrade, no kernel update)."
            as_root pacman -S --needed --noconfirm "${missing[@]}"
            ;;
        apt-get)
            pkgs=("${APT_BUILD_PKGS[@]}" "${APT_RUNTIME_PKGS[@]}")
            missing=()
            for pkg in "${pkgs[@]}"; do
                pkg_installed "$pkg" || missing+=("$pkg")
            done
            if (( ${#missing[@]} == 0 )); then
                info "All required packages are already installed; skipping package installation."
                return 0
            fi
            info "Installing ${#missing[@]} missing package(s) with apt-get."
            as_root env DEBIAN_FRONTEND=noninteractive apt-get update
            # Package names differ a little between Debian and Ubuntu; install one
            # by one if the whole set cannot be resolved.
            if ! as_root env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends "${missing[@]}"; then
                warn "Installing the whole package set failed; trying each package alone."
                for pkg in "${missing[@]}"; do
                    as_root env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends "$pkg" || \
                        warn "Package not available on this system: $pkg"
                done
            fi
            ;;
        dnf)
            pkgs=("${DNF_BUILD_PKGS[@]}" "${DNF_RUNTIME_PKGS[@]}")
            if pkgs_installed "${pkgs[@]}"; then
                info "All required packages are already installed; skipping package installation."
                return 0
            fi
            info "Installing packages with dnf."
            as_root dnf install -y "${pkgs[@]}"
            ;;
        zypper)
            pkgs=("${ZYPPER_BUILD_PKGS[@]}" "${ZYPPER_RUNTIME_PKGS[@]}")
            if pkgs_installed "${pkgs[@]}"; then
                info "All required packages are already installed; skipping package installation."
                return 0
            fi
            info "Installing packages with zypper."
            as_root zypper --non-interactive install --no-recommends "${pkgs[@]}"
            ;;
    esac
}

# Builds the full package set with the package manager (and stops when it fails).
install_package_set() {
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
                die "pulseaudio conflicts with pipewire-pulse, which Cutefish needs. Replace it first: sudo pacman -S pipewire-pulse"
            fi
            if pacman -Qq pipewire-media-session >/dev/null 2>&1 && ! pacman -Qq wireplumber >/dev/null 2>&1; then
                die "pipewire-media-session conflicts with wireplumber, which Cutefish needs. Replace it first: sudo pacman -S wireplumber"
            fi
        fi
        info "Package set: $DISTRO_NAME, mode $MODE"
        install_deps || die "Package installation failed. Install the build dependencies yourself and rerun with --skip-deps."
    fi
}

# Prints the first missing build command or pkg-config module (returns 0), or
# returns 1 when everything a Cutefish build needs is present.
build_prereqs_missing() {
    local cmd module
    for cmd in git cmake ninja clang pkg-config python3 curl minisign gettext msgfmt; do
        if ! command -v "$cmd" >/dev/null 2>&1; then
            printf 'command %s (rerun without --skip-deps or install it yourself)' "$cmd"
            return 0
        fi
    done
    for module in 'wayland-client >= 1.23' 'wayland-protocols >= 1.39' 'libpipewire-0.3 >= 0.3.65' 'egl' 'glesv2' 'xkbcommon' 'libsystemd' 'gbm' 'libdrm' 'libinput' 'xcb'; do
        if [[ $module == xcb ]] && (( ! ENABLE_XWAYLAND )); then
            continue
        fi
        if ! pkg-config --exists "$module"; then
            printf 'pkg-config module %s' "$module"
            return 0
        fi
    done
    return 1
}

if (( DO_FULL )); then
    install_package_set
    if (( BUILD_DESKTOP )); then
        missing=$(build_prereqs_missing || true)
        if [[ -n $missing ]]; then
            die "Required build $missing is missing."
        fi
        info "All required build packages and pkg-config modules are present."
    fi
elif (( BUILD_DESKTOP && UPD_DESKTOP )); then
    # Update with projects to build: install the package set only when a build
    # prerequisite is missing.
    missing=$(build_prereqs_missing || true)
    if [[ -n $missing ]]; then
        if (( INSTALL_DEPS )); then
            info "Build prerequisite missing: $missing. Installing the package set."
            install_package_set
            missing=$(build_prereqs_missing || true)
        fi
        if [[ -n $missing ]]; then
            die "Required build $missing is missing. Install the build dependencies, then run the update again."
        fi
    fi
    info "All required build packages and pkg-config modules are present."
fi
if (( BUILD_DESKTOP )) && { (( DO_FULL )) || (( UPD_DESKTOP )); }; then
    ensure_surface_initramfs
    progress_bar "Preparing the build" 5
fi

# ---------------------------------------------------------------------------
# Disk space and jobs
# ---------------------------------------------------------------------------

if (( BUILD_DESKTOP )) && { (( DO_FULL )) || (( UPD_DESKTOP )); }; then
    free_kib=$(df -Pk "$WORKDIR" | awk 'NR == 2 { print $4 }')
    if [[ $MODE == full ]]; then min_free_kib=$(( 10 * 1024 * 1024 )); else min_free_kib=$(( 5 * 1024 * 1024 )); fi
    if (( free_kib < min_free_kib )); then
        die "Not enough free disk space in $WORKDIR: $(( free_kib / 1024 )) MiB available, $(( min_free_kib / 1024 )) MiB needed."
    elif (( free_kib < 15 * 1024 * 1024 )); then
        warn "Only $(( free_kib / 1024 )) MiB free in $WORKDIR. 15 GiB or more is recommended."
    fi
fi

if [[ -z $JOBS ]]; then
    JOBS=$(default_jobs)
fi
info "Using $JOBS parallel compile job(s), at low priority so the desktop stays responsive."

# ---------------------------------------------------------------------------
# Cutefish desktop: clone, overlay, build
# (the repository lists BASE_REPOS, OPTIONAL_REPOS, CLONE_REPOS and
#  BUILD_ORDER are set next to the change detection at the top)
# ---------------------------------------------------------------------------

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

# Update: make sure the clone exists; an existing clone is left as it is (the
# overlay already applied to it stays, nothing is fetched or reset).
clone_missing_repo() {
    local repo=$1
    local url="$REPO_BASE/$repo.git"
    local dest="$WORKDIR/$repo"
    if [[ -d "$dest/.git" ]]; then
        return 0
    fi
    if [[ -e "$dest" ]]; then
        die "$dest exists but is not a git clone of $repo. Move it away, then rerun."
    fi
    info "Cloning $repo"
    retry git clone --quiet --depth 1 --branch main "$url" "$dest"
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
        DESTDIR="$dir/stage" run_low_priority "../$zigdir/zig" build -j"$JOBS" --prefix /usr \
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
    run_low_priority make -C "$source"
    [[ -f "$source/build/bin/liblzfse.a" && -f "$source/build/bin/lzfse" ]] || \
        die "LZFSE build did not produce liblzfse.a."

    as_root install -Dm755 "$source/build/bin/lzfse" /usr/bin/lzfse
    as_root install -Dm644 "$source/src/lzfse.h" /usr/include/lzfse.h
    as_root install -Dm644 "$source/build/bin/liblzfse.a" /usr/lib/liblzfse.a
    as_root install -Dm644 "$source/LICENSE" /usr/share/licenses/lzfse/LICENSE
    info "LZFSE $LZFSE_VERSION installed."
}

# The toolkit's CMakeLists requires the libsquashfs1 pkg-config module and the
# sqfs headers (for AppImage metadata), even when the Cuterfish overlay does not
# compile src/base/appimage.cpp. Arch and CachyOS have no official
# squashfs-tools-ng package, so build the small library from source there.
install_squashfs_ng() {
    if pkg-config --exists libsquashfs1 && [[ -f /usr/include/sqfs/super.h ]]; then
        info "libsquashfs1 is already installed; skipping its build."
        return 0
    fi

    local dir="$WORKDIR/squashfs-tools-ng"
    local tarball="squashfs-tools-ng-$SQUASHFS_VERSION.tar.gz"
    local source="squashfs-tools-ng-$SQUASHFS_VERSION"
    local libdir="--libdir=/usr/lib"
    local multiarch="/usr/lib/$(uname -m)-linux-gnu"
    if [[ -f $multiarch/libc.so.6 ]]; then
        libdir="--libdir=$multiarch"
    fi

    info "Building squashfs-tools-ng $SQUASHFS_VERSION (libsquashfs1, needed by the toolkit)"
    mkdir -p "$dir" || die "Cannot create $dir."
    if ! (
        cd "$dir" || exit 1
        if [[ ! -f "$tarball" ]]; then
            retry curl -fL --retry 3 --retry-delay 3 --connect-timeout 20 -o "$tarball.part" \
                "https://infraroot.at/pub/squashfs/$tarball" || exit 1
            mv -f "$tarball.part" "$tarball" || exit 1
        fi
        printf '%s  %s\n' "$SQUASHFS_SHA256" "$tarball" | sha256sum -c - >/dev/null || {
            rm -f "$tarball"
            echo "Checksum mismatch for $tarball. Run the installer again to download it." >&2
            exit 1
        }
        rm -rf "$source"
        tar --no-same-owner -xzf "$tarball" || exit 1
        cd "$source" || exit 1
        run_low_priority ./configure --prefix=/usr "$libdir" --disable-static || exit 1
        run_low_priority make -j"$JOBS" || exit 1
        as_root make install || exit 1
    ); then
        die "Building squashfs-tools-ng failed (see the message above or $WORKDIR/squashfs-tools-ng-build.log). Install libsquashfs-dev or squashfs-tools-ng-devel yourself and rerun."
    fi

    if ! pkg-config --exists libsquashfs1; then
        die "libsquashfs1 is still not found after building squashfs-tools-ng."
    fi
    info "squashfs-tools-ng $SQUASHFS_VERSION installed."
}

build_project() {
    local repo=$1
    local parallel=$2
    shift 2
    local src="$WORKDIR/$repo"
    local bld="$WORKDIR/build/$repo"

    work_tmpdir "$WORKDIR"
    [[ -f "$src/CMakeLists.txt" ]] || die "Missing source file: $src/CMakeLists.txt"
    info "Building $repo with $parallel job(s)"
    local flags=(-DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF)
    local skia_ninja=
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
    if [[ $repo == cutefish-toolkit ]] && command -v ninja >/dev/null 2>&1; then
        # Skia runs its own ninja from an ExternalProject; cap it to the same
        # job count so it cannot start one compiler per CPU.
        mkdir -p "$WORKDIR/tmp"
        skia_ninja="$WORKDIR/tmp/skia-ninja.sh"
        printf '#!/bin/sh\nexec ninja -j %s "$@"\n' "$parallel" > "$skia_ninja"
        chmod +x "$skia_ninja"
        flags+=(-DSKIA_NINJA="$skia_ninja")
    fi
    # Build steps are in a subshell that is part of an || list, where set -e
    # does not stop on failure. Return after each step so a failed build never
    # runs the install step and hides the compiler error.
    cmake -S "$src" -B "$bld" -G Ninja "${flags[@]}" "$@" || return 1
    run_low_priority cmake --build "$bld" --parallel "$parallel" || return 1
    as_root cmake --install "$bld" || return 1
}

# Builds the given projects in parallel (at most JOBS projects at the same
# time, each with a share of the compile jobs) and installs them.
build_level() {
    local -a repos=("$@")
    local cpus
    cpus=$(nproc 2>/dev/null || echo 1)
    # The toolkit's Skia build is the heavy part of its level. Build it alone
    # with all JOBS so the inner ninja gets the full budget, then build the
    # small projects of the level.
    if (( ${#repos[@]} > 1 )); then
        local -a without_toolkit=()
        local repo toolkit_jobs
        for repo in "${repos[@]}"; do
            [[ $repo == cutefish-toolkit ]] || without_toolkit+=("$repo")
        done
        if (( ${#without_toolkit[@]} != ${#repos[@]} )); then
            toolkit_jobs=$JOBS
            (( toolkit_jobs > cpus )) && toolkit_jobs=$cpus
            progress_label "Building cutefish-toolkit (Skia) with $toolkit_jobs job(s)"
            ( build_project cutefish-toolkit "$toolkit_jobs" ) > "$WORKDIR/build-cutefish-toolkit.log" 2>&1 || {
                info "Last lines of cutefish-toolkit:"
                tail -n 20 "$WORKDIR/build-cutefish-toolkit.log"
                die "Building cutefish-toolkit failed. The full output is in $WORKDIR/build-cutefish-toolkit.log."
            }
            repos=("${without_toolkit[@]}")
            (( ${#repos[@]} == 0 )) && return 0
        fi
    fi
    progress_label "Building ${repos[*]}"
    local count=${#repos[@]}
    # Share the compile jobs across the projects without exceeding JOBS in
    # total, capped by the CPU count so one project cannot flood the machine.
    local per=$(( JOBS / count ))
    (( per < 1 )) && per=1
    (( per > cpus )) && per=$cpus
    local -a pids=()
    local failed=0 repo pid extra_args
    for repo in "${repos[@]}"; do
        # At most JOBS projects compile at the same time, each with a share
        # of the jobs: a 4 GiB machine with JOBS=3 never starts twelve
        # compilers at once.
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
            # Spotlight is a Cuterfish addon, chosen on its own in the library:
            # this build includes it when the spotlight feature is part of the
            # same run, or when it is already recorded as installed, so a
            # desktop rebuild alone does not drop it (--remove spotlight
            # switches it off again). The spotlight feature can also switch it
            # on later in this work directory.
            if [[ " ${CUTERFISH_INSTALLED_FEATURES:-} " == *" spotlight "* ]] || feature_installed spotlight; then
                extra_args+=(-DCUTEFISH_SPOTLIGHT=ON)
            else
                extra_args+=(-DCUTEFISH_SPOTLIGHT=OFF)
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
            [[ -s $WORKDIR/build-$repo.log ]] && { info "Last lines of $repo:"; tail -n 20 "$WORKDIR/build-$repo.log"; }
        done
        die "A build in this step failed. The full output of each project is in $WORKDIR/build-<repo>.log."
    fi
}

if (( BUILD_DESKTOP )) && { (( DO_FULL )) || (( UPD_DESKTOP )); }; then
    level0=()
    level1=()
    level2=()
    if (( DO_FULL )); then
        # ---- full install / rebuild: fetch everything, apply every overlay, build all ----
        # Clone and update the repositories at the same time; each one is a
        # network-bound shallow fetch, so doing them one after another only waits.
        progress_bar "Fetching Cutefish repositories" 8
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
        for repo in cutefish-toolkit cutefish-settings cutefish-compositor cutefish-core filemanager; do
            apply_overlay "$repo"
        done

        # Skia and PDFium are independent downloads: fetch both at once.
        progress_bar "Fetching Skia and PDFium sources" 14
        info "Fetching pinned Skia and PDFium sources in parallel"
        retry bash "$WORKDIR/cutefish-toolkit/scripts/fetch-skia.sh" > "$WORKDIR/fetch-skia.log" 2>&1 &
        fetch_skia_pid=$!
        retry bash "$WORKDIR/cutefish-framework/scripts/fetch-pdfium.sh" > "$WORKDIR/fetch-pdfium.log" 2>&1 &
        fetch_pdfium_pid=$!
        fetch_failed=0
        wait "$fetch_skia_pid" || { fetch_failed=1; tail -n 10 "$WORKDIR/fetch-skia.log"; }
        wait "$fetch_pdfium_pid" || { fetch_failed=1; tail -n 10 "$WORKDIR/fetch-pdfium.log"; }
        (( fetch_failed )) && die "Fetching Skia or PDFium failed. See $WORKDIR/fetch-*.log"

        # libghostty-vt, LZFSE and libsquashfs1 do not depend on each other or
        # on Cutefish.
        progress_bar "Building libghostty-vt, LZFSE and libsquashfs1" 20
        install_ghostty_vt > "$WORKDIR/ghostty-vt-build.log" 2>&1 &
        ghostty_pid=$!
        install_lzfse > "$WORKDIR/lzfse-build.log" 2>&1 &
        lzfse_pid=$!
        install_squashfs_ng > "$WORKDIR/squashfs-tools-ng-build.log" 2>&1 &
        squashfs_pid=$!
        helper_failed=0
        wait "$ghostty_pid" || { helper_failed=1; tail -n 10 "$WORKDIR/ghostty-vt-build.log"; }
        wait "$lzfse_pid" || { helper_failed=1; tail -n 10 "$WORKDIR/lzfse-build.log"; }
        wait "$squashfs_pid" || { helper_failed=1; tail -n 10 "$WORKDIR/squashfs-tools-ng-build.log"; }
        (( helper_failed )) && die "Building libghostty-vt, LZFSE or squashfs-tools-ng failed. See the logs in $WORKDIR."

        # Build the repositories in dependency levels. Everything inside a level
        # only needs the levels before it, so the projects compile at the same
        # time and share the JOBS compile jobs instead of waiting in a long chain.
        # Level 0: toolkit (Skia), icon theme, wallpapers. Level 1: framework
        # (PDFium). Level 2: core, apps, settings and the compositor. The optional
        # apps stay in archive order.
        for repo in "${BUILD_ORDER[@]}"; do
            case $repo in
                cutefish-toolkit|icons|wallpapers) level0+=("$repo") ;;
                cutefish-framework) level1+=("$repo") ;;
                *) level2+=("$repo") ;;
            esac
        done
        info "Building levels: 0 = toolkit, icons, wallpapers | 1 = framework | 2 = core, settings, apps and compositor"
    else
        # ---- update: only the projects whose sources changed (or that were never built) ----
        progress_bar "Preparing Cutefish update (${UPD_REPOS[*]})" 10
        info "Update: building only the changed Cutefish projects: ${UPD_REPOS[*]}"
        if [[ ${ST_REPO_BASE:-$REPO_BASE} != "$REPO_BASE" ]]; then
            # --repo-base changed since the last install: the clones must come
            # from the new place before they are built.
            info "Repository base changed ($ST_REPO_BASE -> $REPO_BASE): updating the clones"
            for repo in "${CLONE_REPOS[@]}"; do
                clone_or_update_repo "$repo" || die "Updating $repo failed. See $WORKDIR/install.log"
            done
        else
            for repo in "${CLONE_REPOS[@]}"; do
                clone_missing_repo "$repo"
            done
        fi
        # Apply the Cuterfish sources to the projects that are built. The other
        # clones keep the sources of the last install.
        for repo in cutefish-toolkit cutefish-settings cutefish-compositor cutefish-core filemanager; do
            project="$repo"
            [[ $repo == cutefish-settings ]] && project=settings
            if [[ " ${UPD_REPOS[*]} " == *" $project "* ]]; then
                apply_overlay "$repo"
            fi
        done
        # Skia and PDFium are needed only when their project is built; the fetch
        # scripts skip a download that is already in the work directory.
        if [[ " ${UPD_REPOS[*]} " == *" cutefish-toolkit "* ]]; then
            info "Fetching the pinned Skia sources"
            retry bash "$WORKDIR/cutefish-toolkit/scripts/fetch-skia.sh" >> "$WORKDIR/fetch-skia.log" 2>&1 || {
                tail -n 10 "$WORKDIR/fetch-skia.log"
                die "Fetching Skia failed. See $WORKDIR/fetch-skia.log"
            }
        fi
        if [[ " ${UPD_REPOS[*]} " == *" cutefish-framework "* ]]; then
            info "Fetching the pinned PDFium sources"
            retry bash "$WORKDIR/cutefish-framework/scripts/fetch-pdfium.sh" >> "$WORKDIR/fetch-pdfium.log" 2>&1 || {
                tail -n 10 "$WORKDIR/fetch-pdfium.log"
                die "Fetching PDFium failed. See $WORKDIR/fetch-pdfium.log"
            }
        fi
        if [[ " ${UPD_REPOS[*]} " == *" terminal "* ]]; then
            install_ghostty_vt >> "$WORKDIR/ghostty-vt-build.log" 2>&1 || {
                tail -n 10 "$WORKDIR/ghostty-vt-build.log"
                die "Building libghostty-vt failed. See $WORKDIR/ghostty-vt-build.log"
            }
        fi
        if [[ " ${UPD_REPOS[*]} " == *" filemanager "* ]]; then
            install_lzfse >> "$WORKDIR/lzfse-build.log" 2>&1 || {
                tail -n 10 "$WORKDIR/lzfse-build.log"
                die "Building LZFSE failed. See $WORKDIR/lzfse-build.log"
            }
        fi
        if [[ " ${UPD_REPOS[*]} " == *" cutefish-toolkit "* ]]; then
            install_squashfs_ng >> "$WORKDIR/squashfs-tools-ng-build.log" 2>&1 || {
                tail -n 10 "$WORKDIR/squashfs-tools-ng-build.log"
                die "Building squashfs-tools-ng failed. See $WORKDIR/squashfs-tools-ng-build.log"
            }
        fi
        for repo in "${UPD_REPOS[@]}"; do
            case $repo in
                cutefish-toolkit|icons|wallpapers) level0+=("$repo") ;;
                cutefish-framework) level1+=("$repo") ;;
                *) level2+=("$repo") ;;
            esac
        done
        info "Rebuilding in parallel: ${UPD_REPOS[*]}"
    fi

    if (( DO_FULL )); then
        p0=24; p1=55; p2=72; p3=96
    else
        p0=30; p1=55; p2=70; p3=95
    fi
    if (( ${#level0[@]} > 0 )); then
        progress_bar "Building level 0: toolkit, icons, wallpapers" "$p0"
        build_level "${level0[@]}"
        progress_bar "Level 0 finished" "$p1"
    fi
    if (( ${#level1[@]} > 0 )); then
        progress_bar "Building level 1: framework" "$p1"
        build_level "${level1[@]}"
        progress_bar "Level 1 finished" "$p2"
    fi
    if (( ${#level2[@]} > 0 )); then
        progress_bar "Building level 2: apps, settings and compositor" "$p2"
        build_level "${level2[@]}"
        progress_bar "Level 2 finished" "$p3"
    fi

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

    # Built from the current sources: remember which parts are installed now.
    if (( DO_FULL )); then
        set_new_fp repos
        set_new_fp overlay_toolkit
        set_new_fp overlay_core
        set_new_fp overlay_settings
        set_new_fp overlay_compositor
        set_new_fp overlay_filemanager
    else
        for repo in cutefish-toolkit cutefish-core cutefish-settings cutefish-compositor filemanager; do
            project="$repo"
            [[ $repo == cutefish-settings ]] && project=settings
            if [[ " ${UPD_REPOS[*]} " == *" $project "* ]]; then
                set_new_fp "overlay_${repo#cutefish-}"
            fi
        done
        set_new_fp repos
    fi
    progress_bar "Cutefish desktop installed" 100
fi
# ---------------------------------------------------------------------------
# Ready
# ---------------------------------------------------------------------------

info "Cutefish desktop built and installed from the Cuterfish sources."
info "Log out and back in (or reboot) and choose \"Cutefish (Wayland)\" at the login screen."
info "Per-project build logs: $WORKDIR/build-<repo>.log | full log: $LOG"
