#!/usr/bin/env bash
# Removes the update guard: timer, hooks, the guard binary and its store.
# Protected files that are still in place stay as they are.

set -Eeuo pipefail
FEATURE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
CUTERFISH_ROOT=$(cd "$FEATURE_DIR/../.." && pwd -P)
# shellcheck source=../../lib/common.sh
source "$CUTERFISH_ROOT/lib/common.sh"

init_root
info "Removing the update guard"
if command -v systemctl >/dev/null 2>&1; then
    as_root systemctl disable --now cuterfish-guard.timer >/dev/null 2>&1 || true
fi
as_root rm -f /etc/systemd/system/cuterfish-guard.service /etc/systemd/system/cuterfish-guard.timer \
    /etc/apt/apt.conf.d/99-cuterfish-guard /etc/pacman.d/hooks/90-cuterfish-guard.hook \
    /usr/local/bin/cuterfish-guard
if command -v systemctl >/dev/null 2>&1; then
    as_root systemctl daemon-reload >/dev/null 2>&1 || true
fi
as_root rm -rf /usr/local/share/cuterfish-guard
info "Update guard removed. System updates can replace the Cuterfish files from now on."
