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
# 4. GTK: Cutefish services writes the GTK theme, the generated palette and
#    the button order at login. The GTK 3/4 rules and the system-wide files are
#    installed by 65-apply-all-app-buttons.sh at the end.
# ---------------------------------------------------------------------------
if command -v gsettings >/dev/null 2>&1; then
    export GSETTINGS_BACKEND=keyfile
    if [[ -d /usr/share/icons/Cutefish ]]; then
        gsettings set org.gnome.desktop.interface icon-theme Cutefish >/dev/null 2>&1 || true
    fi
    gsettings set org.gnome.desktop.wm.preferences button-layout 'close,minimize,maximize:' >/dev/null 2>&1 || true
fi

# ---------------------------------------------------------------------------
# 5. Qt and KDE: Kvantum CutefishGlass (light) and CutefishGlassDark (dark)
#    themes + matching KDE colours for the current dark mode and accent.
# ---------------------------------------------------------------------------
info "Building and installing the CutefishGlass and CutefishGlassDark Kvantum themes"
stage=$(cuterfish_temp_dir theme)
# One theme per system accent for both variants; services switches between them
# when the accent or dark mode changes.
accent_specs=("blue #1a76ff" "red #ff5c6d" "green #35bf56" "purple #8266ff" "pink #ca64ac" "orange #fea042" "grey #4f596b")
for variant in light dark; do
    if [[ $variant == dark ]]; then
        kv_base=/usr/share/Kvantum/KvMojave
        kv_base_name=KvMojave
        kv_prefix=CutefishGlassDark
    else
        kv_base=/usr/share/Kvantum/KvMojaveLight
        kv_base_name=KvMojaveLight
        kv_prefix=CutefishGlass
    fi
    for spec in "${accent_specs[@]}"; do
        read -r accent_name accent_hex <<< "$spec"
        accent_suffix=""
        [[ $accent_name != blue ]] && accent_suffix="${accent_name^}"
        kv_theme="$kv_prefix$accent_suffix"
        if [[ -f "$kv_base/$kv_base_name.svg" && -f "$kv_base/$kv_base_name.kvconfig" ]]; then
            if python3 "$SYSTEM_THEMES_DIR/kvantum/make-cutefish-glass.py" --variant "$variant" \
                    --accent "$accent_hex" --base "$kv_base" --out "$stage/$kv_theme"; then
                as_root rm -rf "/usr/share/Kvantum/$kv_theme"
                as_root install -d "/usr/share/Kvantum/$kv_theme"
                as_root cp -a "$stage/$kv_theme/." "/usr/share/Kvantum/$kv_theme/"
            else
                warn "Could not build the $kv_theme Kvantum theme."
            fi
        elif [[ ! -f "/usr/share/Kvantum/$kv_theme/$kv_theme.kvconfig" ]]; then
            warn "Kvantum base theme is missing: $kv_base. Skipping $kv_theme; install the Kvantum theme package and rerun."
        fi
    done
done
rm -rf "$stage"

# Read the current appearance so the Qt settings follow dark mode and accent.
ini_value() {
    local file=$1 section=$2 key=$3
    [[ -f $file ]] || return 0
    awk -F= -v section="[$section]" -v key="$key" '
        /^\[/ { in_section = ($0 == section); next }
        in_section && $1 == key { sub(/^[^=]*=/, ""); print; exit }
    ' "$file"
}
dark_mode=$(ini_value "$services_conf" Appearance DarkMode)
accent_index=$(ini_value "$services_conf" Appearance AccentColor)
case ${accent_index:-0} in
    1) accent_rgb="255,92,109" ;;
    2) accent_rgb="53,191,86" ;;
    3) accent_rgb="130,102,255" ;;
    4) accent_rgb="202,100,172" ;;
    5) accent_rgb="254,160,66" ;;
    6) accent_rgb="79,89,107" ;;
    *) accent_rgb="26,118,255" ;;
esac
case ${accent_index:-0} in
    1) accent_suffix=Red ;;
    2) accent_suffix=Green ;;
    3) accent_suffix=Purple ;;
    4) accent_suffix=Pink ;;
    5) accent_suffix=Orange ;;
    6) accent_suffix=Grey ;;
    *) accent_suffix="" ;;
esac
kv_theme=CutefishGlass
[[ ${dark_mode:-false} == true ]] && kv_theme=CutefishGlassDark
kv_theme+="$accent_suffix"
if [[ ! -f "/usr/share/Kvantum/$kv_theme/$kv_theme.kvconfig" ]]; then
    kv_theme=CutefishGlass
    [[ ${dark_mode:-false} == true ]] && kv_theme=CutefishGlassDark
fi
[[ -f "/usr/share/Kvantum/$kv_theme/$kv_theme.kvconfig" ]] || kv_theme=CutefishGlass
color_scheme=$kv_theme

kv_user_conf="$TARGET_HOME/.config/Kvantum/kvantum.kvconfig"
mkdir -p "$(dirname "$kv_user_conf")"
ini_set "$kv_user_conf" General theme "$kv_theme"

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
ini_set "$kdeglobals" KDE ColorScheme "$color_scheme"
ini_set "$kdeglobals" Icons Theme Cutefish
if pkg_installed inter-font || pkg_installed fonts-inter; then
    ini_set "$kdeglobals" General font "Inter,10,-1,5,50,0,0,0,0,0"
    ini_set "$kdeglobals" General fixed "Noto Mono,10,-1,5,50,0,0,0,0,0"
fi
if [[ ${dark_mode:-false} == true ]]; then
    ini_set "$kdeglobals" Colors:Window BackgroundNormal "28,28,29"
    ini_set "$kdeglobals" Colors:Window ForegroundNormal "255,255,255"
    ini_set "$kdeglobals" Colors:Window BackgroundInactive "24,24,25"
    ini_set "$kdeglobals" Colors:Window ForegroundInactive "160,160,165"
    ini_set "$kdeglobals" Colors:Window BackgroundAlternate "60,60,61"
    ini_set "$kdeglobals" Colors:Button BackgroundNormal "44,44,45"
    ini_set "$kdeglobals" Colors:Button ForegroundNormal "255,255,255"
    ini_set "$kdeglobals" Colors:Button BackgroundInactive "36,36,37"
    ini_set "$kdeglobals" Colors:Button ForegroundInactive "160,160,165"
    ini_set "$kdeglobals" Colors:Tooltip BackgroundNormal "44,44,45"
    ini_set "$kdeglobals" Colors:Tooltip ForegroundNormal "255,255,255"
    ini_set "$kdeglobals" WM activeBackground "28,28,29"
    ini_set "$kdeglobals" WM activeForeground "255,255,255"
    ini_set "$kdeglobals" WM inactiveBackground "24,24,25"
    ini_set "$kdeglobals" WM inactiveForeground "160,160,165"
else
    ini_set "$kdeglobals" Colors:Window BackgroundNormal "245,246,250"
    ini_set "$kdeglobals" Colors:Window ForegroundNormal "50,50,56"
    ini_set "$kdeglobals" Colors:Window BackgroundInactive "240,242,247"
    ini_set "$kdeglobals" Colors:Window ForegroundInactive "100,100,110"
    ini_set "$kdeglobals" Colors:Window BackgroundAlternate "242,244,245"
    ini_set "$kdeglobals" Colors:Button BackgroundNormal "255,255,255"
    ini_set "$kdeglobals" Colors:Button ForegroundNormal "50,50,56"
    ini_set "$kdeglobals" Colors:Button BackgroundInactive "240,242,247"
    ini_set "$kdeglobals" Colors:Button ForegroundInactive "100,100,110"
    ini_set "$kdeglobals" Colors:Tooltip BackgroundNormal "44,44,45"
    ini_set "$kdeglobals" Colors:Tooltip ForegroundNormal "255,255,255"
    ini_set "$kdeglobals" WM activeBackground "245,246,250"
    ini_set "$kdeglobals" WM activeForeground "50,50,56"
    ini_set "$kdeglobals" WM inactiveBackground "242,244,245"
    ini_set "$kdeglobals" WM inactiveForeground "100,100,110"
fi
ini_set "$kdeglobals" Colors:Selection BackgroundNormal "$accent_rgb"
ini_set "$kdeglobals" Colors:Selection ForegroundNormal "255,255,255"
ini_set "$kdeglobals" Colors:Selection BackgroundInactive "$accent_rgb"
ini_set "$kdeglobals" Colors:Selection ForegroundInactive "255,255,255"

# ---------------------------------------------------------------------------
# 6. All apps and future apps: environment, GTK 3/4 CSS, Qt defaults, Firefox
#    and Chromium window buttons. This also tunes the Firefox profile(s).
# ---------------------------------------------------------------------------
bash "$SCRIPT_DIR/65-apply-all-app-buttons.sh" "$backup" || \
    die "Could not apply the all-app window buttons."

info "Cutefish glass theme applied. Backups: $backup"
info "Log out and back in so every application picks up the new environment and dock settings."
