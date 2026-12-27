#!/usr/bin/env bash
# Apply all Cutefish 1.0 enhancements to an existing CachyOS/Arch install:
#   50  back up and remove GNOME, switch GDM to SDDM
#   60  apply the Cutefish glass theme to Cutefish, GTK, Qt/KDE and Firefox
#   65  give every app and future app the Cutefish window buttons (60 calls it)
#   71  install the Liquid Glass SDDM login theme
#
# Usage: ./apply-system.sh [--skip-gnome] [--skip-theme] [--skip-sddm] [--no-dm] [--dry-run]

set -Eeuo pipefail

SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
RUN_GNOME=1
RUN_THEME=1
RUN_SDDM=1
DRY_RUN=0
: "${CUTEFISH_SETUP_DM:=1}"

usage() {
    cat <<EOF
Usage: ${0##*/} [options]

Options:
  --skip-gnome   Do not remove GNOME or switch the display manager.
  --skip-theme   Do not apply the Cutefish/GTK/Qt/KDE/Firefox theme.
  --skip-sddm    Do not install the Cutefish Liquid Glass SDDM theme.
  --no-dm        Do not install or enable SDDM (theme and settings still apply;
                 GNOME cleanup still disables GDM).
  --dry-run      Show the GNOME packages that would be removed; change nothing.
  -h, --help     Show this help.

Run as your normal user. The scripts call sudo where /usr or pacman changes
are needed. Backups go to ~/.local/share/cutefish-enhancements/backups/.
EOF
}

while (( $# > 0 )); do
    case "$1" in
        --skip-gnome) RUN_GNOME=0 ;;
        --skip-theme) RUN_THEME=0 ;;
        --skip-sddm)  RUN_SDDM=0 ;;
        --no-dm)      CUTEFISH_SETUP_DM=0 ;;
        --dry-run)    DRY_RUN=1 ;;
        -h|--help)    usage; exit 0 ;;
        *) printf 'error: unknown option: %s\n' "$1" >&2; usage >&2; exit 2 ;;
    esac
    shift
done

export CUTEFISH_SETUP_DM
export CUTEFISH_RUN_TS=${CUTEFISH_RUN_TS:-$(date +%Y%m%d-%H%M%S)}

if (( DRY_RUN )); then
    printf '==> Dry run: only listing GNOME removal candidates\n'
    bash "$SCRIPT_DIR/50-remove-gnome.sh" --dry-run
    printf '==> Dry run: theme and SDDM steps were not run\n'
    exit 0
fi

if (( RUN_GNOME )); then
    bash "$SCRIPT_DIR/50-remove-gnome.sh"
fi
if (( RUN_THEME )); then
    bash "$SCRIPT_DIR/60-apply-theme.sh"
fi
if (( RUN_SDDM )); then
    bash "$SCRIPT_DIR/71-install-sddm-liquid-glass.sh"
fi

printf '\n==> All requested Cutefish enhancements are applied.\n'
printf '    Reboot to use the new login theme and dock settings.\n'
printf '    Backups: %s/.local/share/cutefish-enhancements/backups/%s\n' "$HOME" "$CUTEFISH_RUN_TS"
