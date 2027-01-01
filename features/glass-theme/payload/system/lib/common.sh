#!/usr/bin/env bash
# Shared helpers for the Cutefish Enhancements system scripts.
# shellcheck shell=bash
# These helpers are used by the scripts that source this file.
# shellcheck disable=SC2034,SC2329

set -Eeuo pipefail

_COMMON_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
SYSTEM_DIR=$(cd "$_COMMON_DIR/.." && pwd)
SYSTEM_THEMES_DIR="$SYSTEM_DIR/themes"
SDDM_THEME_SOURCE="$SYSTEM_DIR/sddm/cutefish-apple"

info() { printf '==> %s\n' "$*"; }
warn() { printf 'warning: %s\n' "$*" >&2; }
die() { printf 'error: %s\n' "$*" >&2; exit 1; }

# Temporary files and staging trees live in the work directory, not in /tmp.
cuterfish_temp_dir() {
    local parent=${CUTERFISH_WORKDIR:-$HOME/cuterfish-build}/tmp
    mkdir -p "$parent" || die "Cannot create temporary directory under $parent."
    mktemp -d "$parent/${1:-tmp}.XXXXXX"
}

cuterfish_temp_file() {
    local parent=${CUTERFISH_WORKDIR:-$HOME/cuterfish-build}/tmp
    mkdir -p "$parent" || die "Cannot create temporary directory under $parent."
    mktemp "$parent/${1:-tmp}.XXXXXX"
}

init_sudo() {
    if (( EUID == 0 )); then
        [[ ${CUTEFISH_ALLOW_ROOT:-0} == 1 ]] || \
            die "Do not run this script as root. Run it as your normal user; it calls sudo when needed."
        as_root() { "$@"; }
    else
        command -v sudo >/dev/null 2>&1 || die "sudo is not installed."
        sudo -v || die "sudo authentication failed."
        as_root() { sudo "$@"; }
    fi
}

init_target() {
    TARGET_USER=$(id -un)
    TARGET_GROUP=$(id -gn)
    TARGET_HOME=${HOME:?HOME is not set}
    [[ -d $TARGET_HOME ]] || die "Home directory does not exist: $TARGET_HOME"
    RUN_TS=${CUTEFISH_RUN_TS:-$(date +%Y%m%d-%H%M%S)}
    BACKUP_DIR="$TARGET_HOME/.local/share/cutefish-enhancements/backups/$RUN_TS"
}

make_backup_dir() {
    local name=$1
    local dir="$BACKUP_DIR/$name"
    mkdir -p "$dir"
    printf '%s\n' "$dir"
}

backup_path() {
    local src=$1 root=$2
    [[ -e $src || -L $src ]] || return 0
    local rel=${src#/}
    mkdir -p "$root/$(dirname "$rel")"
    cp -a -- "$src" "$root/$rel"
}

# ini_set FILE SECTION KEY VALUE
# Sets KEY in SECTION of an INI file while keeping all other lines and sections.
ini_set() {
    local file=$1 section=$2 key=$3 value=$4
    mkdir -p "$(dirname "$file")"
    [[ -e $file ]] || : > "$file"
    local tmp
    tmp=$(mktemp "${file}.XXXXXX") || die "Cannot create a temporary file beside $file"
    awk -v section="$section" -v key="$key" -v value="$value" '
        BEGIN { in_section = 0; found_section = 0; written = 0 }
        /^\[/ {
            if (in_section && !written) {
                print key "=" value
                written = 1
            }
            in_section = ($0 == "[" section "]")
            if (in_section)
                found_section = 1
            print
            next
        }
        in_section && index($0, key "=") == 1 {
            if (!written) {
                print key "=" value
                written = 1
            }
            next
        }
        { print }
        END {
            if (in_section && !written) {
                print key "=" value
                written = 1
            }
            if (!found_section) {
                print "[" section "]"
                print key "=" value
            }
        }
    ' "$file" > "$tmp"
    if [[ -e $file ]]; then
        chmod --reference="$file" "$tmp" 2>/dev/null || true
    fi
    mv -- "$tmp" "$file"
}

# ensure_css_import FILE URL
# Adds @import url("URL"); after existing @import lines, before any CSS rule.
ensure_css_import() {
    local file=$1 url=$2
    local line="@import url(\"$url\");"
    mkdir -p "$(dirname "$file")"
    local tmp
    tmp=$(mktemp "${file}.XXXXXX") || die "Cannot create a temporary file beside $file"
    if [[ -f $file ]]; then
        awk -v line="$line" '
            $0 == line { next }
            { n++; lines[n] = $0 }
            END {
                i = 1
                while (i <= n && lines[i] ~ /^@import /) {
                    print lines[i]
                    i++
                }
                print line
                while (i <= n) {
                    print lines[i]
                    i++
                }
            }
        ' "$file" > "$tmp"
    else
        printf '%s\n' "$line" > "$tmp"
    fi
    mv -- "$tmp" "$file"
}

# replace_managed_block FILE START_MARKER END_MARKER CONTENT_FILE
# Replaces the block between the markers, or appends it if it does not exist.
replace_managed_block() {
    local file=$1 start=$2 end=$3 content=$4
    mkdir -p "$(dirname "$file")"
    [[ -e $file ]] || : > "$file"
    local tmp
    tmp=$(mktemp "${file}.XXXXXX") || die "Cannot create a temporary file beside $file"
    awk -v start="$start" -v end="$end" -v content="$content" '
        BEGIN { skipping = 0; inserted = 0 }
        $0 == start {
            skipping = 1
            if (!inserted) {
                while ((getline line < content) > 0)
                    print line
                close(content)
                inserted = 1
            }
            next
        }
        skipping {
            if ($0 == end)
                skipping = 0
            next
        }
        { print }
        END {
            if (!inserted) {
                while ((getline line < content) > 0)
                    print line
                close(content)
            }
        }
    ' "$file" > "$tmp"
    mv -- "$tmp" "$file"
}

pkg_manager() {
    local candidate
    for candidate in pacman apt-get dnf zypper; do
        if command -v "$candidate" >/dev/null 2>&1; then
            printf '%s\n' "$candidate"
            return 0
        fi
    done
    return 1
}

pkg_installed() {
    local pkg=$1
    if command -v pacman >/dev/null 2>&1; then
        pacman -Qq "$pkg" >/dev/null 2>&1
    elif command -v dpkg >/dev/null 2>&1; then
        dpkg -s "$pkg" >/dev/null 2>&1
    elif command -v rpm >/dev/null 2>&1; then
        rpm -q "$pkg" >/dev/null 2>&1
    else
        return 1
    fi
}

# pkg_install PKG...: install packages with the system package manager.
pkg_install() {
    (( $# > 0 )) || return 0
    case $(pkg_manager || true) in
        pacman) as_root pacman -S --needed --noconfirm "$@" ;;
        apt-get) as_root env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends "$@" ;;
        dnf) as_root dnf install -y "$@" ;;
        zypper) as_root zypper --non-interactive install --no-recommends "$@" ;;
        *) return 1 ;;
    esac
}
