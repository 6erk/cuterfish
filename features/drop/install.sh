#!/usr/bin/env bash
# Feature: Drop, the local file transfer app for Cutefish (a LocalSend fork
# with the Cutefish look and the round orbit-ring logo).
#
# Debian 13 x86_64: installs the pre-built cutefish-drop package (no Flutter
# build). Other systems: builds the Flutter Linux release bundle and installs
# it as /usr/lib/cutefish-drop with /usr/bin/cutefish-drop, the desktop entry
# and the icon. Source lookup, in order:
#   1. $CUTEFISH_DROP_SRC
#   2. ../cutefish-drop next to this library (a source checkout)
#   3. $CUTERFISH_WORKDIR/cutefish-drop (cloned from
#      https://github.com/6erk/cutefish-drop when missing)
#
# Works on its own:  bash features/drop/install.sh

set -Eeuo pipefail
FEATURE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
CUTERFISH_ROOT=$(cd "$FEATURE_DIR/../.." && pwd -P)
_prebuilt_given=${CUTERFISH_PREBUILT:+1}
# shellcheck source=../../lib/common.sh
source "$CUTERFISH_ROOT/lib/common.sh"

# Run on its own on Debian 13 x86_64: use the pre-built package like the
# library manager does. CUTERFISH_PREBUILT=0 or --from-source still builds
# from source.
if [[ -z $_prebuilt_given && ${CUTERFISH_FROM_SOURCE:-0} != 1 ]] && \
   is_debian13 && [[ $(uname -m) == x86_64 ]]; then
    CUTERFISH_PREBUILT=1
fi

(( CUTERFISH_DRY_RUN )) && { info "dry run: would install Drop (/usr/lib/cutefish-drop, /usr/bin/cutefish-drop)"; exit 0; }

DROP_FILES=(/usr/bin/cutefish-drop
            /usr/lib/cutefish-drop
            /usr/share/applications/cutefish-drop.desktop
            /usr/share/icons/hicolor/512x512/apps/cutefish-drop.png)

# The Flutter engine and the Rust library ship with debug symbols that are
# never used at runtime. Stripping them removes about 30 MB from the bundle,
# which is less to read on every cold start.
strip_drop_libraries() {
    command -v strip >/dev/null 2>&1 || return 0
    local engine=/usr/lib/cutefish-drop/lib/libflutter_linux_gtk.so
    local rust=/usr/lib/cutefish-drop/lib/librust_lib_localsend_app.so
    [[ -f $engine ]] && as_root strip --strip-debug "$engine" 2>/dev/null || true
    [[ -f $rust ]] && as_root strip --strip-unneeded "$rust" 2>/dev/null || true
}

# Debian 13 x86_64: install the pre-built cutefish-drop package (no Flutter build).
if prebuilt_enabled; then
    prebuilt_dir=$(prebuilt_ensure drop)
    init_root
    prebuilt_install "$prebuilt_dir" drop
    [[ -x /usr/bin/cutefish-drop ]] || die "The cutefish-drop package did not install /usr/bin/cutefish-drop."
    init_root
    strip_drop_libraries
    if [[ -x /usr/local/bin/cuterfish-guard ]]; then
        as_root /usr/local/bin/cuterfish-guard snapshot "${DROP_FILES[@]}" >/dev/null 2>&1 || true
    fi
    info "Drop installed from the pre-built Debian 13 package: /usr/bin/cutefish-drop (menu entry: Drop)."
    exit 0
fi

DROP_URL=${CUTEFISH_DROP_URL:-https://github.com/6erk/cutefish-drop.git}
FLUTTER_VERSION=${CUTEFISH_FLUTTER_VERSION:-3.41.9}
FLUTTER_SHA256=${CUTEFISH_FLUTTER_SHA256:-cf2631dde02570733921a530f47a96abe896b5e334682d2743c29530ea88bb2e}
INSTALL_DEPS=1
(( CUTERFISH_SKIP_DEPS )) && INSTALL_DEPS=0

# --- source -----------------------------------------------------------------
src=${CUTEFISH_DROP_SRC:-}
if [[ -z $src && -f $CUTERFISH_ROOT/../cutefish-drop/app/pubspec.yaml ]]; then
    src=$(cd "$CUTERFISH_ROOT/../cutefish-drop" && pwd -P)
fi
if [[ -z $src ]]; then
    src="$CUTERFISH_WORKDIR/cutefish-drop"
    if [[ ! -f $src/app/pubspec.yaml ]]; then
        command -v git >/dev/null 2>&1 || die "git is missing and no local cutefish-drop source was found."
        info "Cloning $DROP_URL"
        mkdir -p "$CUTERFISH_WORKDIR"
        retry git clone --depth 1 "$DROP_URL" "$src" || die "Could not clone $DROP_URL"
    fi
fi
[[ -f $src/app/pubspec.yaml ]] || die "No app/pubspec.yaml in the cutefish-drop source: $src"

# --- Flutter SDK ------------------------------------------------------------
if [[ -n ${FLUTTER_ROOT:-} && -d $FLUTTER_ROOT/bin ]]; then
    export PATH="$FLUTTER_ROOT/bin:$PATH"
fi
if [[ -d $HOME/flutter/bin ]]; then
    export PATH="$HOME/flutter/bin:$PATH"
fi
if ! command -v flutter >/dev/null 2>&1; then
    sdk=${CUTEFISH_FLUTTER_DIR:-$CUTERFISH_WORKDIR/flutter}
    if [[ ! -x $sdk/bin/flutter ]]; then
        (( INSTALL_DEPS )) || die "flutter is missing: install Flutter $FLUTTER_VERSION, then run the feature again (or drop --skip-deps)."
        command -v curl >/dev/null 2>&1 || die "curl is needed to download Flutter."
        command -v tar >/dev/null 2>&1 || die "tar is needed to unpack Flutter."
        archive="$CUTERFISH_WORKDIR/flutter_linux_${FLUTTER_VERSION}-stable.tar.xz"
        info "Downloading Flutter $FLUTTER_VERSION SDK (about 1 GiB)"
        mkdir -p "$CUTERFISH_WORKDIR"
        if [[ ! -f $archive ]]; then
            retry curl -fL --retry 3 --retry-delay 3 --connect-timeout 20 -o "$archive.part" \
                "https://storage.googleapis.com/flutter_infra_release/releases/stable/linux/flutter_linux_${FLUTTER_VERSION}-stable.tar.xz" || \
                die "Could not download the Flutter SDK."
            mv -f "$archive.part" "$archive"
        fi
        if command -v sha256sum >/dev/null 2>&1; then
            actual=$(sha256sum "$archive" | cut -d' ' -f1)
            [[ $actual == "$FLUTTER_SHA256" ]] || die "Flutter SDK checksum mismatch: $actual"
        fi
        rm -rf "$sdk"
        mkdir -p "$CUTERFISH_WORKDIR"
        tar -xJf "$archive" -C "$CUTERFISH_WORKDIR" || die "Could not unpack the Flutter SDK."
        [[ -d $CUTERFISH_WORKDIR/flutter ]] && mv "$CUTERFISH_WORKDIR/flutter" "$sdk"
    fi
    export PATH="$sdk/bin:$PATH"
fi
command -v flutter >/dev/null 2>&1 || die "flutter is missing after setup."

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

# --- startup optimizations ---------------------------------------------------
# The pre-built package already contains these. A source build applies the
# startup patch (lazy tray/i18n/fonts, native minimum size, a private short
# fontconfig fallback list) and adds the bundled Inter fonts to the checkout.
if [[ -f $FEATURE_DIR/drop-startup.patch && -d $src/.git ]]; then
    if git -C "$src" apply --reverse --check "$FEATURE_DIR/drop-startup.patch" >/dev/null 2>&1; then
        : # already applied
    elif git -C "$src" apply --check "$FEATURE_DIR/drop-startup.patch" >/dev/null 2>&1; then
        info "Applying Drop startup optimizations to the source checkout"
        git -C "$src" apply "$FEATURE_DIR/drop-startup.patch" || die "Could not apply drop-startup.patch."
    else
        warn "The Drop source changed since drop-startup.patch; building it without the patch."
    fi
fi
if [[ -d $FEATURE_DIR/fonts && -f $src/app/pubspec.yaml ]]; then
    mkdir -p "$src/app/assets/fonts"
    cp -f "$FEATURE_DIR"/fonts/* "$src/app/assets/fonts/"
fi

# --- build ------------------------------------------------------------------
bundle=${CUTEFISH_DROP_BUNDLE:-}
if [[ -z $bundle ]]; then
    JOBS=${CUTERFISH_JOBS:-$(nproc 2>/dev/null || echo 2)}
    info "Building Drop from $src (Flutter + cargo, jobs: $JOBS)"
    ( cd "$src/app" && CARGO_BUILD_JOBS="$JOBS" flutter build linux --release ) || die "The Drop build failed."
    bundle="$src/app/build/linux/x64/release/bundle"
    [[ -d $bundle ]] || bundle="$src/build/linux/x64/release/bundle"
fi
[[ -x $bundle/cutefish-drop ]] || die "The Drop build finished but no release bundle was found at $bundle."

# --- install ----------------------------------------------------------------
init_root
backup_dir=$(make_backup_dir drop)
backup_path /usr/lib/cutefish-drop "$backup_dir"
as_root rm -rf /usr/lib/cutefish-drop
tmp_bundle=$(mktemp -d)
cp -a "$bundle/." "$tmp_bundle/"
as_root install -d /usr/lib/cutefish-drop
as_root cp -a "$tmp_bundle/." /usr/lib/cutefish-drop/
rm -rf "$tmp_bundle"
strip_drop_libraries
as_root install -d /usr/bin
as_root ln -sfn ../lib/cutefish-drop/cutefish-drop /usr/bin/cutefish-drop

icon="$src/app/assets/img/logo-app-512.png"
[[ -f $icon ]] || icon="$src/app/assets/img/logo-512.png"
if [[ -f $icon ]]; then
    as_root install -Dm644 "$icon" /usr/share/icons/hicolor/512x512/apps/cutefish-drop.png
fi
tmp_desktop=$(mktemp)
cat > "$tmp_desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=Drop
Comment=Send files to nearby devices
Exec=cutefish-drop
Icon=cutefish-drop
Terminal=false
Categories=Utility;Network;
StartupWMClass=org.cutefish.drop
EOF
as_root install -Dm644 "$tmp_desktop" /usr/share/applications/cutefish-drop.desktop
rm -f "$tmp_desktop"
if command -v update-desktop-database >/dev/null 2>&1; then
    as_root update-desktop-database /usr/share/applications >/dev/null 2>&1 || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    as_root gtk-update-icon-cache -q -t -f /usr/share/icons/hicolor >/dev/null 2>&1 || true
fi
if [[ -x /usr/local/bin/cuterfish-guard ]]; then
    as_root /usr/local/bin/cuterfish-guard snapshot "${DROP_FILES[@]}" >/dev/null 2>&1 || true
fi
info "Drop installed: /usr/bin/cutefish-drop (menu entry: Drop)."
