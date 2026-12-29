#!/usr/bin/env bash
# Removes Cutefish Study (binary, desktop entry and icon). The build
# directory and the user's notes are left alone.

set -Eeuo pipefail
FEATURE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
CUTERFISH_ROOT=$(cd "$FEATURE_DIR/../.." && pwd -P)
# shellcheck source=../../lib/common.sh
source "$CUTERFISH_ROOT/lib/common.sh"

init_root
paths=(/usr/local/bin/cutefish-study
       /usr/local/share/applications/cutefish-study.desktop
       /usr/local/share/icons/hicolor/256x256/apps/cutefish-study.png
       /usr/local/share/icons/hicolor/128x128/apps/cutefish-study.png
       /usr/local/share/icons/hicolor/64x64/apps/cutefish-study.png
       /usr/local/share/icons/hicolor/scalable/apps/cutefish-study.svg)
if [[ -x /usr/local/bin/cuterfish-guard ]]; then
    as_root /usr/local/bin/cuterfish-guard forget "${paths[@]}" >/dev/null 2>&1 || true
fi
for p in "${paths[@]}"; do as_root rm -f "$p"; done
command -v update-desktop-database >/dev/null 2>&1 && as_root update-desktop-database /usr/local/share/applications >/dev/null 2>&1 || true
info "Cutefish Study removed."
