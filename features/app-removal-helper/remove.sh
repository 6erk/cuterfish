#!/usr/bin/env bash
# Removes the Launchpad app removal helper and its sudoers rule.

set -Eeuo pipefail
FEATURE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
CUTERFISH_ROOT=$(cd "$FEATURE_DIR/../.." && pwd -P)
# shellcheck source=../../lib/common.sh
source "$CUTERFISH_ROOT/lib/common.sh"

init_root
as_root rm -f /usr/local/bin/cutefish-uninstall-app /etc/sudoers.d/cutefish-uninstall-app
if [[ -x /usr/local/bin/cuterfish-guard ]]; then
    as_root /usr/local/bin/cuterfish-guard forget /usr/local/bin/cutefish-uninstall-app /etc/sudoers.d/cutefish-uninstall-app >/dev/null 2>&1 || true
fi
info "App removal helper removed."
