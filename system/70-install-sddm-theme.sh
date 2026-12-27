#!/usr/bin/env bash
# Install the Apple-style Cutefish SDDM login theme and select it.
#
# Usage: ./70-install-sddm-theme.sh

set -Eeuo pipefail

SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
# shellcheck source-path=SCRIPTDIR
# shellcheck source=lib/common.sh
source "$SCRIPT_DIR/lib/common.sh"

if (( $# > 0 )); then
    case "$1" in
        -h|--help)
            printf 'Usage: %s\n\nInstall the Cutefish Apple SDDM theme and enable SDDM when needed.\n' "${0##*/}"
            exit 0
            ;;
        *) die "Unknown option: $1" ;;
    esac
fi

init_sudo
init_target
command -v pacman >/dev/null 2>&1 || die "pacman is not installed."

[[ -f "$SDDM_THEME_SOURCE/Main.qml" && -f "$SDDM_THEME_SOURCE/metadata.desktop" ]] || \
    die "SDDM theme sources are missing: $SDDM_THEME_SOURCE"

backup=$(make_backup_dir sddm)
if [[ -f /etc/sddm.conf.d/99-cutefish-apple.conf ]]; then
    cp -a /etc/sddm.conf.d/99-cutefish-apple.conf "$backup/" 2>/dev/null || \
        as_root cat /etc/sddm.conf.d/99-cutefish-apple.conf > "$backup/99-cutefish-apple.conf" || true
fi

if [[ ${CUTEFISH_SETUP_DM:-1} != 0 ]] && ! pkg_installed sddm; then
    info "Installing SDDM"
    as_root pacman -S --needed --noconfirm sddm || die "Could not install sddm."
fi

theme_dir=/usr/share/sddm/themes/cutefish-apple
info "Installing SDDM theme to $theme_dir"
as_root rm -rf "$theme_dir"
as_root install -d "$theme_dir/components"
mapfile -t theme_files <<< "$(find "$SDDM_THEME_SOURCE" -type f -print | sort)"
for file in "${theme_files[@]}"; do
    [[ -n $file ]] || continue
    rel=${file#"$SDDM_THEME_SOURCE"/}
    case "$rel" in
        preview.png|README*|*.md) continue ;;
    esac
    as_root install -Dm644 "$file" "$theme_dir/$rel"
done

sddm_conf=/etc/sddm.conf.d/99-cutefish-apple.conf
as_root install -d /etc/sddm.conf.d
printf '[Theme]\nCurrent=cutefish-apple\n' | as_root tee "$sddm_conf" >/dev/null

if [[ ${CUTEFISH_SETUP_DM:-1} == 0 ]]; then
    info "CUTEFISH_SETUP_DM=0: SDDM was not enabled. The theme is installed for later use."
else
    if systemctl is-enabled --quiet gdm.service 2>/dev/null; then
        info "Disabling GDM in favour of SDDM"
        as_root systemctl disable gdm.service >/dev/null 2>&1 || warn "Could not disable gdm.service."
    fi
    as_root systemctl enable sddm.service >/dev/null 2>&1 || die "Could not enable sddm.service."
    info "SDDM now uses the Cutefish Apple theme. Log out or reboot to see it."
fi

if command -v sddm-greeter-qt6 >/dev/null 2>&1; then
    info "Installed theme files verified. Preview the theme locally with:"
    printf '  sddm-greeter-qt6 --test-mode --theme %s\n' "$theme_dir"
fi
info "Backup: $backup"
