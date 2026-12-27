#!/usr/bin/env bash
# Remove GNOME packages and settings from a CachyOS/Arch Cutefish install.
# Everything is backed up first. Shared GTK/GLib/runtime packages stay.
#
# Usage: ./50-remove-gnome.sh [--dry-run]

set -Eeuo pipefail

SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
# shellcheck source-path=SCRIPTDIR
# shellcheck source=lib/common.sh
source "$SCRIPT_DIR/lib/common.sh"

DRY_RUN=0
while (( $# > 0 )); do
    case "$1" in
        --dry-run) DRY_RUN=1 ;;
        -h|--help)
            printf 'Usage: %s [--dry-run]\n\nBack up GNOME settings and packages, remove GNOME, and switch GDM to SDDM.\n' "${0##*/}"
            exit 0
            ;;
        *) die "Unknown option: $1" ;;
    esac
    shift
done

init_sudo
init_target

command -v pacman >/dev/null 2>&1 || die "pacman is not installed."
command -v systemctl >/dev/null 2>&1 || die "systemctl is not installed."

# Packages that are shared with GTK, portals, keyrings or the desktop runtime.
# They stay even if a GNOME package listed them as a dependency.
is_keep_package() {
    case "$1" in
        gnome-keyring|gnome-keyring-*|gcr|gcr-4|gcr-3|libsecret|libsecret-*)
            return 0 ;;
        gvfs|gvfs-*|gnome-menus|gnome-online-accounts|evolution-data-server)
            return 0 ;;
        gnome-desktop|gnome-desktop-*|gnome-bluetooth|gnome-bluetooth-*)
            return 0 ;;
        libgnomekbd|libgweather|libgweather-*|libgdata)
            return 0 ;;
        dconf|dconf-cli|dconf-devel|gsettings-desktop-schemas)
            return 0 ;;
        gtk2|gtk3|gtk4|gtk-update-icon-cache|glib2|glibc)
            return 0 ;;
        xdg-desktop-portal|xdg-desktop-portal-gtk|xdg-desktop-portal-cutefish|xdg-user-dirs|xdg-user-dirs-gtk)
            return 0 ;;
        adwaita-icon-theme|adwaita-icon-theme-legacy|adwaita-cursors|hicolor-icon-theme)
            return 0 ;;
        *) return 1 ;;
    esac
}

# GNOME groups from the sync database, intersected with installed packages.
declare -a candidates=()
declare -A seen=()
add_candidate() {
    local pkg=$1
    [[ -n $pkg ]] || return 0
    [[ -n ${seen[$pkg]:-} ]] && return 0
    seen[$pkg]=1
    is_keep_package "$pkg" && return 0
    pkg_installed "$pkg" || return 0
    candidates+=("$pkg")
}

mapfile -t group_pkgs <<< "$(pacman -Sg gnome gnome-extra 2>/dev/null | awk 'NF >= 2 { print $2 }' | sort -u || true)"
for pkg in "${group_pkgs[@]}"; do
    add_candidate "$pkg"
done

explicit=(
    gdm gnome-shell gnome-shell-extensions gnome-classic gnome-session gnome-session-properties
    gnome-control-center gnome-settings-daemon gnome-tour gnome-remote-desktop
    gnome-themes-extra gnome-themes-standard gnome-icon-theme gnome-icon-theme-symbolic
    gnome-backgrounds gnome-shell-theme gnome-common gnome-devel-docs gnome-user-docs gnome-user-share
    nautilus eog evince gedit gnome-terminal gnome-console gnome-text-editor
    gnome-calculator gnome-calendar gnome-clocks gnome-weather gnome-maps gnome-contacts
    gnome-music gnome-photos gnome-characters gnome-disk-utility gnome-font-viewer gnome-logs
    gnome-system-monitor gnome-connections gnome-boxes gnome-calls gnome-screenshot
    gnome-software gnome-software-packagekit-plugin gnome-tweaks gnome-2048 gnome-chess
    mutter gnome-shell-extensions-common xdg-desktop-portal-gnome
)
for pkg in "${explicit[@]}"; do
    add_candidate "$pkg"
done

if ((${#candidates[@]} == 0)); then
    info "No removable GNOME packages are installed."
fi

if (( DRY_RUN )); then
    info "Dry run: GNOME packages that would be removed (${#candidates[@]}):"
    if ((${#candidates[@]} > 0)); then
        printf '  %s\n' "${candidates[@]}"
    fi
    if [[ ${CUTEFISH_SETUP_DM:-1} == 0 ]]; then
        info "Dry run: GDM would be disabled; SDDM would not be enabled (CUTEFISH_SETUP_DM=0)."
    else
        info "Dry run: GDM would be disabled and SDDM enabled."
    fi
    info "Dry run: no files were changed."
    exit 0
fi

# ---------------------------------------------------------------------------
# 1. Back up user GNOME files and most of the GNOME state.
# ---------------------------------------------------------------------------
backup=$(make_backup_dir gnome)
user_backup="$backup/user"
system_backup="$backup/system"
mkdir -p "$user_backup" "$system_backup"

info "Backing up GNOME files and package list to $backup"
pacman -Qq > "$backup/pacman-installed-before.txt"
if ((${#candidates[@]} > 0)); then
    pacman -Qi "${candidates[@]}" > "$backup/gnome-packages.txt" 2>/dev/null || true
fi
{
    printf 'user=%s\n' "$TARGET_USER"
    printf 'date=%s\n' "$(date -Is)"
    printf 'enabled-gdm=%s\n' "$(systemctl is-enabled gdm.service 2>/dev/null || true)"
    printf 'default-target=%s\n' "$(systemctl get-default 2>/dev/null || true)"
} > "$backup/system-state.txt"

shopt -s nullglob
backup_items=(
    "$TARGET_HOME"/.config/gnome-*
    "$TARGET_HOME"/.config/dconf
    "$TARGET_HOME"/.config/goa-1.0
    "$TARGET_HOME"/.config/evolution
    "$TARGET_HOME"/.config/autostart
    "$TARGET_HOME"/.config/gtk-3.0
    "$TARGET_HOME"/.config/gtk-4.0
    "$TARGET_HOME"/.local/share/gnome-*
    "$TARGET_HOME"/.local/share/extensions
    "$TARGET_HOME"/.local/share/goa-1.0
    "$TARGET_HOME"/.local/share/evolution
    "$TARGET_HOME"/.cache/gnome-*
    "$TARGET_HOME"/.gnome
    "$TARGET_HOME"/.gnome2
    "$TARGET_HOME"/.gnome2_private
)
shopt -u nullglob
for item in "${backup_items[@]}"; do
    backup_path "$item" "$user_backup"
done

if command -v dconf >/dev/null 2>&1; then
    dconf dump /org/gnome/ > "$user_backup/org.gnome.dconf.ini" 2>/dev/null || true
fi

if [[ -d /etc/gdm ]]; then
    as_root cp -a /etc/gdm "$system_backup/etc-gdm"
fi
if [[ -d /var/lib/gdm ]]; then
    as_root find /var/lib/gdm -maxdepth 3 -type f -printf '%p\n' 2>/dev/null | sort > "$backup/gdm-state-files.txt" || true
fi
shopt -s nullglob
sys_autostart=(/etc/xdg/autostart/gnome-*)
shopt -u nullglob
if ((${#sys_autostart[@]} > 0)); then
    for f in "${sys_autostart[@]}"; do
        as_root cp -a "$f" "$system_backup/" 2>/dev/null || true
    done
fi
as_root chown -R "$TARGET_USER:$TARGET_GROUP" "$system_backup" 2>/dev/null || true

# ---------------------------------------------------------------------------
# 2. Remove GNOME packages. Keep shared runtime packages, never use --nodeps.
# ---------------------------------------------------------------------------
remove_log="$backup/pacman-remove.log"
declare -a remaining=("${candidates[@]}")
declare -a removed=()
for _pass in 1 2 3 4; do
    ((${#remaining[@]} == 0)) && break
    declare -a next=()
    for pkg in "${remaining[@]}"; do
        if as_root pacman -R --noconfirm "$pkg" >>"$remove_log" 2>&1; then
            removed+=("$pkg")
        else
            next+=("$pkg")
        fi
    done
    remaining=("${next[@]}")
done

# Remove now-unused dependencies, but never a protected package.
for _pass in 1 2; do
    orphans=()
    while IFS= read -r pkg; do
        [[ -n $pkg ]] && orphans+=("$pkg")
    done <<< "$(pacman -Qdtq 2>/dev/null || true)"
    ((${#orphans[@]} == 0)) && break
    for pkg in "${orphans[@]}"; do
        is_keep_package "$pkg" && continue
        as_root pacman -R --noconfirm "$pkg" >>"$remove_log" 2>&1 || true
    done
done

if ((${#removed[@]} > 0)); then
    printf '%s\n' "${removed[@]}" > "$backup/removed-packages.txt"
fi
if ((${#remaining[@]} > 0)); then
    printf '%s\n' "${remaining[@]}" > "$backup/remaining-packages.txt"
    warn "Some GNOME packages were kept because another installed package needs them:"
    printf '  %s\n' "${remaining[@]}" >&2
fi

# ---------------------------------------------------------------------------
# 3. Clean user GNOME traces that are not shared runtime configuration.
# ---------------------------------------------------------------------------
shopt -s nullglob
user_remove=(
    "$TARGET_HOME"/.config/gnome-shell
    "$TARGET_HOME"/.config/gnome-session
    "$TARGET_HOME"/.config/gnome-settings-daemon
    "$TARGET_HOME"/.config/goa-1.0
    "$TARGET_HOME"/.local/share/gnome-shell
    "$TARGET_HOME"/.local/share/gnome-settings-daemon
    "$TARGET_HOME"/.local/share/gnome-session
    "$TARGET_HOME"/.local/share/extensions
    "$TARGET_HOME"/.local/share/goa-1.0
    "$TARGET_HOME"/.cache/gnome-shell
    "$TARGET_HOME"/.gnome
    "$TARGET_HOME"/.gnome2
    "$TARGET_HOME"/.gnome2_private
    "$TARGET_HOME"/.config/autostart/gnome-shell*
    "$TARGET_HOME"/.config/autostart/gnome-session*
    "$TARGET_HOME"/.config/autostart/gnome-settings-daemon*
    "$TARGET_HOME"/.config/autostart/gnome-tour*
)
shopt -u nullglob
for item in "${user_remove[@]}"; do
    [[ -e $item || -L $item ]] && rm -rf -- "$item"
done

if command -v dconf >/dev/null 2>&1; then
    dconf reset -f /org/gnome/ 2>/dev/null || warn "Could not reset dconf /org/gnome/ now; the backup has the old values."
fi

# ---------------------------------------------------------------------------
# 4. Disable GDM, remove its leftovers, and enable SDDM.
# ---------------------------------------------------------------------------
if systemctl is-enabled --quiet gdm.service 2>/dev/null; then
    info "Disabling GDM"
    as_root systemctl disable gdm.service >/dev/null 2>&1 || warn "Could not disable gdm.service."
fi
if [[ -L /etc/systemd/system/display-manager.service ]]; then
    dm_target=$(readlink -f /etc/systemd/system/display-manager.service || true)
    if [[ $dm_target == */gdm.service ]]; then
        as_root rm -f /etc/systemd/system/display-manager.service
    fi
fi
if [[ -d /etc/gdm || -d /var/lib/gdm ]]; then
    as_root rm -rf /etc/gdm /var/lib/gdm
fi
# Remove GNOME session autostart entries, but keep gnome-keyring's daemons:
# Cutefish and other non-GNOME sessions still use them to unlock secrets.
is_removable_autostart() {
    case "${1##*/}" in
        gnome-keyring-*) return 1 ;;
        gnome-*|org.gnome.*) return 0 ;;
        *) return 1 ;;
    esac
}
shopt -s nullglob
sys_left=(/etc/xdg/autostart/gnome-* /etc/xdg/autostart/org.gnome.*)
shopt -u nullglob
declare -a sys_remove_left=()
for f in "${sys_left[@]}"; do
    if is_removable_autostart "$f"; then
        sys_remove_left+=("$f")
    fi
done
if ((${#sys_remove_left[@]} > 0)); then
    as_root rm -f -- "${sys_remove_left[@]}"
fi

if [[ ${CUTEFISH_SETUP_DM:-1} == 0 ]]; then
    info "CUTEFISH_SETUP_DM=0: SDDM was not enabled."
else
    if ! pkg_installed sddm; then
        info "Installing SDDM"
        as_root pacman -S --needed --noconfirm sddm || die "Could not install sddm."
    fi
    as_root systemctl enable sddm.service >/dev/null 2>&1 || die "Could not enable sddm.service."
    info "SDDM is enabled for the next login. Run 71-install-sddm-liquid-glass.sh to install the login theme."
fi

info "GNOME removal finished. Removed ${#removed[@]} package(s)."
info "Backup: $backup"
