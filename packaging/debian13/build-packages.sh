#!/usr/bin/env bash
# Build the Cuterfish Debian 13 packages from source, inside Debian 13 (trixie).
#
# Run as root in a Debian 13 VM/container after fetch-sources.sh has fetched
# the sources and the build dependencies are installed:
#
#   apt-get install -y build-essential git cmake ninja-build clang pkg-config \
#       python3 gettext curl minisign ccache mold qt6-base-dev qt6-declarative-dev \
#       qt6-svg-dev qt6-tools-dev qt6-l10n-tools qt6-wayland-dev qt6-5compat-dev \
#       qt6-multimedia-dev qt6-scxml-dev qt6-shadertools-dev libwayland-dev \
#       wayland-protocols libglvnd-dev libxkbcommon-dev libsystemd-dev \
#       libgl1-mesa-dev libegl-dev libgles-dev libgbm-dev mesa-common-dev \
#       libfontconfig-dev libfreetype-dev libharfbuzz-dev libicu-dev libpng-dev \
#       libjpeg-dev libexpat1-dev libwebp-dev libtiff-dev libheif-dev libjxl-dev \
#       liblcms2-dev libopenjp2-7-dev libhwy-dev libabsl-dev libpipewire-0.3-dev \
#       libdrm-dev libva-dev libavcodec-dev libavformat-dev libavutil-dev \
#       libswscale-dev libinput-dev libseat-dev libpam0g-dev libarchive-dev \
#       libfuse3-dev libmtp-dev libsmbclient-dev libssh-dev libzip-dev \
#       libcurl4-openssl-dev libxcursor-dev libcrypt-dev libpcre2-dev \
#       libx11-dev libxcb1-dev libxcb-icccm4-dev libxcb-image0-dev \
#       libxcb-keysyms1-dev libxcb-render-util0-dev libxcb-shape0-dev \
#       libxcb-xkb-dev libxkbcommon-x11-dev libxcb-xfixes0-dev libbz2-dev \
#       zlib1g-dev libgtest-dev cargo
#
# Usage: build-packages.sh [--no-aeri] [--only repo,repo]
# Output: $DEBS/*.deb with a Packages index and SHA256SUMS.
set -Eeuo pipefail

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
SRC=${SRC:-/home/berk/cf/src}
BLD=${BLD:-/home/berk/cf/build}
STAGE=${STAGE:-/home/berk/cf/stage}
DEBS=${DEBS:-/home/berk/cf/debs}
LOG=${LOG:-/home/berk/cf/logs}
JOBS=${JOBS:-$(nproc)}
DO_AERI=1
ONLY=
while (( $# > 0 )); do
    case $1 in
        --no-aeri) DO_AERI=0 ;;
        --only) ONLY=$2; shift ;;
        --only=*) ONLY=${1#*=} ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
    shift
done
mkdir -p "$SRC" "$BLD" "$STAGE" "$DEBS" "$LOG"

if (( EUID == 0 )); then
    as_root() { "$@"; }
else
    as_root() { sudo "$@"; }
fi

BUILD_FLAGS=(
    -DCMAKE_INSTALL_PREFIX=/usr
    -DCMAKE_BUILD_TYPE=Release
    -DBUILD_TESTING=OFF
)
if command -v mold >/dev/null 2>&1; then
    BUILD_FLAGS+=(-DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=mold -DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=mold)
elif command -v ld.lld >/dev/null 2>&1; then
    BUILD_FLAGS+=(-DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld -DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=lld)
fi
if command -v ccache >/dev/null 2>&1; then
    BUILD_FLAGS+=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
fi

selected() {
    [[ -z $ONLY ]] && return 0
    [[ ",$ONLY," == *",$1,"* ]]
}

stage_name() {
    case $1 in
        cutefish-compositor) echo cutefish-compositor ;;
        settings) echo settings ;;
        *) echo "$1" ;;
    esac
}

# Publish a staged tree into the live /usr of the build machine so the next
# projects find its headers, libraries and pkg-config files.
publish_stage() {
    local repo=$1 stage="$STAGE/$(stage_name "$1")"
    [[ -d $stage/usr ]] || return 0
    as_root cp -a "$stage/usr/." /usr/
    if command -v ldconfig >/dev/null 2>&1; then as_root ldconfig; fi
}

build_project() {
    local repo=$1
    shift
    local stage
    stage=$(stage_name "$repo")
    local src="$SRC/$repo" bld="$BLD/$repo"
    [[ -f $src/CMakeLists.txt ]] || { echo "missing source: $src" >&2; return 1; }
    echo "== configuring $repo"
    cmake -S "$src" -B "$bld" -G Ninja "${BUILD_FLAGS[@]}" "$@" > "$LOG/cfg-$repo.log" 2>&1 || {
        tail -40 "$LOG/cfg-$repo.log" >&2; return 1; }
    echo "== building $repo"
    cmake --build "$bld" --parallel "$JOBS" > "$LOG/build-$repo.log" 2>&1 || {
        tail -40 "$LOG/build-$repo.log" >&2; return 1; }
    echo "== installing $repo"
    rm -rf "$STAGE/$stage"
    DESTDIR="$STAGE/$stage" cmake --install "$bld" > "$LOG/inst-$repo.log" 2>&1 || {
        tail -40 "$LOG/inst-$repo.log" >&2; return 1; }
    publish_stage "$repo"
    echo "== staged $stage ($(du -sh "$STAGE/$stage" | cut -f1))"
}

# --- libghostty-vt and LZFSE (static build dependencies) ---------------------
install_lzfse() {
    if [[ -f /usr/include/lzfse.h && -f /usr/lib/liblzfse.a ]]; then
        echo "lzfse already installed"; return 0
    fi
    local dir="$BLD/lzfse" ver=1.0 sha=cf85f373f09e9177c0b21dbfbb427efaedc02d035d2aade65eb58a3cbf9ad267
    mkdir -p "$dir"; cd "$dir"
    [[ -f lzfse-$ver.tar.gz ]] || curl -fL -sS -o lzfse-$ver.tar.gz "https://github.com/lzfse/lzfse/archive/lzfse-$ver.tar.gz"
    echo "$sha  lzfse-$ver.tar.gz" | sha256sum -c - >/dev/null
    rm -rf lzfse-lzfse-$ver; tar --no-same-owner -xzf lzfse-$ver.tar.gz
    make -C lzfse-lzfse-$ver > "$LOG/build-lzfse.log" 2>&1
    as_root install -Dm755 lzfse-lzfse-$ver/build/bin/lzfse /usr/bin/lzfse
    as_root install -Dm644 lzfse-lzfse-$ver/src/lzfse.h /usr/include/lzfse.h
    as_root install -Dm644 lzfse-lzfse-$ver/build/bin/liblzfse.a /usr/lib/liblzfse.a
    echo "lzfse installed"
}

download_signed() {
    local file=$1 url=$2 key=$3
    [[ -f $file && -f $file.minisig ]] || {
        curl -fL --retry 3 -sS -o "$file" "$url"
        curl -fL --retry 3 -sS -o "$file.minisig" "$url.minisig"
    }
    minisign -Vm "$file" -P "$key" >/dev/null
}

install_ghostty_vt() {
    local ver=1.0.1 zigver=0.17.1
    local zigkey=RWSGOq2NVecA2UPNdBUZykf1CCb147pkmdtYxgb3Ti+JO/wCYvhbAb/U
    local ghkey=RWQlAjJC23149WL2sEpT/l0QKy7hMIFhYdQOFy0Z7z7PbneUgvlsnYcV
    if pkg-config --modversion cutefish-ghostty-vt 2>/dev/null | grep -qx "$ver"; then
        echo "libghostty-vt already installed"; return 0
    fi
    local dir="$BLD/ghostty-vt" zigdir="zig-x86_64-linux-$zigver"
    local base="https://release.files.ghostty.org/libghostty-vt/$ver"
    mkdir -p "$dir"; cd "$dir"
    download_signed "$zigdir.tar.xz" "https://ziglang.org/download/$zigver/$zigdir.tar.xz" "$zigkey"
    download_signed "libghostty-vt-$ver.tar.gz" "$base/libghostty-vt-$ver.tar.gz" "$ghkey"
    download_signed "libghostty-vt-$ver-deps.tar.gz" "$base/libghostty-vt-$ver-deps.tar.gz" "$ghkey"
    [[ -x $zigdir/zig ]] || tar --no-same-owner -xJf "$zigdir.tar.xz"
    tar --no-same-owner -xzf "libghostty-vt-$ver.tar.gz"
    tar --no-same-owner -xzf "libghostty-vt-$ver-deps.tar.gz"
    rm -rf stage
    (
        cd "libghostty-vt-$ver"
        DESTDIR="$dir/stage" "../$zigdir/zig" build --prefix /usr \
            --prefix-lib-dir lib/cutefish-ghostty-vt \
            --prefix-include-dir include/cutefish-ghostty-vt \
            --system "../libghostty-vt-$ver-deps" -Doptimize=ReleaseFast
    ) > "$LOG/build-ghostty-vt.log" 2>&1
    local st="$dir/stage/usr"
    as_root install -Dm644 "$st/lib/cutefish-ghostty-vt/libghostty-vt.a" /usr/lib/cutefish-ghostty-vt/libghostty-vt.a
    as_root rm -rf /usr/include/cutefish-ghostty-vt
    as_root install -d /usr/include/cutefish-ghostty-vt
    as_root cp -a "$st/include/cutefish-ghostty-vt/." /usr/include/cutefish-ghostty-vt/
    cat > "$dir/cutefish-ghostty-vt.pc" <<EOF
libdir=/usr/lib/cutefish-ghostty-vt
includedir=/usr/include/cutefish-ghostty-vt

Name: cutefish-ghostty-vt
Description: libghostty-vt, static, for building Cutefish
Version: $ver
Cflags: -I\${includedir} -DGHOSTTY_STATIC
Libs: -L\${libdir} -lghostty-vt -lm
EOF
    as_root install -Dm644 "$dir/cutefish-ghostty-vt.pc" /usr/share/pkgconfig/cutefish-ghostty-vt.pc
    echo "libghostty-vt installed"
}

# --- level 0 ---------------------------------------------------------------
if selected cutefish-toolkit; then
    build_project cutefish-toolkit
fi
if selected icons; then build_project icons; fi
if selected wallpapers; then build_project wallpapers; fi

# --- level 1 ---------------------------------------------------------------
if selected cutefish-framework; then build_project cutefish-framework; fi

# --- level 2 ---------------------------------------------------------------
if selected filemanager || selected terminal; then
    install_lzfse
    install_ghostty_vt
fi
for repo in qt-plugins cutefish-core filemanager terminal xdg-desktop-portal-cutefish \
            settings system-monitor text-editor video-player calendar calculator clock \
            disk-utility preview cutefish-compositor; do
    selected "$repo" || continue
    extra=()
    case $repo in
        qt-plugins)
            qtpaths=$(command -v qtpaths6 || true)
            [[ -n $qtpaths ]] || qtpaths=/usr/lib/qt6/bin/qtpaths6
            extra+=(-DQT_PATHS_EXECUTABLE="$qtpaths")
            ;;
        cutefish-compositor)
            extra+=(-DCUTEFISH_ENABLE_XWAYLAND=ON -DCUTEFISH_MACSHELL_GREETER=OFF -DCUTEFISH_SPOTLIGHT=ON)
            ;;
    esac
    build_project "$repo" "${extra[@]}"
done

# --- Aeri (Rust) -----------------------------------------------------------
if (( DO_AERI )) && selected cutefish-aeri; then
    aeri="$SRC/cutefish-aeri"
    if [[ -f $aeri/Cargo.toml ]]; then
        echo "== building cutefish-aeri"
        export PATH="${CARGO_HOME:-$HOME/.cargo}/bin:$PATH"
        ( cd "$aeri" && CARGO_BUILD_JOBS="$JOBS" cargo build --release --locked ) > "$LOG/build-aeri.log" 2>&1 || \
        ( cd "$aeri" && CARGO_BUILD_JOBS="$JOBS" cargo build --release ) > "$LOG/build-aeri.log" 2>&1 || {
            tail -30 "$LOG/build-aeri.log" >&2; exit 1; }
        bin="$aeri/target/release/ytm-rs"
        [[ -x $bin ]] || bin="$aeri/target/release/cutefish-aeri"
        [[ -x $bin ]] || { echo "aeri binary not found" >&2; exit 1; }
        st="$STAGE/cutefish-aeri"
        rm -rf "$st"
        install -Dm755 "$bin" "$st/usr/bin/cutefish-aeri"
        icon="$aeri/assets/icon/icon.png"
        [[ -f $icon ]] || icon="$aeri/assets/icon/128x128.png"
        install -Dm644 "$icon" "$st/usr/share/icons/hicolor/256x256/apps/cutefish-aeri.png"
        install -d "$st/usr/share/applications"
        cat > "$st/usr/share/applications/cutefish-aeri.desktop" <<'DESK'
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
DESK
        echo "== staged cutefish-aeri"
    fi
fi

# --- Drop (Flutter + Rust) --------------------------------------------------
if selected cutefish-drop; then
    drop="$SRC/cutefish-drop"
    if [[ -f $drop/app/pubspec.yaml ]]; then
        echo "== building cutefish-drop"
        export PATH="${FLUTTER_ROOT:-$HOME/flutter}/bin:${CARGO_HOME:-$HOME/.cargo}/bin:$PATH"
        command -v flutter >/dev/null 2>&1 || { echo "flutter is missing (install Flutter 3.41.9 in ~/flutter or set FLUTTER_ROOT)" >&2; exit 1; }
        command -v cargo >/dev/null 2>&1 || { echo "cargo is missing" >&2; exit 1; }
        # Startup optimizations (lazy tray/i18n/fonts, private short fontconfig
        # fallback list, bundled Inter fonts) live in the main repo so a fresh
        # cutefish-drop checkout builds the same fast app as the prebuilt deb.
        drop_patch="$HERE/../../features/drop/drop-startup.patch"
        drop_fonts="$HERE/../../features/drop/fonts"
        if [[ -f $drop_patch && -d $drop/.git ]]; then
            if git -C "$drop" apply --reverse --check "$drop_patch" >/dev/null 2>&1; then
                :
            elif git -C "$drop" apply --check "$drop_patch" >/dev/null 2>&1; then
                git -C "$drop" apply "$drop_patch"
            else
                echo "warning: cutefish-drop source does not match drop-startup.patch; building as is" >&2
            fi
        fi
        if [[ -d $drop_fonts && -f $drop/app/pubspec.yaml ]]; then
            mkdir -p "$drop/app/assets/fonts"
            cp -f "$drop_fonts"/* "$drop/app/assets/fonts/"
        fi
        ( cd "$drop/app" && CARGO_BUILD_JOBS="$JOBS" flutter build linux --release ) > "$LOG/build-drop.log" 2>&1 || {
            tail -30 "$LOG/build-drop.log" >&2; exit 1; }
        bundle="$drop/app/build/linux/x64/release/bundle"
        [[ -x $bundle/cutefish-drop ]] || { echo "Drop release bundle not found at $bundle" >&2; exit 1; }
        st="$STAGE/cutefish-drop"
        rm -rf "$st"
        install -d "$st/usr/lib/cutefish-drop" "$st/usr/bin" "$st/usr/share/applications" \
            "$st/usr/share/icons/hicolor/512x512/apps"
        cp -a "$bundle/." "$st/usr/lib/cutefish-drop/"
        strip --strip-debug "$st/usr/lib/cutefish-drop/lib/libflutter_linux_gtk.so" 2>/dev/null || true
        strip --strip-unneeded "$st/usr/lib/cutefish-drop/lib/librust_lib_localsend_app.so" 2>/dev/null || true
        ln -s ../lib/cutefish-drop/cutefish-drop "$st/usr/bin/cutefish-drop"
        icon="$drop/app/assets/img/logo-app-512.png"
        [[ -f $icon ]] || icon="$drop/app/assets/img/logo-512.png"
        install -Dm644 "$icon" "$st/usr/share/icons/hicolor/512x512/apps/cutefish-drop.png"
        cat > "$st/usr/share/applications/cutefish-drop.desktop" <<'DESK'
[Desktop Entry]
Type=Application
Name=Drop
Comment=Send files to nearby devices
Exec=cutefish-drop
Icon=cutefish-drop
Terminal=false
Categories=Utility;Network;
StartupWMClass=org.cutefish.drop
DESK
        echo "== staged cutefish-drop"
    fi
fi

# --- packages --------------------------------------------------------------
python3 "$HERE/make-debs.py" --stage "$STAGE" --out "$DEBS"
echo "Debian packages ready in $DEBS"
