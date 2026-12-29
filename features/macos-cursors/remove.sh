#!/usr/bin/env bash
# Removes the MacOS-Like cursor themes and points Cutefish back at the
# default Cutefish cursor theme.

set -Eeuo pipefail
FEATURE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
CUTERFISH_ROOT=$(cd "$FEATURE_DIR/../.." && pwd -P)
# shellcheck source=../../lib/common.sh
source "$CUTERFISH_ROOT/lib/common.sh"

init_root
TARGET_USER=${SUDO_USER:-${USER:-$(id -un)}}
[[ -n $TARGET_USER && $TARGET_USER != root ]] || TARGET_USER=${CUTERFISH_USER:-$(id -un)}
TARGET_HOME=$(getent passwd "$TARGET_USER" 2>/dev/null | cut -d: -f6 || true)
[[ -n $TARGET_HOME ]] || TARGET_HOME=${HOME:-/root}

for theme in MacOS-Like-Dark MacOS-Like-Light; do
    if [[ -d /usr/share/icons/$theme ]]; then
        info "Removing /usr/share/icons/$theme"
        as_root rm -rf "/usr/share/icons/$theme"
    fi
done

# The guard would put the themes back after an update; forget them.
if [[ -x /usr/local/bin/cuterfish-guard ]]; then
    as_root /usr/local/bin/cuterfish-guard forget /usr/share/icons/MacOS-Like-Dark /usr/share/icons/MacOS-Like-Light >/dev/null 2>&1 || true
fi

conf="$TARGET_HOME/.config/cutefish/services.conf"
if [[ -f $conf ]] && grep -q '^CursorTheme=MacOS-Like-' "$conf"; then
    sed -i 's/^CursorTheme=MacOS-Like-.*/CursorTheme=Cutefish/' "$conf"
    info "Cursor theme set back to Cutefish in $conf"
fi
info "MacOS-Like cursors removed. Log out and back in to see the change."
