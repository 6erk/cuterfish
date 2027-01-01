#!/usr/bin/env bash
# Removes Drop (binary, data, desktop entry, icons and D-Bus service). The
# user's Drop settings and received files are left alone.

set -Eeuo pipefail
FEATURE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
CUTERFISH_ROOT=$(cd "$FEATURE_DIR/../.." && pwd -P)
# shellcheck source=../../lib/common.sh
source "$CUTERFISH_ROOT/lib/common.sh"

init_root
paths=(/usr/bin/cutefish-drop
       /usr/lib/cutefish-drop
       /usr/share/cutefish-drop
       /usr/share/applications/cutefish-drop.desktop
       /usr/share/icons/hicolor/512x512/apps/cutefish-drop.png
       /usr/share/icons/hicolor/256x256/apps/cutefish-drop-256.png
       /usr/share/dbus-1/services/org.cutefish.Drop.service)
if dpkg-query -W -f='${Status}' cutefish-drop 2>/dev/null | grep -q 'install ok installed'; then
    as_root env DEBIAN_FRONTEND=noninteractive apt-get remove -y cutefish-drop >/dev/null 2>&1 || \
        as_root dpkg -r cutefish-drop >/dev/null 2>&1 || true
    if [[ -x /usr/local/bin/cuterfish-guard ]]; then
        as_root /usr/local/bin/cuterfish-guard forget "${paths[@]}" >/dev/null 2>&1 || true
    fi
    info "Drop package removed."
    exit 0
fi
if [[ -x /usr/local/bin/cuterfish-guard ]]; then
    as_root /usr/local/bin/cuterfish-guard forget "${paths[@]}" >/dev/null 2>&1 || true
fi
for p in "${paths[@]}"; do as_root rm -rf "$p"; done
command -v update-desktop-database >/dev/null 2>&1 && as_root update-desktop-database /usr/share/applications >/dev/null 2>&1 || true
info "Drop removed."
