#!/usr/bin/env bash
#
# Feature: Cutefish glass theme.
#
# Applies the Cutefish glass look to the Cutefish apps, GTK 3 and GTK 4 apps,
# Qt and KDE apps (Kvantum), the window buttons and Firefox, and installs the
# SDDM Liquid Glass login theme (unless the MacShell login screen replaces
# SDDM in the same run).
#
# Works on its own:  bash features/glass-theme/install.sh

set -Eeuo pipefail
FEATURE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
CUTERFISH_ROOT=$(cd "$FEATURE_DIR/../.." && pwd -P)
# shellcheck source=../../lib/common.sh
source "$CUTERFISH_ROOT/lib/common.sh"

(( CUTERFISH_DRY_RUN )) && { info "dry run: would apply the Cutefish glass theme (apps, GTK, Kvantum, Firefox, SDDM)"; exit 0; }

system_dir="$FEATURE_DIR/payload/system"
[[ -f $system_dir/60-apply-theme.sh ]] || die "Missing theme payload: $system_dir"
ensure_payload_exec "$system_dir"
export CUTEFISH_RUN_TS
export CUTEFISH_ALLOW_ROOT=${CUTERFISH_ALLOW_ROOT:-0}

info "Applying the Cutefish glass theme (Cutefish apps, GTK 3/4, Kvantum, window buttons, Firefox)"
bash "$system_dir/60-apply-theme.sh" || die "The theme setup failed (see the output above)."

if [[ " $CUTERFISH_INSTALLED_FEATURES " == *" macshell-greeter "* ]]; then
    info "The MacShell login screen is part of this run; SDDM stays as it is."
elif command -v sddm >/dev/null 2>&1 || [[ -d $system_dir/sddm ]]; then
    info "Installing the SDDM Liquid Glass login theme"
    bash "$system_dir/71-install-sddm-liquid-glass.sh" || warn "The SDDM theme step failed; SDDM keeps its current theme."
else
    info "SDDM is not installed; the SDDM theme step was skipped."
fi

info "Glass theme applied. Log out and back in to see it in every app."
