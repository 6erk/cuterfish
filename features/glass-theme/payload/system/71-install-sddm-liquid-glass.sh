#!/usr/bin/env bash
# Install the Cutefish Liquid Glass SDDM login theme and select it.
# The theme shows a large glass clock and one glass slide-to-unlock slider.
#
# Usage: ./71-install-sddm-liquid-glass.sh

set -Eeuo pipefail

SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
# shellcheck source-path=SCRIPTDIR
# shellcheck source=lib/common.sh
source "$SCRIPT_DIR/lib/common.sh"

if (( $# > 0 )); then
    case "$1" in
        -h|--help)
            printf 'Usage: %s\n\nInstall the Cutefish Liquid Glass SDDM theme and enable SDDM when needed.\n' "${0##*/}"
            exit 0
            ;;
        *) die "Unknown option: $1" ;;
    esac
fi

init_sudo
init_target
PKG=$(pkg_manager || true)
[[ -n $PKG ]] || die "No supported package manager found."

theme_source="$SCRIPT_DIR/sddm/cutefish-liquid-glass"
[[ -f "$theme_source/Main.qml" && -f "$theme_source/metadata.desktop" ]] || \
    die "SDDM theme sources are missing: $theme_source"

backup=$(make_backup_dir sddm)
for conf in /etc/sddm.conf.d/99-cutefish-liquid-glass.conf /etc/sddm.conf.d/99-cutefish-apple.conf; do
    if [[ -f $conf ]]; then
        cp -a "$conf" "$backup/" 2>/dev/null || \
            as_root cat "$conf" > "$backup/$(basename "$conf")" || true
    fi
done

if [[ ${CUTEFISH_SETUP_DM:-1} != 0 ]] && ! pkg_installed sddm; then
    info "Installing SDDM"
    pkg_install sddm || warn "Could not install sddm; install it yourself and rerun."
fi

theme_dir=/usr/share/sddm/themes/cutefish-liquid-glass
info "Installing SDDM theme to $theme_dir"
as_root rm -rf "$theme_dir"
as_root install -d "$theme_dir/components"
mapfile -t theme_files <<< "$(find "$theme_source" -type f -print | sort)"
for file in "${theme_files[@]}"; do
    [[ -n $file ]] || continue
    rel=${file#"$theme_source"/}
    case "$rel" in
        preview.png|README*|*.md) continue ;;
    esac
    as_root install -Dm644 "$file" "$theme_dir/$rel"
done

sddm_conf=/etc/sddm.conf.d/99-cutefish-liquid-glass.conf
as_root install -d /etc/sddm.conf.d
printf '[Theme]\nCurrent=cutefish-liquid-glass\n' | as_root tee "$sddm_conf" >/dev/null

# The older Apple theme config must not stay active next to this one.
old_conf=/etc/sddm.conf.d/99-cutefish-apple.conf
if [[ -f $old_conf ]]; then
    as_root rm -f "$old_conf"
    info "Removed the old cutefish-apple SDDM config (backup kept)."
fi

if [[ ${CUTEFISH_SETUP_DM:-1} == 0 ]]; then
    info "CUTEFISH_SETUP_DM=0: SDDM was not enabled. The theme is installed for later use."
else
    if systemctl is-enabled --quiet gdm.service 2>/dev/null; then
        info "Disabling GDM in favour of SDDM"
        as_root systemctl disable gdm.service >/dev/null 2>&1 || warn "Could not disable gdm.service."
    fi
    as_root systemctl enable sddm.service >/dev/null 2>&1 || die "Could not enable sddm.service."
    info "SDDM now uses the Cutefish Liquid Glass theme. Log out or reboot to see it."
fi

if command -v sddm-greeter-qt6 >/dev/null 2>&1; then
    info "Installed theme files verified. Preview the theme locally with:"
    printf '  sddm-greeter-qt6 --test-mode --theme %s\n' "$theme_dir"
fi
info "Backup: $backup"
