#!/usr/bin/env bash
# Removes the Firefox Glass files from every Firefox profile of the user.

set -Eeuo pipefail
FEATURE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
CUTERFISH_ROOT=$(cd "$FEATURE_DIR/../.." && pwd -P)
# shellcheck source=../../lib/common.sh
source "$CUTERFISH_ROOT/lib/common.sh"

TARGET_USER=${SUDO_USER:-${USER:-$(id -un)}}
TARGET_HOME=$(getent passwd "$TARGET_USER" 2>/dev/null | cut -d: -f6 || true)
[[ -n $TARGET_HOME ]] || TARGET_HOME=$HOME

found=0
for profile in "$TARGET_HOME"/.mozilla/firefox/* "$TARGET_HOME"/.config/mozilla/firefox/* "$TARGET_HOME"/snap/firefox/common/.mozilla/firefox/*; do
    [[ -d $profile/chrome ]] || continue
    for f in userChrome.css userContent.css user.js; do
        if [[ -f $profile/chrome/$f || -f $profile/$f ]]; then
            rm -f "$profile/chrome/$f" "$profile/$f"
            found=1
        fi
    done
    rmdir "$profile/chrome" 2>/dev/null || true
done
if (( found )); then
    info "Firefox Glass files removed. Restart Firefox to see the default look."
else
    info "No Firefox Glass files found."
fi
