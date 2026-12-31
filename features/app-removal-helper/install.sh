#!/usr/bin/env bash
#
# Feature: Launchpad app removal helper.
#
# Installs /usr/local/bin/cutefish-uninstall-app and the narrow sudoers rule
# that lets the Launchpad's "Delete App" and "Delete Multiple" actions remove
# a user application (never a critical system package).
#
# Works on its own:  bash features/app-removal-helper/install.sh

set -Eeuo pipefail
FEATURE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
CUTERFISH_ROOT=$(cd "$FEATURE_DIR/../.." && pwd -P)
# shellcheck source=../../lib/common.sh
source "$CUTERFISH_ROOT/lib/common.sh"

(( CUTERFISH_DRY_RUN )) && { info "dry run: would install the Launchpad app removal helper"; exit 0; }

WORKDIR=$CUTERFISH_WORKDIR
mkdir -p "$WORKDIR"
init_root

install_app_removal_helper() {
    local helper="$FEATURE_DIR/payload/cutefish-uninstall-app"
    if [[ ! -f $helper ]]; then
        warn "Missing $helper: the Launchpad's Delete App action will not work."
        return 0
    fi
    info "Installing the Launchpad app removal helper"
    as_root install -Dm755 "$helper" /usr/local/bin/cutefish-uninstall-app
    local rule="$WORKDIR/cutefish-uninstall-app.sudoers"
    # One app id, or a comma-separated batch for Launchpad bulk delete: the
    # batch is one argument, and the helper validates every id itself.  Use a
    # wildcard for the argument so ids with spaces, parentheses or commas do
    # not fall back to a password prompt; the helper only accepts
    # --root-delete and only builds plans from root-owned desktop entries.
    printf '%s\n' 'ALL ALL=(root) NOPASSWD: /usr/local/bin/cutefish-uninstall-app --root-delete *' > "$rule"
    if command -v visudo >/dev/null 2>&1 && ! visudo -cf "$rule" >/dev/null 2>&1; then
        warn "The sudoers rule for cutefish-uninstall-app did not validate; system-wide apps will need a password prompt."
        return 0
    fi
    as_root install -Dm440 "$rule" /etc/sudoers.d/cutefish-uninstall-app
}

install_app_removal_helper || die "The Launchpad app removal helper could not be installed."
if [[ -x /usr/local/bin/cuterfish-guard ]]; then
    as_root cuterfish-guard snapshot /usr/local/bin/cutefish-uninstall-app /etc/sudoers.d/cutefish-uninstall-app >/dev/null 2>&1 || true
fi
info "App removal helper installed."
