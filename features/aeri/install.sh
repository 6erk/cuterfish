#!/usr/bin/env bash
#
# Feature: Cutefish Aeri, the YouTube Music player (a ytm-rs fork with the
# Cutefish look, dark and light themes that follow Cutefish).
#
# Builds the Rust project with cargo and installs it into /usr/local as
# `cutefish-aeri`. Source lookup, in order:
#   1. $CUTEFISH_AERI_SRC
#   2. ../cutefish-aeri next to this library (a source checkout)
#   3. $CUTERFISH_WORKDIR/cutefish-aeri (cloned from
#      https://github.com/6erk/cutefish-aeri when missing)
#
# Works on its own:  bash features/cutefish-aeri/install.sh

set -Eeuo pipefail
FEATURE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
CUTERFISH_ROOT=$(cd "$FEATURE_DIR/../.." && pwd -P)
# shellcheck source=../../lib/common.sh
source "$CUTERFISH_ROOT/lib/common.sh"

(( CUTERFISH_DRY_RUN )) && { info "dry run: would build and install Cutefish Aeri into /usr/local"; exit 0; }

# Debian 13 x86_64: install the pre-built cutefish-aeri package (no cargo build).
if prebuilt_enabled; then
    prebuilt_dir=$(prebuilt_ensure aeri)
    init_root
    prebuilt_install "$prebuilt_dir" aeri
    [[ -x /usr/bin/cutefish-aeri ]] || die "The cutefish-aeri package did not install /usr/bin/cutefish-aeri."
    if [[ -x /usr/local/bin/cuterfish-guard ]]; then
        as_root /usr/local/bin/cuterfish-guard snapshot /usr/bin/cutefish-aeri \
            /usr/share/applications/cutefish-aeri.desktop \
            /usr/share/icons/hicolor/256x256/apps/cutefish-aeri.png >/dev/null 2>&1 || true
    fi
    info "Cutefish Aeri installed from the pre-built Debian 13 package: /usr/bin/cutefish-aeri (menu entry: Aeri)."
    exit 0
fi

AERI_URL=${CUTEFISH_AERI_URL:-https://github.com/6erk/cutefish-aeri.git}
INSTALL_DEPS=1
(( CUTERFISH_SKIP_DEPS )) && INSTALL_DEPS=0

# cargo: use rustup's default location when it is not on PATH.
if [[ -d ${CARGO_HOME:-$HOME/.cargo}/bin ]]; then
    export PATH="${CARGO_HOME:-$HOME/.cargo}/bin:$PATH"
fi
if ! command -v cargo >/dev/null 2>&1; then
    if (( INSTALL_DEPS )); then
        info "Installing Rust with rustup (minimal profile)"
        command -v curl >/dev/null 2>&1 || pkg_install curl || true
        curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs | sh -s -- -y --profile minimal || true
        export PATH="${CARGO_HOME:-$HOME/.cargo}/bin:$PATH"
    fi
fi
command -v cargo >/dev/null 2>&1 || die "cargo is missing: install Rust (https://rustup.rs), then run the feature again (or drop --skip-deps)."

# --- source -----------------------------------------------------------------
src=${CUTEFISH_AERI_SRC:-}
if [[ -z $src && -f $CUTERFISH_ROOT/../cutefish-aeri/Cargo.toml ]]; then
    src=$(cd "$CUTERFISH_ROOT/../cutefish-aeri" && pwd -P)
fi
if [[ -z $src ]]; then
    src="$CUTERFISH_WORKDIR/cutefish-aeri"
    if [[ ! -f $src/Cargo.toml ]]; then
        command -v git >/dev/null 2>&1 || die "git is missing and no local cutefish-aeri source was found."
        info "Cloning $AERI_URL"
        mkdir -p "$CUTERFISH_WORKDIR"
        retry git clone --depth 1 "$AERI_URL" "$src" || die "Could not clone $AERI_URL"
    fi
fi
[[ -f $src/Cargo.toml ]] || die "No Cargo.toml in the Cutefish Aeri source: $src"

# --- build and install ------------------------------------------------------
JOBS=${CUTERFISH_JOBS:-$(nproc 2>/dev/null || echo 2)}
info "Building Cutefish Aeri from $src (cargo, jobs: $JOBS)"
( cd "$src" && CARGO_BUILD_JOBS="$JOBS" cargo build --release --locked 2>/dev/null || \
  cd "$src" && CARGO_BUILD_JOBS="$JOBS" cargo build --release ) || die "The Cutefish Aeri build failed."
bin="$src/target/release/ytm-rs"
[[ -x $bin ]] || bin="$src/target/release/cutefish-aeri"
[[ -x $bin ]] || die "The build finished but no ytm-rs binary was found under $src/target/release."

init_root
stage=$(mktemp -d)
cp -a "$bin" "$stage/cutefish-aeri"
icon="$src/assets/icon/icon.png"
[[ -f $icon ]] || icon="$src/assets/icon/128x128.png"
as_root install -Dm755 "$stage/cutefish-aeri" /usr/local/bin/cutefish-aeri
rm -rf "$stage"
installed=(/usr/local/bin/cutefish-aeri)
if [[ -f $icon ]]; then
    as_root install -Dm644 "$icon" /usr/local/share/icons/hicolor/256x256/apps/cutefish-aeri.png
    installed+=(/usr/local/share/icons/hicolor/256x256/apps/cutefish-aeri.png)
fi
cat > "$CUTERFISH_WORKDIR/cutefish-aeri.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=Aeri
GenericName=YouTube Music Player
Comment=YouTube Music player with the Cutefish look
Exec=cutefish-aeri %U
Icon=cutefish-aeri
Terminal=false
Categories=AudioVideo;Audio;Player;
StartupWMClass=ytm-rs
EOF
as_root install -Dm644 "$CUTERFISH_WORKDIR/cutefish-aeri.desktop" /usr/local/share/applications/cutefish-aeri.desktop
installed+=(/usr/local/share/applications/cutefish-aeri.desktop)
if command -v update-desktop-database >/dev/null 2>&1; then
    as_root update-desktop-database /usr/local/share/applications >/dev/null 2>&1 || true
fi
if [[ -x /usr/local/bin/cuterfish-guard ]]; then
    as_root /usr/local/bin/cuterfish-guard snapshot "${installed[@]}" >/dev/null 2>&1 || true
fi
info "Cutefish Aeri installed: /usr/local/bin/cutefish-aeri (menu entry: Aeri)."
