#!/usr/bin/env bash
# Removes Apple Color Emoji and its fontconfig rule. Leaves the cached download
# in the work directory alone.

set -Eeuo pipefail
FEATURE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
CUTERFISH_ROOT=$(cd "$FEATURE_DIR/../.." && pwd -P)
# shellcheck source=../../lib/common.sh
source "$CUTERFISH_ROOT/lib/common.sh"

init_root
paths=(/usr/share/fonts/truetype/apple-emoji/AppleColorEmoji.ttf
       /etc/fonts/conf.d/65-apple-color-emoji.conf
       /etc/fonts/conf.d/60-apple-color-emoji.conf)
if [[ -x /usr/local/bin/cuterfish-guard ]]; then
    as_root /usr/local/bin/cuterfish-guard forget "${paths[@]}" >/dev/null 2>&1 || true
fi
for p in "${paths[@]}"; do as_root rm -f "$p"; done
as_root rmdir /usr/share/fonts/truetype/apple-emoji 2>/dev/null || true
if command -v fc-cache >/dev/null 2>&1; then
    as_root fc-cache -f >/dev/null 2>&1 || true
fi
info "Apple emojis removed."
