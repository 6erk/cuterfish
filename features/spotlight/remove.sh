#!/usr/bin/env bash
# Removes the Spotlight addon: rebuilds the compositor without it and installs
# that build again. Needs the desktop feature's work directory.

set -Eeuo pipefail
FEATURE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
CUTERFISH_ROOT=$(cd "$FEATURE_DIR/../.." && pwd -P)
# shellcheck source=../../lib/common.sh
source "$CUTERFISH_ROOT/lib/common.sh"

if dpkg-query -W -f='${Status}' cutefish-compositor 2>/dev/null | grep -q 'install ok installed'; then
    info "Spotlight is part of the pre-built cutefish-compositor Debian package; it is not rebuilt or switched off."
    info "To drop Spotlight on Debian 13, rebuild from source with ./install.sh --from-source."
    exit 0
fi

WORKDIR=$CUTERFISH_WORKDIR
src="$WORKDIR/cutefish-compositor"
bld="$WORKDIR/build/cutefish-compositor"
if [[ ! -f $src/CMakeLists.txt || ! -f $bld/CMakeCache.txt ]]; then
    warn "The compositor build was not found in $bld."
    warn "Run ./install.sh --features desktop (without spotlight) to rebuild the compositor without Spotlight."
    exit 1
fi
grep -q 'CUTEFISH_SPOTLIGHT' "$src/CMakeLists.txt" || \
    die "The compositor source in $src is too old to switch Spotlight off. Re-run the desktop feature."

work_tmpdir "$WORKDIR"
JOBS=$(default_jobs)
info "Switching Spotlight off in the compositor build ($bld) with $JOBS job(s)"
cmake -S "$src" -B "$bld" -DCUTEFISH_SPOTLIGHT=OFF >/dev/null || die "CMake configure failed for the compositor."
run_low_priority cmake --build "$bld" --target cutefish-compositor --parallel "$JOBS" || die "The compositor build without Spotlight failed."

init_root
as_root install -Dm755 "$bld/cutefish-compositor" /usr/bin/cutefish-compositor || \
    die "Installing the compositor failed."
if [[ -x /usr/local/bin/cuterfish-guard ]]; then
    as_root /usr/local/bin/cuterfish-guard snapshot /usr/bin/cutefish-compositor || true
fi
info "Spotlight removed. Log out and back in to see the change."
