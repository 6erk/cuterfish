#!/usr/bin/env bash
#
# Feature: Firefox Glass layout.
#
# Copies userChrome.css, userContent.css and the user.js switches into every
# Firefox profile of the user. Does not touch the Firefox account, logins,
# cookies, history or prefs.js. Runs on its own from the glass-theme payload:
#
#   bash features/firefox-glass/install.sh

set -Eeuo pipefail
FEATURE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
CUTERFISH_ROOT=$(cd "$FEATURE_DIR/../.." && pwd -P)
# shellcheck source=../../lib/common.sh
source "$CUTERFISH_ROOT/lib/common.sh"

(( CUTERFISH_DRY_RUN )) && { info "dry run: would apply the Firefox Glass layout to every Firefox profile"; exit 0; }

system_dir="$CUTERFISH_ROOT/features/glass-theme/payload/system"
[[ -f $system_dir/apply-firefox.sh ]] || die "Missing $system_dir/apply-firefox.sh"
ensure_payload_exec "$system_dir"
export CUTEFISH_RUN_TS
export CUTEFISH_ALLOW_ROOT=${CUTERFISH_ALLOW_ROOT:-0}

bash "$system_dir/apply-firefox.sh" "$CUTERFISH_BACKUP_DIR/firefox-glass" || die "The Firefox Glass step failed."
info "Firefox Glass applied. Restart Firefox to load the theme; later theme changes follow the desktop."
