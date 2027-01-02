#!/usr/bin/env bash
#
# Feature: Spotlight, the Cuterfish search overlay (Meta+Space).
#
# Spotlight is a Cuterfish original feature, not part of upstream Cutefish:
# it lives in the Cuterfish sources of cutefish-compositor. This addon
# rebuilds the desktop feature's compositor build with it switched on and
# installs the compositor again. Desktop runs that also select Spotlight
# already build it in, so this script then only verifies and installs.
#
# Works on its own:  bash features/spotlight/install.sh
# Needs the desktop feature's work directory (default ~/cuterfish-build).

set -Eeuo pipefail
FEATURE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
CUTERFISH_ROOT=$(cd "$FEATURE_DIR/../.." && pwd -P)
# shellcheck source=../../lib/common.sh
source "$CUTERFISH_ROOT/lib/common.sh"

if (( CUTERFISH_DRY_RUN )); then
    if prebuilt_enabled; then
        info "dry run: Spotlight is included in the pre-built cutefish-compositor package; nothing to build"
    else
        info "dry run: would build the compositor with the Spotlight addon into /usr/bin/cutefish-compositor"
    fi
    exit 0
fi

# Debian 13: the pre-built cutefish-compositor package already includes Spotlight.
if prebuilt_enabled; then
    if dpkg-query -W -f='${Status}' cutefish-compositor 2>/dev/null | grep -q 'install ok installed'; then
        info "Spotlight is included in the pre-built cutefish-compositor package; nothing to build."
        info "Press Meta+Space after the next login, or call org.cutefish.Spotlight."
        exit 0
    fi
    prebuilt_dir=$(prebuilt_ensure full)
    init_root
    prebuilt_install "$prebuilt_dir" full
    info "Spotlight installed with the pre-built cutefish-compositor package: press Meta+Space after the next login."
    exit 0
fi

WORKDIR=$CUTERFISH_WORKDIR
src="$WORKDIR/cutefish-compositor"
bld="$WORKDIR/build/cutefish-compositor"
[[ -f $src/CMakeLists.txt ]] || \
    die "No compositor source in $src. Install the desktop feature first (./install.sh --features desktop,spotlight), then run this feature again."
[[ -f $bld/CMakeCache.txt ]] || \
    die "No compositor build in $bld. Install the desktop feature first (./install.sh --features desktop,spotlight), then run this feature again."
grep -q 'CUTEFISH_SPOTLIGHT' "$src/CMakeLists.txt" || \
    die "The compositor source in $src is too old for Spotlight. Re-run ./install.sh --features desktop,spotlight."

work_tmpdir "$WORKDIR"
JOBS=$(default_jobs)
info "Switching Spotlight on in the compositor build ($bld) with $JOBS job(s)"
cmake -S "$src" -B "$bld" -DCUTEFISH_SPOTLIGHT=ON >/dev/null || die "CMake configure failed for the compositor."
run_low_priority cmake --build "$bld" --target cutefish-compositor --parallel "$JOBS" || die "The compositor build with Spotlight failed."

init_root
as_root install -Dm755 "$bld/cutefish-compositor" /usr/bin/cutefish-compositor || \
    die "Installing the compositor failed."
if [[ -x /usr/local/bin/cuterfish-guard ]]; then
    as_root /usr/local/bin/cuterfish-guard snapshot /usr/bin/cutefish-compositor || true
fi
info "Spotlight installed: press Meta+Space after the next login, or call org.cutefish.Spotlight."
