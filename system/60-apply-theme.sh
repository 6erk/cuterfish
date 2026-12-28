#!/usr/bin/env bash
# Apply the Cutefish glass theme to Cutefish, GTK 3/4, Qt/KDE (Kvantum) and
# Firefox, and set the smart-hide glass dock and coloured window controls.
# The app-wide part (window buttons in every app and future apps) is applied
# by 65-apply-all-app-buttons.sh at the end.
#
# Usage: ./60-apply-theme.sh

set -Eeuo pipefail

SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
# shellcheck source-path=SCRIPTDIR
# shellcheck source=lib/common.sh
source "$SCRIPT_DIR/lib/common.sh"

if (( $# > 0 )); then
    case "$1" in
        -h|--help)
            printf 'Usage: %s\n\nApply the Cutefish glass theme to Cutefish, GTK, Qt/KDE and Firefox.\n' "${0##*/}"
            exit 0
            ;;
        *) die "Unknown option: $1" ;;
    esac
fi

init_sudo
init_target
PKG=$(pkg_manager || true)
[[ -n $PKG ]] || die "No supported package manager found (pacman, apt-get, dnf or zypper)."

# ---------------------------------------------------------------------------
# 1. Back up configuration that this script changes.
# ---------------------------------------------------------------------------
backup=$(make_backup_dir theme)
info "Backing up theme configuration to $backup"
for rel in \
    .config/cutefish \
    .config/Kvantum \
    .config/gtk-3.0 \
    .config/gtk-4.0 \
    .config/kdeglobals \
    .config/environment.d \
    .config/glib-2.0/settings/keyfile \
    .config/qt6ct \
    .config/qt5ct; do
    backup_path "$TARGET_HOME/$rel" "$backup"
done

# ---------------------------------------------------------------------------
# 2. Packages: Kvantum for Qt/KDE widgets and font tools.
# ---------------------------------------------------------------------------
case $PKG in
    pacman) packages=(kvantum kvantum-qt5 qt6ct qt5ct)
            pacman -Si inter-font >/dev/null 2>&1 && packages+=(inter-font) ;;
    apt-get) packages=(qt-style-kvantum qt6-style-kvantum qt6ct qt5ct fonts-inter) ;;
    dnf) packages=(kvantum qt6ct qt5ct) ;;
    zypper) packages=(kvantum-qt6 kvantum-qt5 qt6ct qt5ct) ;;
esac
info "Installing theme packages: ${packages[*]}"
pkg_install "${packages[@]}" || \
    warn "Could not install every Qt/Kvantum theme package; continuing with what is installed."

# ---------------------------------------------------------------------------
# 3. Cutefish 1.0 settings: glass look, stock monochrome window buttons, smart-hide dock.
# ---------------------------------------------------------------------------
services_conf="$TARGET_HOME/.config/cutefish/services.conf"
mkdir -p "$(dirname "$services_conf")"
ini_set "$services_conf" Appearance ContinuousCorners true
ini_set "$services_conf" Appearance ReduceTransparency false
ini_set "$services_conf" Appearance ColoredWindowControls false
ini_set "$services_conf" Appearance IconTheme Cutefish
ini_set "$services_conf" Appearance DarkMode false
ini_set "$services_conf" Appearance DarkModeSchedule 0
ini_set "$services_conf" Appearance Look ""
if pkg_installed inter-font || pkg_installed fonts-inter; then
    ini_set "$services_conf" Appearance Font Inter
fi

shell_conf="$TARGET_HOME/.config/cutefish/shell.conf"
mkdir -p "$(dirname "$shell_conf")"
ini_set "$shell_conf" Dock Visibility 2
ini_set "$shell_conf" Dock Style 0
ini_set "$shell_conf" Dock GlassTint 0.35
ini_set "$shell_conf" Dock IconSize 54
ini_set "$shell_conf" Dock MinimizedArea true

# ---------------------------------------------------------------------------
# 4. GTK: keep GTK's own theme neutral and the Cutefish button order. The GTK
#    glass CSS and the system-wide files are installed by
#    65-apply-all-app-buttons.sh at the end.
# ---------------------------------------------------------------------------
# Keep GTK's own theme neutral; Cutefish services rewrites these keys at login.
# The user CSS above stays loaded after Cutefish's own import.
if command -v gsettings >/dev/null 2>&1; then
    export GSETTINGS_BACKEND=keyfile
    gsettings set org.gnome.desktop.interface gtk-theme Adwaita >/dev/null 2>&1 || true
    gsettings set org.gnome.desktop.interface color-scheme default >/dev/null 2>&1 || true
    if [[ -d /usr/share/icons/Cutefish ]]; then
        gsettings set org.gnome.desktop.interface icon-theme Cutefish >/dev/null 2>&1 || true
    fi
    gsettings set org.gnome.desktop.wm.preferences button-layout 'close,minimize,maximize:' >/dev/null 2>&1 || true
fi

# ---------------------------------------------------------------------------
# 5. Qt and KDE: Kvantum CutefishGlass theme + matching KDE colours.
# ---------------------------------------------------------------------------
kv_base=/usr/share/Kvantum/KvMojaveLight
if [[ -f "$kv_base/KvMojaveLight.svg" && -f "$kv_base/KvMojaveLight.kvconfig" ]]; then
    info "Building and installing the CutefishGlass Kvantum theme"
    stage=$(mktemp -d)
    if python3 "$SYSTEM_THEMES_DIR/kvantum/make-cutefish-glass.py" --base "$kv_base" --out "$stage/CutefishGlass"; then
        as_root rm -rf /usr/share/Kvantum/CutefishGlass
        as_root install -d /usr/share/Kvantum/CutefishGlass
        as_root cp -a "$stage/CutefishGlass/." /usr/share/Kvantum/CutefishGlass/
    else
        warn "Could not build the CutefishGlass Kvantum theme."
    fi
    rm -rf "$stage"
else
    warn "Kvantum base theme is missing: $kv_base. Skipping the Kvantum part; install the Kvantum theme package and rerun."
fi

kv_user_conf="$TARGET_HOME/.config/Kvantum/kvantum.kvconfig"
mkdir -p "$(dirname "$kv_user_conf")"
ini_set "$kv_user_conf" General theme CutefishGlass

for qtct in qt6ct qt5ct; do
    conf="$TARGET_HOME/.config/$qtct/$qtct.conf"
    mkdir -p "$(dirname "$conf")"
    ini_set "$conf" Appearance style kvantum
    ini_set "$conf" Appearance icon_theme Cutefish
    ini_set "$conf" Appearance standard_dialogs default
done

kdeglobals="$TARGET_HOME/.config/kdeglobals"
mkdir -p "$(dirname "$kdeglobals")"
ini_set "$kdeglobals" KDE widgetStyle kvantum
ini_set "$kdeglobals" KDE ColorScheme CutefishGlass
ini_set "$kdeglobals" Icons Theme Cutefish
if pkg_installed inter-font || pkg_installed fonts-inter; then
    ini_set "$kdeglobals" General font "Inter,10,-1,5,50,0,0,0,0,0"
    ini_set "$kdeglobals" General fixed "Noto Mono,10,-1,5,50,0,0,0,0,0"
fi
ini_set "$kdeglobals" Colors:Window BackgroundNormal "238,243,250"
ini_set "$kdeglobals" Colors:Window ForegroundNormal "27,31,42"
ini_set "$kdeglobals" Colors:Window BackgroundInactive "233,238,246"
ini_set "$kdeglobals" Colors:Window ForegroundInactive "75,85,101"
ini_set "$kdeglobals" Colors:Window BackgroundAlternate "230,237,247"
ini_set "$kdeglobals" Colors:Button BackgroundNormal "238,243,250"
ini_set "$kdeglobals" Colors:Button ForegroundNormal "27,31,42"
ini_set "$kdeglobals" Colors:Button BackgroundInactive "233,238,246"
ini_set "$kdeglobals" Colors:Button ForegroundInactive "75,85,101"
ini_set "$kdeglobals" Colors:Selection BackgroundNormal "47,124,246"
ini_set "$kdeglobals" Colors:Selection ForegroundNormal "255,255,255"
ini_set "$kdeglobals" Colors:Selection BackgroundInactive "122,167,247"
ini_set "$kdeglobals" Colors:Selection ForegroundInactive "255,255,255"
ini_set "$kdeglobals" Colors:Tooltip BackgroundNormal "27,31,42"
ini_set "$kdeglobals" Colors:Tooltip ForegroundNormal "255,255,255"
ini_set "$kdeglobals" WM activeBackground "238,243,250"
ini_set "$kdeglobals" WM activeForeground "27,31,42"
ini_set "$kdeglobals" WM inactiveBackground "233,238,246"
ini_set "$kdeglobals" WM inactiveForeground "102,112,133"

# ---------------------------------------------------------------------------
# 6. All apps and future apps: environment, GTK 3/4 CSS, Qt defaults, Firefox
#    and Chromium window buttons. This also tunes the Firefox profile(s).
# ---------------------------------------------------------------------------
bash "$SCRIPT_DIR/65-apply-all-app-buttons.sh" "$backup" || \
    die "Could not apply the all-app window buttons."

info "Cutefish glass theme applied. Backups: $backup"
info "Log out and back in so every application picks up the new environment and dock settings."
