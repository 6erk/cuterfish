#!/usr/bin/env bash
#
# Cuterfish: Cutefish 1.0 Wayland with the Cuterfish changes (Cutefish
# compositor, toolkit, settings, core services), the Cuterfish glass theme,
# the Firefox Glass layout for Firefox and the MacShell login screen.
#
# Cuterfish builds Cutefish 1.0 from source, copies the Cuterfish sources over
# the clean clones and installs the result into /usr. It supports Arch Linux,
# CachyOS, Debian/Ubuntu (apt), Fedora (dnf) and openSUSE (zypper).
#
# Run it as your normal user; it calls sudo when needed.
# Help: ./install.sh --help

# The installer state and fingerprint variables (ST_*, CUR_FP_*, NEW_FP_*) are
# read through variable indirection (${!name}), which ShellCheck cannot see.
# shellcheck disable=SC2034

set -Eeuo pipefail

readonly CUTERFISH_VERSION="1.0.0"
readonly GHOSTTY_VERSION="1.0.1"
readonly ZIG_VERSION="0.17.1"
readonly ZIG_KEY="RWSGOq2NVecA2UPNdBUZykf1CCb147pkmdtYxgb3Ti+JO/wCYvhbAb/U"
readonly GHOSTTY_KEY="RWQlAjJC23149WL2sEpT/l0QKy7hMIFhYdQOFy0Z7z7PbneUgvlsnYcV"
readonly LZFSE_VERSION="1.0"
readonly LZFSE_SHA256="cf85f373f09e9177c0b21dbfbb427efaedc02d035d2aade65eb58a3cbf9ad267"

SCRIPT_NAME=${0##*/}
SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
OVERLAY_DIR="$SCRIPT_DIR/overlay"
SYSTEM_DIR="$SCRIPT_DIR/system"
GREETER_DIR="$SCRIPT_DIR/greeter"
MODE=full
ENABLE_XWAYLAND=1
SETUP_DM=1
BUILD_DESKTOP=1
APPLY_ENHANCEMENTS=1
INSTALL_GREETER=1
KEEP_CUTEFISH_GREETER=0
INSTALL_DEPS=1
ASSUME_YES=0
DRY_RUN=0
OPT_ACTION=
JOBS=
WORKDIR="$HOME/cuterfish-build"
REPO_BASE="https://github.com/cutefishos"
LOG=
SUDO_KEEPALIVE_PID=
PKG=
DISTRO_ID=unknown
DISTRO_NAME=unknown
DISTRO_LIKE=
IS_ARCH=0

usage() {
    cat <<EOF
Cuterfish $CUTERFISH_VERSION installer: Cutefish 1.0 Wayland + Cuterfish changes.

Usage: $SCRIPT_NAME [options]

Mode:
  --full                Build the whole desktop and the desktop apps (default).
  --minimal             Core desktop only (no extra apps).
  --skip-desktop        Do not build Cutefish; install only theme / greeter.
  --skip-enhancements   Do not run the theme / GTK / SDDM setup scripts.
  --no-greeter          Do not install the MacShell login screen (greetd).
  --keep-cutefish-greeter
                        Keep Cutefish's own lock screen instead of letting the
                        MacShell greeter replace it (power button, idle lock,
                        lock shortcuts). Without this flag the MacShell greeter
                        is the one and only login and lock screen.
  --no-xwayland         Build the compositor without XWayland.
  --no-dm               Do not install or enable a display manager (SDDM).
  --skip-deps           Do not install packages; use what is already installed.
  --repo-base URL       Git base URL that holds the Cutefish repositories.
                        Default: $REPO_BASE
                        (use your fork, e.g. https://github.com/<you>)
  --update              Apply only the changes since the last install, without
                        asking. Does nothing when nothing changed.
  --rebuild             Build Cutefish again from scratch (clean build trees,
                        all steps), without asking.

Build:
  -j, --jobs N          Use N parallel compile jobs (default: CPU count, limited by RAM).
  -d, --dir PATH        Build directory (default: ~/cuterfish-build).
  -y, --yes             Do not ask; pass the non-interactive flag to packages.
  --dry-run             Print the plan and exit; change nothing.
  -h, --help            Show this help.

Examples:
  ./install.sh                          # full install from the default repos
  ./install.sh --repo-base https://github.com/you
  ./install.sh --minimal --jobs 4 --yes
  ./install.sh --skip-desktop --skip-deps     # only theme + greeter
  ./install.sh --update                 # apply only what changed since last time
  ./install.sh --rebuild                # clean rebuild of Cutefish

Running the installer again:
  The installer remembers in the work directory what it applied. When you run
  it again and something changed since the last install (the Cutefish sources
  in overlay/, the MacShell login screen in greeter/, the theme scripts in
  system/, or the installer itself), it lists the changes and asks:
    1) Update   apply only the changes since the last install
    2) Rebuild  build Cutefish again from scratch (clean build trees)
  If nothing changed it stops and changes nothing. With -y, or without a
  terminal, it chooses Update; --update and --rebuild choose without asking.
  If the work directory has no Cutefish clones or build trees from the earlier
  install yet (for example a new folder given with -d), the installer warns
  that an Update would clone and build the whole desktop again in this folder.
  In that case it offers only 1) Rebuild (build from scratch in this folder)
  or 2) Cancel (default), and --update, -y or no terminal stop with an error.
  Point -d to the earlier work directory to Update that install.

Exit codes: 0 ok, 1 error, 2 bad option, 130 stopped by the user.

Cuterfish builds Cutefish from source. A fresh source build compiles Skia and
PDFium, which takes about 10 minutes or more on a fast machine; the installer
uses every usable CPU core in parallel and reuses the build directory on later
runs. Everything it changes outside the build directory is listed in the README
and backed up under ~/.local/share/cutefish-enhancements/backups/.
EOF
}

info() { printf '==> %s\n' "$*"; }
warn() { printf 'warning: %s\n' "$*" >&2; }
die() { printf 'error: %s\n' "$*" >&2; exit 1; }

on_error() {
    local rc=$?
    printf '\nerror: command failed with exit code %s at line %s.\n' "$rc" "$1" >&2
    if [[ -n ${LOG:-} ]]; then
        printf 'See the full log: %s\n' "$LOG" >&2
    fi
    exit "$rc"
}

cleanup() {
    if [[ -n ${SUDO_KEEPALIVE_PID:-} ]]; then
        kill "$SUDO_KEEPALIVE_PID" 2>/dev/null || true
    fi
}

retry() {
    local attempt=1
    until "$@"; do
        if (( attempt >= 3 )); then
            return 1
        fi
        warn "Command failed (attempt $attempt/3). Retrying in 5 seconds: $*"
        sleep 5
        attempt=$(( attempt + 1 ))
    done
}

# ---------------------------------------------------------------------------
# Options
# ---------------------------------------------------------------------------

while (( $# > 0 )); do
    case "$1" in
        --full)               MODE=full ;;
        --minimal)            MODE=minimal ;;
        --skip-desktop)       BUILD_DESKTOP=0 ;;
        --skip-enhancements)  APPLY_ENHANCEMENTS=0 ;;
        --no-greeter)         INSTALL_GREETER=0 ;;
        --keep-cutefish-greeter) KEEP_CUTEFISH_GREETER=1 ;;
        --no-xwayland)        ENABLE_XWAYLAND=0 ;;
        --no-dm)              SETUP_DM=0 ;;
        --skip-deps)          INSTALL_DEPS=0 ;;
        --update)             OPT_ACTION=update ;;
        --rebuild)            OPT_ACTION=rebuild ;;
        --repo-base)
            (( $# >= 2 )) || die "$1 needs a value."
            REPO_BASE=$2
            shift
            ;;
        --repo-base=*)        REPO_BASE=${1#*=} ;;
        -j|--jobs)
            (( $# >= 2 )) || die "$1 needs a value."
            JOBS=$2
            shift
            ;;
        --jobs=*)             JOBS=${1#*=} ;;
        -d|--dir)
            (( $# >= 2 )) || die "$1 needs a value."
            WORKDIR=$2
            shift
            ;;
        --dir=*)              WORKDIR=${1#*=} ;;
        -y|--yes)             ASSUME_YES=1 ;;
        --dry-run)            DRY_RUN=1 ;;
        -h|--help)            usage; exit 0 ;;
        --)                   shift; break ;;
        -*)                   printf 'error: unknown option: %s (try --help).\n' "$1" >&2; usage >&2; exit 2 ;;
        *)                    printf 'error: unexpected argument: %s (try --help).\n' "$1" >&2; usage >&2; exit 2 ;;
    esac
    shift
done
(( $# == 0 )) || { printf 'error: unexpected argument: %s (try --help).\n' "$1" >&2; exit 2; }
REPO_BASE=${REPO_BASE%/}
if [[ -n $JOBS ]]; then
    [[ $JOBS =~ ^[1-9][0-9]*$ ]] || die "--jobs must be a positive number."
fi

# ---------------------------------------------------------------------------
# Preflight: system, user, package manager
# ---------------------------------------------------------------------------

[[ -r /etc/os-release ]] || die "Cannot read /etc/os-release."
# shellcheck disable=SC1091
. /etc/os-release
DISTRO_ID=${ID:-unknown}
DISTRO_NAME=${PRETTY_NAME:-$DISTRO_ID}
DISTRO_LIKE=${ID_LIKE:-}
if [[ $DISTRO_ID == arch || $DISTRO_ID == cachyos || " $DISTRO_LIKE " == *" arch "* ]]; then
    IS_ARCH=1
fi

[[ $(uname -m) == x86_64 ]] || die "Cuterfish supports x86_64 only."

# Root is allowed only for automated container tests. Normal use must be a
# regular user so the source tree is not owned by root.
if (( EUID == 0 )); then
    [[ ${CUTEFISH_ALLOW_ROOT:-0} == 1 ]] || \
        die "Do not run this script as root. Run it as your normal user; it calls sudo when needed."
fi
trap cleanup EXIT
trap 'on_error "$LINENO"' ERR

# Ask for the sudo password (and keep it alive) only when the run really
# changes something: an up-to-date system needs no root rights.
init_root() {
    if (( EUID == 0 )); then
        as_root() { "$@"; }
    else
        command -v sudo >/dev/null 2>&1 || die "sudo is not installed."
        # A user with NOPASSWD sudo needs no password prompt (and has no
        # terminal in remote or automated runs).
        if ! sudo -n true 2>/dev/null; then
            sudo -v || die "sudo authentication failed."
        fi
        ( while kill -0 "$$" 2>/dev/null; do sleep 50; sudo -n true 2>/dev/null || exit 0; done ) &
        SUDO_KEEPALIVE_PID=$!
        as_root() { sudo "$@"; }
    fi
}

for candidate in pacman apt-get dnf zypper; do
    if command -v "$candidate" >/dev/null 2>&1; then
        PKG=$candidate
        break
    fi
done
[[ -n $PKG ]] || die "No supported package manager found (pacman, apt-get, dnf or zypper)."
command -v systemctl >/dev/null 2>&1 || die "systemctl is not installed. Cutefish needs systemd."
command -v git >/dev/null 2>&1 || (( INSTALL_DEPS )) || die "git is not installed (omit --skip-deps to install it)."

case "$WORKDIR" in
    /*) ;;
    *) WORKDIR="$PWD/$WORKDIR" ;;
esac
[[ -n $WORKDIR && $WORKDIR != / ]] || die "Refusing to use '$WORKDIR' as the work directory."

if (( BUILD_DESKTOP )); then
    for dir in cutefish-compositor cutefish-toolkit cutefish-settings cutefish-core; do
        [[ -d $OVERLAY_DIR/$dir ]] || die "Missing overlay directory: $OVERLAY_DIR/$dir"
    done
fi
if (( APPLY_ENHANCEMENTS )); then
    [[ -d $SYSTEM_DIR ]] || die "Missing system directory: $SYSTEM_DIR"
    [[ -x $SYSTEM_DIR/60-apply-theme.sh ]] || die "Missing $SYSTEM_DIR/60-apply-theme.sh"
fi
if (( INSTALL_GREETER && ! KEEP_CUTEFISH_GREETER )); then
    for file in macshell-greeter macshell-greeter-sync run-greeter.sh shell.qml LockScreen.qml I18n.js; do
        [[ -f $GREETER_DIR/$file ]] || die "Missing greeter file: $GREETER_DIR/$file"
    done
fi

# ---------------------------------------------------------------------------
# The Cutefish repositories for the selected mode, in build order
# ---------------------------------------------------------------------------

BASE_REPOS=(
    cutefish-toolkit cutefish-framework icons cutefish-core filemanager
    terminal xdg-desktop-portal-cutefish settings cutefish-compositor wallpapers
)
OPTIONAL_REPOS=(
    qt-plugins system-monitor text-editor video-player calendar calculator
    clock disk-utility preview
)
MINIMAL_ORDER=(
    cutefish-toolkit cutefish-framework icons cutefish-core filemanager terminal
    xdg-desktop-portal-cutefish settings cutefish-compositor wallpapers
)
FULL_ORDER=(
    cutefish-toolkit cutefish-framework qt-plugins icons cutefish-core filemanager
    terminal xdg-desktop-portal-cutefish settings system-monitor text-editor
    video-player calendar calculator clock disk-utility preview
    cutefish-compositor wallpapers
)
CLONE_REPOS=("${BASE_REPOS[@]}")
if [[ $MODE == full ]]; then
    CLONE_REPOS+=("${OPTIONAL_REPOS[@]}")
    BUILD_ORDER=("${FULL_ORDER[@]}")
else
    BUILD_ORDER=("${MINIMAL_ORDER[@]}")
fi

# ---------------------------------------------------------------------------
# Earlier install, changes since then, and what this run does
# ---------------------------------------------------------------------------

STATE_FORMAT=1
STATE_FILE="$WORKDIR/.cuterfish-state"
MACSHELL_BUILD=0
if (( INSTALL_GREETER && ! KEEP_CUTEFISH_GREETER )); then
    MACSHELL_BUILD=1
fi

# Installer state of Cuterfish 1.0.0, the last release before the installer
# wrote a state file. It is used only when an older install is found in the
# work directory and no state file exists yet: a component whose files still
# match that release is already installed and does not need to be applied.
LEGACY_VERSION="1.0.0"
LEGACY_FP_installer=b33e8750d72d310e35f2c8826546131dfe851fb2c3aba07efc359f2ff30d5b79
LEGACY_FP_repos=f52118ce0e6cce0a763443430f0f680c9bee9cf41aa640eab3ae6bcab8dae6ab
LEGACY_FP_overlay_toolkit=e47ca4a059540fdee6084b5916633aeea4addc0357182e69973a301cc9bf701e
LEGACY_FP_overlay_core=167a8ef9d6381107b8dad93338719a37cf4caa50090ee656d4a0a0b937d735d9
LEGACY_FP_overlay_settings=cf806b82f574e29d3a404e978b4fa4d0204c4729e172a2c50e6616a9dce3759e
LEGACY_FP_overlay_compositor=dbba1696591cfd0d47b0f947805f43bd8631d945a63dd45993d69009837c4d81
LEGACY_FP_greeter=05e9b8b6b2eb1fa75babdf02476d47b301872860fe596aeb76994817a4e65042
LEGACY_FP_firefox=c40335521ce1463e61fde0249f6ebc5b1c6f80e39ca9d8d58db8ce682116c8c0
LEGACY_FP_theme=33bc584fb51bfd547eb268729ffa31eb53a6ef74f2d289f4987be5636290648d
LEGACY_FP_helper=a516bf4a4fac4113516ee339c5c3058192ec9fd6437d8a6fb4383c916b035757
LEGACY_FP_guard=b3dee172638278fe4c3ad2dc65ff2f32ca2ed2eee5d440b7d794ea390af05432

# One sha256 for a list of files (names, modes and contents), read NUL-separated
# from stdin; the names are relative to the installer folder ($SCRIPT_DIR).
hash_file_list() {
    (
        cd "$SCRIPT_DIR" || exit 1
        local -a files=()
        mapfile -d '' files
        if (( ${#files[@]} == 0 )); then
            printf 'none\n' | sha256sum | cut -d' ' -f1
            return 0
        fi
        {
            printf '%s\n' "${files[@]}" | LC_ALL=C sort
            printf '%s\0' "${files[@]}" | LC_ALL=C sort -z | xargs -0 sha256sum
            printf '%s\0' "${files[@]}" | LC_ALL=C sort -z | xargs -0 stat -c '%a %n'
        } | sha256sum | cut -d' ' -f1
    )
}
hash_tree() {
    ( cd "$SCRIPT_DIR" && find "$@" \( -type f -o -type l \) -print0 ) | hash_file_list
}
hash_theme() {
    # the theme and desktop scripts: system/ without the tools and Firefox Glass
    ( cd "$SCRIPT_DIR" && find system \( -path system/tools -o -path system/themes/firefox \) -prune \
        -o \( -type f -o -type l \) -print0 ) | hash_file_list
}
sha_text() { sha256sum | cut -d' ' -f1; }

# Fingerprints of what this copy of the installer would install.
CUR_FP_installer=$(sha256sum "$SCRIPT_DIR/install.sh" | cut -d' ' -f1)
CUR_FP_overlay_toolkit=$(printf '%s\nrepo=%s\n' "$(hash_tree overlay/cutefish-toolkit)" "$REPO_BASE" | sha_text)
CUR_FP_overlay_core=$(printf '%s\nrepo=%s\n' "$(hash_tree overlay/cutefish-core)" "$REPO_BASE" | sha_text)
CUR_FP_overlay_settings=$(printf '%s\nrepo=%s\n' "$(hash_tree overlay/cutefish-settings)" "$REPO_BASE" | sha_text)
CUR_FP_overlay_compositor=$(printf '%s\nxwayland=%s\nmacshell=%s\nrepo=%s\n' \
    "$(hash_tree overlay/cutefish-compositor)" "$ENABLE_XWAYLAND" "$MACSHELL_BUILD" "$REPO_BASE" | sha_text)
CUR_FP_repos=$(printf '%s\n%s\n' "$MODE" "$REPO_BASE" | sha_text)
CUR_FP_greeter=$(hash_tree greeter)
CUR_FP_firefox=$(hash_tree system/themes/firefox)
CUR_FP_theme=$(hash_theme)
CUR_FP_helper=$(hash_tree system/tools/cutefish-uninstall-app)
CUR_FP_guard=$(hash_tree system/tools/cuterfish-guard)

# What the last install applied (ST_FP_*) and whether there is one at all.
HAVE_STATE=0
LEGACY=0
if [[ -f $STATE_FILE ]]; then
    # shellcheck disable=SC1090
    . "$STATE_FILE" || die "Cannot read the installer state file: $STATE_FILE"
    if [[ ${STATE_FORMAT:-} == "$STATE_FORMAT" ]]; then
        HAVE_STATE=1
    else
        warn "The installer state file has an unknown format; treating it as a first install."
    fi
fi
if (( ! HAVE_STATE )); then
    # An install made by an older installer (no state file)?
    legacy_marker=0
    if [[ -d $WORKDIR ]] && compgen -G "$WORKDIR/build/*/install_manifest.txt" >/dev/null; then
        legacy_marker=1
    fi
    for marker in /usr/local/bin/cuterfish-guard /usr/local/bin/macshell-greeter /usr/bin/cutefish-compositor; do
        if [[ -e $marker ]]; then
            legacy_marker=1
        fi
    done
    if (( legacy_marker )); then
        LEGACY=1
        ST_VERSION="$LEGACY_VERSION"
        ST_DATE=""
        ST_MODE=full
        ST_BUILD_DESKTOP=1
        ST_INSTALL_GREETER=1
        ST_KEEP_GREETER=0
        ST_APPLY_ENHANCEMENTS=1
        ST_FP_installer=$LEGACY_FP_installer
        ST_FP_repos=$LEGACY_FP_repos
        ST_FP_overlay_toolkit=$LEGACY_FP_overlay_toolkit
        ST_FP_overlay_core=$LEGACY_FP_overlay_core
        ST_FP_overlay_settings=$LEGACY_FP_overlay_settings
        ST_FP_overlay_compositor=$LEGACY_FP_overlay_compositor
        ST_FP_greeter=$LEGACY_FP_greeter
        ST_FP_firefox=$LEGACY_FP_firefox
        ST_FP_theme=$LEGACY_FP_theme
        ST_FP_helper=$LEGACY_FP_helper
        ST_FP_guard=$LEGACY_FP_guard
    fi
fi

# NEW_FP_* becomes the next state: the old values, with every component that
# this run applies replaced by its current fingerprint.
FP_SUFFIXES=(installer repos overlay_toolkit overlay_core overlay_settings overlay_compositor greeter firefox theme helper guard)
for suffix in "${FP_SUFFIXES[@]}"; do
    old="ST_FP_$suffix"
    printf -v "NEW_FP_$suffix" '%s' "${!old:-}"
done
fresh_new_fps() {
    local suffix
    for suffix in "${FP_SUFFIXES[@]}"; do
        printf -v "NEW_FP_$suffix" '%s' ""
    done
}
set_new_fp() {
    local cur="CUR_FP_$1"
    printf -v "NEW_FP_$1" '%s' "${!cur}"
}

CHANGES=()
add_change() {
    local c
    for c in "${CHANGES[@]:-}"; do
        if [[ $c == "$1" ]]; then
            return 0
        fi
    done
    CHANGES+=("$1")
}
change_label() {
    case $1 in
        overlay:cutefish-toolkit)    printf '%s' "Cuterfish toolkit (widgets, window buttons, glass controls)" ;;
        overlay:cutefish-core)       printf '%s' "Cuterfish core services (theme, power, locale)" ;;
        overlay:cutefish-settings)   printf '%s' "Cuterfish Settings app" ;;
        overlay:cutefish-compositor) printf '%s' "Cuterfish compositor (menu bar, Control Center, notifications, tiling, dock)" ;;
        repos)                       printf '%s' "Cutefish desktop apps (mode: $MODE)" ;;
        greeter)                     printf '%s' "MacShell login screen" ;;
        greeter-mode)                printf '%s' "Login and lock screen mode" ;;
        firefox)                     printf '%s' "Firefox Glass theme" ;;
        theme)                       printf '%s' "Theme and desktop scripts (GTK, Kvantum, SDDM)" ;;
        helper)                      printf '%s' "Launchpad app removal helper" ;;
        guard)                       printf '%s' "Update guard" ;;
        installer)                   printf '%s' "Installer steps (package lists, display manager, wiring)" ;;
        *)                           printf '%s' "$1" ;;
    esac
}

detect_changes() {
    CHANGES=()
    if (( ! HAVE_STATE && ! LEGACY )); then
        return 0
    fi
    local suffix repo
    changed_fp() {
        local prev="ST_FP_$2" cur="CUR_FP_$2"
        if [[ ${!prev:-} != "${!cur:-}" ]]; then
            add_change "$1"
        fi
    }
    if (( BUILD_DESKTOP )); then
        for suffix in toolkit core settings compositor; do
            changed_fp "overlay:cutefish-$suffix" "overlay_$suffix"
        done
        repos_changed=0
        if [[ ${ST_FP_repos:-} != "$CUR_FP_repos" ]]; then
            repos_changed=1
        fi
        for repo in "${BUILD_ORDER[@]}"; do
            if [[ ! -d $WORKDIR/$repo/.git || ! -f $WORKDIR/build/$repo/CMakeCache.txt ]]; then
                repos_changed=1
            fi
        done
        if (( repos_changed )); then
            add_change repos
        fi
        changed_fp helper helper
        if (( LEGACY )) && [[ ! -x /usr/local/bin/cutefish-uninstall-app ]]; then
            add_change helper
        fi
    fi
    if (( INSTALL_GREETER && ! KEEP_CUTEFISH_GREETER )); then
        changed_fp greeter greeter
        if (( LEGACY )) && [[ ! -f /usr/local/share/macshell-greeter/shell.qml ]]; then
            add_change greeter
        fi
        # The Cutefish greeter was kept, or no greeter was installed before:
        # switch to the MacShell login screen.
        if [[ ${ST_KEEP_GREETER:-0} == 1 || ${ST_INSTALL_GREETER:-1} == 0 ]]; then
            add_change greeter-mode
        fi
    elif (( KEEP_CUTEFISH_GREETER )); then
        # The MacShell login screen was installed before (or is assumed from an
        # older install): switch to Cutefish's own greeter.
        if [[ ${ST_KEEP_GREETER:-0} != 1 ]]; then
            add_change greeter-mode
        fi
    fi
    if (( APPLY_ENHANCEMENTS )); then
        changed_fp theme theme
        changed_fp firefox firefox
    fi
    changed_fp guard guard
    if (( LEGACY )) && [[ ! -x /usr/local/bin/cuterfish-guard ]]; then
        add_change guard
    fi
    changed_fp installer installer
}

# What an Update run has to do, taken from CHANGES.
UPD_DESKTOP=0
UPD_REPOS=()
UPD_DO_GREETER=0
UPD_DO_KEEP_GREETER=0
UPD_DO_HELPER=0
UPD_DO_THEME=0
UPD_DO_FIREFOX=0
UPD_DO_GUARD=0
UPD_DO_INSTALLER=0
plan_update() {
    UPD_DESKTOP=0
    UPD_REPOS=()
    UPD_DO_GREETER=0
    UPD_DO_KEEP_GREETER=0
    UPD_DO_HELPER=0
    UPD_DO_THEME=0
    UPD_DO_FIREFOX=0
    UPD_DO_GUARD=0
    UPD_DO_INSTALLER=0
    local c repo
    for c in "${CHANGES[@]:-}"; do
        case $c in
            overlay:*|repos) if (( BUILD_DESKTOP )); then UPD_DESKTOP=1; fi ;;
            greeter|greeter-mode)
                # Update installs the MacShell greeter (and its keep/install
                # settings); the keep-greeter branch is taken at the end.
                if (( INSTALL_GREETER && ! KEEP_CUTEFISH_GREETER )); then
                    UPD_DO_GREETER=1
                else
                    UPD_DO_KEEP_GREETER=1
                fi
                ;;
            helper) if (( BUILD_DESKTOP )); then UPD_DO_HELPER=1; fi ;;
            theme) if (( APPLY_ENHANCEMENTS )); then UPD_DO_THEME=1; fi ;;
            firefox) if (( APPLY_ENHANCEMENTS )); then UPD_DO_FIREFOX=1; fi ;;
            guard) UPD_DO_GUARD=1 ;;
            installer)
                UPD_DO_INSTALLER=1
                if (( BUILD_DESKTOP )); then UPD_DO_HELPER=1; fi
                UPD_DO_GUARD=1
                ;;
        esac
    done
    if (( UPD_DO_INSTALLER && INSTALL_GREETER && ! KEEP_CUTEFISH_GREETER )); then
        UPD_DO_GREETER=1
    fi
    if (( UPD_DO_INSTALLER && KEEP_CUTEFISH_GREETER )); then
        UPD_DO_KEEP_GREETER=1
    fi
    # The projects to build: changed overlay sources, and repos that are not
    # cloned or not configured in the build directory yet. The overlay
    # cutefish-settings belongs to the upstream repository "settings".
    if (( BUILD_DESKTOP )); then
        local -a wanted=() ordered=()
        for c in "${CHANGES[@]:-}"; do
            case $c in
                overlay:cutefish-toolkit|overlay:cutefish-core|overlay:cutefish-compositor) wanted+=("${c#overlay:}") ;;
                overlay:cutefish-settings) wanted+=(settings) ;;
            esac
        done
        for repo in "${BUILD_ORDER[@]}"; do
            if [[ ! -d $WORKDIR/$repo/.git || ! -f $WORKDIR/build/$repo/CMakeCache.txt ]]; then
                case " ${wanted[*]:-} " in *" $repo "*) ;; *) wanted+=("$repo") ;; esac
            fi
        done
        for repo in "${BUILD_ORDER[@]}"; do
            case " ${wanted[*]:-} " in *" $repo "*) ordered+=("$repo") ;; esac
        done
        UPD_REPOS=("${ordered[@]}")
        if (( ${#UPD_REPOS[@]} > 0 )); then
            UPD_DESKTOP=1
        fi
    fi
}

# 0 when the work directory holds a clone or a build tree from an earlier
# install. Without them an Update would clone and build the whole desktop
# again in this work directory.
workdir_trees() {
    local repo
    for repo in "${BUILD_ORDER[@]}"; do
        if [[ -d $WORKDIR/$repo/.git || -f $WORKDIR/build/$repo/CMakeCache.txt ]]; then
            return 0
        fi
    done
    return 1
}
TREES_MISSING=0
if (( HAVE_STATE || LEGACY )) && (( BUILD_DESKTOP )) && ! workdir_trees; then
    TREES_MISSING=1
fi

show_earlier_install() {
    if [[ -n ${ST_DATE:-} ]]; then
        info "Earlier install found: Cuterfish ${ST_VERSION:-?} in $WORKDIR (installed $ST_DATE)."
    elif (( TREES_MISSING )); then
        info "Earlier Cuterfish install found on this system: Cuterfish ${ST_VERSION:-?} or older, made by an installer without an update record."
    else
        info "Earlier install found in $WORKDIR: Cuterfish ${ST_VERSION:-?} or older, made by an installer without an update record."
    fi
    if (( TREES_MISSING )); then
        warn "The work directory has no Cutefish clones or build trees from the earlier install yet:"
        warn "  $WORKDIR"
        warn "An Update would clone and build the whole desktop again in this folder, not update the earlier install."
        info "Use -d <earlier work directory> to Update the earlier install, or choose Rebuild to build from scratch here."
    fi
    if (( ${#CHANGES[@]} == 0 )); then
        info "Nothing changed since that install."
        return 0
    fi
    info "Changes since that install:"
    local c
    for c in "${CHANGES[@]}"; do
        printf '    - %s\n' "$(change_label "$c")"
    done
}

ask_update_or_rebuild() {
    printf '\nWhat do you want to do?\n'
    printf '  1) Update   apply only the changes listed above\n'
    printf '  2) Rebuild  build Cutefish again from scratch (clean build trees; slow)\n'
    local answer
    while true; do
        printf 'Choice [1/2] (default 1): '
        if ! read -r answer; then
            printf '\n'
            ACTION=update
            break
        fi
        case "${answer:-1}" in
            1|u|U|update|Update)   ACTION=update; break ;;
            2|r|R|rebuild|Rebuild) ACTION=rebuild; break ;;
            *) printf 'Please type 1 (Update) or 2 (Rebuild).\n' ;;
        esac
    done
}

# The work directory has no clones or build trees from the earlier install:
# an Update would build the whole desktop again. Offer a Rebuild here or a
# Cancel, with Cancel as the default.
ask_rebuild_or_cancel() {
    printf '\nUpdate is not offered in this work directory. What do you want to do?\n'
    printf '  1) Rebuild  build Cutefish from scratch in this folder (clean build trees; slow)\n'
    printf '  2) Cancel   change nothing\n'
    local answer
    while true; do
        printf 'Choice [1/2] (default 2): '
        if ! read -r answer; then
            printf '\n'
            ACTION=cancel
            break
        fi
        case "${answer:-2}" in
            1|r|R|rebuild|Rebuild) ACTION=rebuild; break ;;
            2|c|C|cancel|Cancel)   ACTION=cancel; break ;;
            *) printf 'Please type 1 (Rebuild) or 2 (Cancel).\n' ;;
        esac
    done
}

die_trees_missing() {
    die "Update is not offered in $WORKDIR: it has no Cutefish clones or build trees from the earlier install yet, so an Update would clone and build the whole desktop again in this folder. Point -d to the earlier work directory to Update that install, or use --rebuild to build from scratch here."
}

# decide_action [quiet]: sets ACTION to install, update, rebuild, cancel or
# none; a dry run sets blocked when Update is not offered in this work
# directory.
ACTION=
decide_action() {
    local quiet=${1:-0}
    local have_install=0
    if (( HAVE_STATE || LEGACY )); then
        have_install=1
    fi
    if [[ $OPT_ACTION == update ]]; then
        if (( ! have_install )); then
            die "No earlier Cuterfish install was found in $WORKDIR. Run $SCRIPT_NAME without --update to install Cuterfish."
        fi
        if (( TREES_MISSING )); then
            if (( quiet == 1 )); then
                ACTION=blocked
            else
                die_trees_missing
            fi
        else
            ACTION=update
        fi
    elif [[ $OPT_ACTION == rebuild ]]; then
        ACTION=rebuild
    elif (( ! have_install )); then
        ACTION=install
    elif (( ${#CHANGES[@]} == 0 )); then
        ACTION=none
    elif (( TREES_MISSING )); then
        if (( quiet == 1 )); then
            ACTION=blocked
        elif (( ASSUME_YES )) || [[ ! -t 0 ]]; then
            die_trees_missing
        else
            ask_rebuild_or_cancel
        fi
    elif (( ASSUME_YES )) || [[ ! -t 0 ]] || [[ $quiet == 1 ]]; then
        ACTION=update
    else
        ask_update_or_rebuild
    fi
    if [[ $ACTION == update && ${#CHANGES[@]} == 0 ]]; then
        ACTION=none
    fi
}

detect_changes
if (( HAVE_STATE || LEGACY )); then
    show_earlier_install
fi

if (( DRY_RUN )); then
    decide_action 1
    info "Cuterfish $CUTERFISH_VERSION dry run: no changes were made."
    info "System: $DISTRO_NAME (package manager: $PKG)"
    info "Mode: $MODE | desktop: $BUILD_DESKTOP | theme: $APPLY_ENHANCEMENTS | greeter: $INSTALL_GREETER"
    info "Dependencies: $([[ $INSTALL_DEPS == 1 ]] && echo "install with $PKG" || echo "skipped (--skip-deps)")"
    info "Repositories: $REPO_BASE/<repo>.git"
    info "Work directory: $WORKDIR"
    info "Build jobs: ${JOBS:-auto}"
    case $ACTION in
        none)    info "Action: nothing to do (up to date; --rebuild forces a rebuild)" ;;
        install) info "Action: full install" ;;
        update)
            if (( HAVE_STATE || LEGACY )) && [[ $OPT_ACTION != update ]] && (( ! ASSUME_YES )) && [[ -t 0 ]]; then
                info "Action: would ask: 1) Update (apply only the changes) or 2) Rebuild (clean rebuild) [default: Update]"
            else
                info "Action: Update (apply only the changes since the last install)"
            fi
            ;;
        rebuild) info "Action: Rebuild (clean rebuild of Cutefish from the sources)" ;;
        blocked) info "Action: Update is not offered (the work directory has no Cutefish clones or build trees from the earlier install yet; an Update would build the whole desktop again here). Use -d <earlier work directory> to Update the earlier install, or --rebuild to build from scratch here." ;;
    esac
    exit 0
fi

decide_action 0
case $ACTION in
    update)  info "Selected: Update (apply only the changes since the last install)" ;;
    rebuild) info "Selected: Rebuild (clean rebuild of Cutefish from the sources)" ;;
    install) info "Selected: full install" ;;
    cancel)  info "Cancelled: nothing was changed."; exit 0 ;;
esac
if [[ $ACTION == none ]]; then
    info "Cuterfish is up to date: nothing changed since the install in $WORKDIR."
    printf '  Use %s --rebuild to build Cutefish again from scratch.\n' "$SCRIPT_NAME"
    exit 0
fi

init_root

mkdir -p "$WORKDIR" || die "Cannot create the work directory: $WORKDIR"
WORKDIR=$(cd "$WORKDIR" && pwd -P)
[[ $WORKDIR != / ]] || die "Refusing to use / as the work directory."

LOG="$WORKDIR/install.log"
exec > >(tee "$LOG") 2>&1
if [[ $ACTION == update ]]; then
    info "Cuterfish $CUTERFISH_VERSION installer on $DISTRO_NAME ($PKG)"
    info "Mode: $MODE | action: Update (apply only the changes since the last install) | work directory: $WORKDIR"
    info "Changes applied in this run:"
    for c in "${CHANGES[@]}"; do
        printf '    - %s\n' "$(change_label "$c")"
    done
elif [[ $ACTION == rebuild ]]; then
    info "Cuterfish $CUTERFISH_VERSION installer on $DISTRO_NAME ($PKG)"
    info "Mode: $MODE | action: Rebuild (clean rebuild of Cutefish) | work directory: $WORKDIR"
else
    info "Cuterfish $CUTERFISH_VERSION installer on $DISTRO_NAME ($PKG)"
    info "Mode: $MODE | action: full install | work directory: $WORKDIR"
fi

if (( ! INSTALL_DEPS )); then
    info "Skipping package installation (--skip-deps)."
fi

DO_FULL=0
if [[ $ACTION == install || $ACTION == rebuild ]]; then
    DO_FULL=1
else
    plan_update
fi
if [[ $ACTION == rebuild ]]; then
    info "Rebuild: cleaning the build trees and resetting the Cutefish sources"
    rm -rf "$WORKDIR/build"
    for repo in "${CLONE_REPOS[@]}"; do
        if [[ -d $WORKDIR/$repo/.git ]]; then
            git -C "$WORKDIR/$repo" reset --quiet --hard HEAD || die "Cannot reset $WORKDIR/$repo."
            git -C "$WORKDIR/$repo" clean -fdq -e third_party || die "Cannot clean $WORKDIR/$repo."
        fi
    done
fi
if (( DO_FULL )); then
    fresh_new_fps
fi
GUARD_DONE=0
HELPER_DONE=0
THEME_DONE=0
FIREFOX_DONE=0
GREETER_DONE=0
KEPT_GREETER=0

# ---------------------------------------------------------------------------
# Packages (one list per package manager)
# ---------------------------------------------------------------------------

ARCH_BUILD_PKGS=(
    base-devel git cmake ninja clang pkgconf python gettext curl minisign
    wayland wayland-protocols libglvnd libxkbcommon systemd-libs systemd mesa
    fontconfig freetype2 harfbuzz icu libpng libjpeg-turbo expat
    libwebp libtiff libheif libjxl lcms2 openjpeg2 highway abseil-cpp
    pipewire libdrm libva ffmpeg libinput seatd pam
    libarchive fuse3 libmtp smbclient libssh libzip
    libxcursor libxcrypt pcre2 gtk-update-icon-cache
)
ARCH_RUNTIME_PKGS=(
    seatd accountsservice polkit gsettings-desktop-schemas dconf glib2
    xdg-user-dirs xdg-utils jq
    networkmanager bluez bluez-utils upower power-profiles-daemon udisks2
    fuse3 pipewire pipewire-pulse wireplumber gnome-keyring
    xdg-desktop-portal xdg-desktop-portal-gtk
    adwaita-icon-theme desktop-file-utils hicolor-icon-theme shared-mime-info
    gvfs gvfs-smb
    e2fsprogs exfatprogs dosfstools ntfs-3g btrfs-progs xfsprogs
)
APT_BUILD_PKGS=(
    build-essential git cmake ninja-build clang pkg-config python3 gettext curl minisign
    libwayland-dev wayland-protocols libglvnd-dev libxkbcommon-dev libsystemd-dev
    libgl1-mesa-dev libegl-dev libgles-dev libgbm-dev mesa-common-dev
    libfontconfig-dev libfreetype-dev libharfbuzz-dev libicu-dev libpng-dev libjpeg-dev libexpat1-dev
    libwebp-dev libtiff-dev libheif-dev libjxl-dev liblcms2-dev libopenjp2-7-dev libhwy-dev libabsl-dev
    libpipewire-0.3-dev libdrm-dev libva-dev libavcodec-dev libavformat-dev libavutil-dev libswscale-dev
    libinput-dev libseat-dev libpam0g-dev
    libarchive-dev libfuse3-dev libmtp-dev libsmbclient-dev libssh-dev libzip-dev libcurl4-openssl-dev
    libxcursor-dev libcrypt-dev libpcre2-dev gtk-update-icon-cache
)
APT_RUNTIME_PKGS=(
    seatd accountsservice polkitd gsettings-desktop-schemas dconf-cli libglib2.0-bin
    xdg-user-dirs xdg-utils jq
    network-manager bluez upower power-profiles-daemon udisks2
    fuse3 pipewire pipewire-pulse wireplumber gnome-keyring
    xdg-desktop-portal xdg-desktop-portal-gtk
    adwaita-icon-theme desktop-file-utils hicolor-icon-theme shared-mime-info
    gvfs gvfs-backends
    e2fsprogs exfatprogs dosfstools ntfs-3g btrfs-progs xfsprogs
)
DNF_BUILD_PKGS=(
    gcc-c++ git cmake ninja-build clang pkgconf-pkg-config python3 gettext curl minisign
    wayland-devel wayland-protocols-devel libglvnd-devel libxkbcommon-devel systemd-devel
    mesa-libGL-devel mesa-libEGL-devel mesa-libGLES-devel mesa-libgbm-devel
    fontconfig-devel freetype-devel harfbuzz-devel libicu-devel libpng-devel libjpeg-turbo-devel expat-devel
    libwebp-devel libtiff-devel libheif-devel libjxl-devel lcms2-devel openjpeg2-devel highway-devel abseil-cpp-devel
    pipewire-devel libdrm-devel libva-devel ffmpeg-free-devel libinput-devel libseat-devel pam-devel
    libarchive-devel fuse3-devel libmtp-devel libsmbclient-devel libssh-devel libzip-devel libcurl-devel
    libXcursor-devel libxcrypt-devel pcre2-devel gtk-update-icon-cache
)
DNF_RUNTIME_PKGS=(
    seatd accountsservice polkit gsettings-desktop-schemas dconf glib2
    xdg-user-dirs xdg-utils jq
    NetworkManager bluez upower power-profiles-daemon udisks2
    fuse3 pipewire pipewire-pulseaudio wireplumber gnome-keyring
    xdg-desktop-portal xdg-desktop-portal-gtk
    adwaita-icon-theme desktop-file-utils hicolor-icon-theme shared-mime-info
    gvfs gvfs-smb
    e2fsprogs exfatprogs dosfstools ntfs-3g btrfs-progs xfsprogs
)
ZYPPER_BUILD_PKGS=(
    gcc-c++ git cmake ninja clang pkg-config python3 gettext-tools curl minisign
    wayland-devel wayland-protocols-devel libglvnd-devel libxkbcommon-devel systemd-devel
    Mesa-libGL-devel Mesa-libEGL-devel Mesa-libGLESv2-devel Mesa-libGLESv3-devel libgbm-devel
    fontconfig-devel freetype2-devel harfbuzz-devel libicu-devel libpng16-devel libjpeg8-devel libexpat-devel
    libwebp-devel libtiff-devel libheif-devel libjxl-devel liblcms2-devel openjpeg2-devel highway-devel abseil-cpp-devel
    pipewire-devel libdrm-devel libva-devel libinput-devel seatd-devel pam-devel
    libarchive-devel fuse3-devel libmtp-devel samba-devel libssh-devel libzip-devel libcurl-devel
    libXcursor-devel libxcrypt-devel pcre2-devel gtk2-tools
    'pkgconfig(libavcodec)' 'pkgconfig(libavformat)' 'pkgconfig(libavutil)' 'pkgconfig(libswscale)' 'pkgconfig(libswresample)'
)
ZYPPER_RUNTIME_PKGS=(
    seatd accountsservice polkit gsettings-desktop-schemas dconf glib2-tools
    xdg-user-dirs xdg-utils jq
    NetworkManager bluez upower power-profiles-daemon udisks2
    fuse3 pipewire pipewire-pulseaudio wireplumber gnome-keyring
    xdg-desktop-portal xdg-desktop-portal-gtk
    adwaita-icon-theme desktop-file-utils hicolor-icon-theme shared-mime-info
    gvfs gvfs-backends
    e2fsprogs exfatprogs dosfstools ntfs-3g btrfs-progs xfsprogs
)

if (( BUILD_DESKTOP )); then
    if [[ $MODE == full ]]; then
        case $PKG in
            pacman) ARCH_BUILD_PKGS+=(qt6-base qt6-declarative qt6-tools librsvg mpv libical) ;;
            # Qt private headers are a separate package on Debian/Ubuntu (Qt6::GuiPrivate).
            apt-get) APT_BUILD_PKGS+=(qt6-base-dev qt6-base-private-dev qt6-declarative-dev qt6-declarative-private-dev qt6-tools-dev qml6-module-qtquick-controls qml6-module-qtquick-templates qml6-module-qtquick-dialogs qml6-module-qtquick-layouts qml6-module-qtquick-window qml6-module-qtquick-shapes librsvg2-dev libmpv-dev libical-dev) ;;
            dnf) DNF_BUILD_PKGS+=(qt6-qtbase-devel qt6-qtbase-private-devel qt6-qtdeclarative-devel qt6-qttools-devel librsvg2-devel mpv-libs-devel libical-devel) ;;
            zypper) ZYPPER_BUILD_PKGS+=(qt6-base-devel qt6-base-private-devel qt6-declarative-devel qt6-declarative-private-devel qt6-tools-devel librsvg-devel mpv-devel libical-devel) ;;
        esac
    fi
    if (( ENABLE_XWAYLAND )); then
        case $PKG in
            pacman) ARCH_BUILD_PKGS+=(libxcb); ARCH_RUNTIME_PKGS+=(xorg-xwayland) ;;
            apt-get) APT_BUILD_PKGS+=(libxcb1-dev libxcb-composite0-dev libxcb-shape0-dev libxcb-sync-dev libxcb-xfixes0-dev); APT_RUNTIME_PKGS+=(xwayland) ;;
            dnf) DNF_BUILD_PKGS+=(libxcb-devel); DNF_RUNTIME_PKGS+=(xorg-x11-server-Xwayland) ;;
            zypper) ZYPPER_BUILD_PKGS+=(libxcb-devel); ZYPPER_RUNTIME_PKGS+=(xwayland) ;;
        esac
    fi
fi
install_deps() {
    local -a pkgs
    case $PKG in
        pacman)
            pkgs=("${ARCH_BUILD_PKGS[@]}" "${ARCH_RUNTIME_PKGS[@]}")
            info "Installing packages with pacman (a full system upgrade is included)."
            as_root pacman -Syu --needed --noconfirm "${pkgs[@]}"
            ;;
        apt-get)
            pkgs=("${APT_BUILD_PKGS[@]}" "${APT_RUNTIME_PKGS[@]}")
            info "Installing packages with apt-get."
            as_root env DEBIAN_FRONTEND=noninteractive apt-get update
            # Package names differ a little between Debian and Ubuntu; install one
            # by one if the whole set cannot be resolved.
            if ! as_root env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends "${pkgs[@]}"; then
                warn "Installing the whole package set failed; trying each package alone."
                for pkg in "${pkgs[@]}"; do
                    as_root env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends "$pkg" || \
                        warn "Package not available on this system: $pkg"
                done
            fi
            ;;
        dnf)
            pkgs=("${DNF_BUILD_PKGS[@]}" "${DNF_RUNTIME_PKGS[@]}")
            info "Installing packages with dnf."
            as_root dnf install -y "${pkgs[@]}"
            ;;
        zypper)
            pkgs=("${ZYPPER_BUILD_PKGS[@]}" "${ZYPPER_RUNTIME_PKGS[@]}")
            info "Installing packages with zypper."
            as_root zypper --non-interactive install --no-recommends "${pkgs[@]}"
            ;;
    esac
}

# Builds the full package set with the package manager (and stops when it fails).
install_package_set() {
    if (( INSTALL_DEPS )); then
        if [[ $IS_ARCH == 1 ]]; then
            old_pkgs=$(pacman -Qq 'cutefish-*' fishui libcutefish 2>/dev/null || true)
            if [[ -n $old_pkgs ]]; then
                while IFS= read -r pkg; do
                    [[ -n $pkg ]] && printf '  %s\n' "$pkg" >&2
                done <<< "$old_pkgs"
                die "Old AUR Cutefish packages are installed (listed above). They conflict with Cutefish 1.0. Remove them first: sudo pacman -Rns <packages>"
            fi
            if pacman -Qq pulseaudio >/dev/null 2>&1 && ! pacman -Qq pipewire-pulse >/dev/null 2>&1; then
                die "pulseaudio conflicts with pipewire-pulse, which Cutefish needs. Replace it first: sudo pacman -Syu pipewire-pulse"
            fi
            if pacman -Qq pipewire-media-session >/dev/null 2>&1 && ! pacman -Qq wireplumber >/dev/null 2>&1; then
                die "pipewire-media-session conflicts with wireplumber, which Cutefish needs. Replace it first: sudo pacman -Syu wireplumber"
            fi
        fi
        info "Package set: $DISTRO_NAME, mode $MODE"
        install_deps || die "Package installation failed. Install the build dependencies yourself and rerun with --skip-deps."
    fi
}

# Prints the first missing build command or pkg-config module (returns 0), or
# returns 1 when everything a Cutefish build needs is present.
build_prereqs_missing() {
    local cmd module
    for cmd in git cmake ninja clang pkg-config python3 curl minisign gettext msgfmt; do
        if ! command -v "$cmd" >/dev/null 2>&1; then
            printf 'command %s (rerun without --skip-deps or install it yourself)' "$cmd"
            return 0
        fi
    done
    for module in 'wayland-client >= 1.23' 'wayland-protocols >= 1.39' 'libpipewire-0.3 >= 0.3.65' 'egl' 'glesv2' 'xkbcommon' 'libsystemd' 'gbm' 'libdrm' 'libinput' 'xcb'; do
        if [[ $module == xcb ]] && (( ! ENABLE_XWAYLAND )); then
            continue
        fi
        if ! pkg-config --exists "$module"; then
            printf 'pkg-config module %s' "$module"
            return 0
        fi
    done
    return 1
}

if (( DO_FULL )); then
    install_package_set
    if (( BUILD_DESKTOP )); then
        missing=$(build_prereqs_missing || true)
        if [[ -n $missing ]]; then
            die "Required build $missing is missing."
        fi
        info "All required build packages and pkg-config modules are present."
    fi
elif (( BUILD_DESKTOP && UPD_DESKTOP )); then
    # Update with projects to build: install the package set only when a build
    # prerequisite is missing.
    missing=$(build_prereqs_missing || true)
    if [[ -n $missing ]]; then
        if (( INSTALL_DEPS )); then
            info "Build prerequisite missing: $missing. Installing the package set."
            install_package_set
            missing=$(build_prereqs_missing || true)
        fi
        if [[ -n $missing ]]; then
            die "Required build $missing is missing. Install the build dependencies, then run the update again."
        fi
    fi
    info "All required build packages and pkg-config modules are present."
fi

# ---------------------------------------------------------------------------
# Disk space and jobs
# ---------------------------------------------------------------------------

if (( BUILD_DESKTOP )) && { (( DO_FULL )) || (( UPD_DESKTOP )); }; then
    free_kib=$(df -Pk "$WORKDIR" | awk 'NR == 2 { print $4 }')
    if [[ $MODE == full ]]; then min_free_kib=$(( 10 * 1024 * 1024 )); else min_free_kib=$(( 5 * 1024 * 1024 )); fi
    if (( free_kib < min_free_kib )); then
        die "Not enough free disk space in $WORKDIR: $(( free_kib / 1024 )) MiB available, $(( min_free_kib / 1024 )) MiB needed."
    elif (( free_kib < 15 * 1024 * 1024 )); then
        warn "Only $(( free_kib / 1024 )) MiB free in $WORKDIR. 15 GiB or more is recommended."
    fi
fi

if [[ -z $JOBS ]]; then
    cpus=$(nproc)
    mem_gib=$(awk '/^MemTotal:/ { print int($2 / 1048576) }' /proc/meminfo)
    # Each compile job needs about 0.7-1 GiB at peak (Skia, PDFium): allow
    # three jobs per 4 GiB so 8 GiB machines use 6 jobs, not 4.
    mem_jobs=$(( (mem_gib * 3) / 4 ))
    (( mem_jobs < 1 )) && mem_jobs=1
    JOBS=$cpus
    (( mem_jobs < JOBS )) && JOBS=$mem_jobs
    (( JOBS < 1 )) && JOBS=1
fi
info "Using $JOBS parallel compile job(s)."

# ---------------------------------------------------------------------------
# Cutefish desktop: clone, overlay, build
# (the repository lists BASE_REPOS, OPTIONAL_REPOS, CLONE_REPOS and
#  BUILD_ORDER are set next to the change detection at the top)
# ---------------------------------------------------------------------------

clone_or_update_repo() {
    local repo=$1
    local url="$REPO_BASE/$repo.git"
    local dest="$WORKDIR/$repo"

    if [[ -d "$dest/.git" ]]; then
        if ! git -C "$dest" diff --quiet || ! git -C "$dest" diff --cached --quiet; then
            # A rerun after an interrupted install: the overlay (or a failed
            # build step) left changes in the clone. Reset it; the overlay is
            # applied again right after. Downloaded sources (third_party) stay.
            info "Resetting $repo to the upstream state"
            git -C "$dest" reset --quiet --hard HEAD || die "Cannot reset $dest."
            git -C "$dest" clean -fdq -e third_party || die "Cannot clean $dest."
        fi
        info "Updating $repo"
        git -C "$dest" remote set-url origin "$url"
        retry git -C "$dest" fetch --depth 1 origin main
        if ! git -C "$dest" merge --ff-only FETCH_HEAD >/dev/null 2>&1; then
            # A --depth 1 clone shares no history with a newer upstream commit,
            # so a fast-forward is impossible: switch the shallow clone to it.
            info "Upstream moved; switching $repo to the latest commit"
            git -C "$dest" reset --quiet --hard FETCH_HEAD || \
                die "Cannot update $repo in $dest. Move it away, then rerun."
        fi
    elif [[ -e "$dest" ]]; then
        die "$dest exists but is not a git clone of $repo. Move it away, then rerun."
    else
        info "Cloning $repo"
        retry git clone --quiet --depth 1 --branch main "$url" "$dest"
    fi
}

# Update: make sure the clone exists; an existing clone is left as it is (the
# overlay already applied to it stays, nothing is fetched or reset).
clone_missing_repo() {
    local repo=$1
    local url="$REPO_BASE/$repo.git"
    local dest="$WORKDIR/$repo"
    if [[ -d "$dest/.git" ]]; then
        return 0
    fi
    if [[ -e "$dest" ]]; then
        die "$dest exists but is not a git clone of $repo. Move it away, then rerun."
    fi
    info "Cloning $repo"
    retry git clone --quiet --depth 1 --branch main "$url" "$dest"
}

apply_overlay() {
    local repo=$1
    local src="$OVERLAY_DIR/$repo"
    [[ -d "$src" ]] || return 0
    local dest="$WORKDIR/$repo"
    # Upstream calls the settings repository "settings"; the overlay directory is cutefish-settings.
    [[ $repo == cutefish-settings ]] && dest="$WORKDIR/settings"
    info "Applying the Cuterfish sources to $repo"
    # Copy only new or changed files and refresh their timestamps, so a second
    # run does not rebuild objects whose sources did not change.
    local rel
    while IFS= read -r -d '' rel; do
        rel=${rel#./}
        if [[ ! -f "$dest/$rel" ]] || ! cmp -s "$src/$rel" "$dest/$rel"; then
            mkdir -p "$(dirname "$dest/$rel")"
            cp -p "$src/$rel" "$dest/$rel"
            touch "$dest/$rel"
        fi
    done < <(cd "$src" && find . -type f -print0)
}

download_signed() {
    local file=$1 url=$2 key=$3 attempt

    for attempt in 1 2; do
        if [[ ! -f "$file" ]]; then
            info "Downloading $file"
            retry curl -fL --retry 3 --retry-delay 3 --connect-timeout 20 -o "$file.part" "$url"
            mv -f "$file.part" "$file"
        fi
        if [[ ! -f "$file.minisig" ]]; then
            retry curl -fL --retry 3 --retry-delay 3 --connect-timeout 20 -o "$file.minisig.part" "$url.minisig"
            mv -f "$file.minisig.part" "$file.minisig"
        fi
        if minisign -Vm "$file" -P "$key" >/dev/null 2>&1; then
            return 0
        fi
        warn "Signature check failed for $file. Downloading it again."
        rm -f "$file" "$file.minisig"
    done
    die "Could not download a valid copy of $file"
}

install_ghostty_vt() {
    local dir="$WORKDIR/ghostty-vt"
    local zigdir="zig-x86_64-linux-$ZIG_VERSION"
    local base="https://release.files.ghostty.org/libghostty-vt/$GHOSTTY_VERSION"
    local stage installed

    installed=$(pkg-config --modversion cutefish-ghostty-vt 2>/dev/null || true)
    if [[ $installed == "$GHOSTTY_VERSION" && \
          -f /usr/lib/cutefish-ghostty-vt/libghostty-vt.a && \
          -d /usr/include/cutefish-ghostty-vt ]]; then
        info "libghostty-vt $GHOSTTY_VERSION is already installed; skipping its build."
        return 0
    fi

    info "Building libghostty-vt $GHOSTTY_VERSION (static library for Terminal)"
    mkdir -p "$dir"
    cd "$dir"

    download_signed "$zigdir.tar.xz" "https://ziglang.org/download/$ZIG_VERSION/$zigdir.tar.xz" "$ZIG_KEY"
    download_signed "libghostty-vt-$GHOSTTY_VERSION.tar.gz" "$base/libghostty-vt-$GHOSTTY_VERSION.tar.gz" "$GHOSTTY_KEY"
    download_signed "libghostty-vt-$GHOSTTY_VERSION-deps.tar.gz" "$base/libghostty-vt-$GHOSTTY_VERSION-deps.tar.gz" "$GHOSTTY_KEY"

    if [[ ! -x "$zigdir/zig" ]]; then
        rm -rf "$zigdir"
        tar --no-same-owner -xJf "$zigdir.tar.xz"
    fi
    [[ -x "$zigdir/zig" ]] || die "Zig did not extract correctly in $dir."

    tar --no-same-owner -xzf "libghostty-vt-$GHOSTTY_VERSION.tar.gz"
    tar --no-same-owner -xzf "libghostty-vt-$GHOSTTY_VERSION-deps.tar.gz"
    rm -rf stage
    info "Compiling libghostty-vt (this can take several minutes)."

    (
        cd "libghostty-vt-$GHOSTTY_VERSION"
        DESTDIR="$dir/stage" "../$zigdir/zig" build --prefix /usr \
            --prefix-lib-dir lib/cutefish-ghostty-vt \
            --prefix-include-dir include/cutefish-ghostty-vt \
            --system "../libghostty-vt-$GHOSTTY_VERSION-deps" \
            -Doptimize=ReleaseFast
    )

    stage="$dir/stage/usr"
    [[ -f "$stage/lib/cutefish-ghostty-vt/libghostty-vt.a" ]] || \
        die "libghostty-vt build did not produce libghostty-vt.a."
    [[ -d "$stage/include/cutefish-ghostty-vt" ]] || \
        die "libghostty-vt build did not install its headers."

    as_root install -Dm644 "$stage/lib/cutefish-ghostty-vt/libghostty-vt.a" \
        /usr/lib/cutefish-ghostty-vt/libghostty-vt.a
    as_root rm -rf /usr/include/cutefish-ghostty-vt
    as_root install -d /usr/include/cutefish-ghostty-vt
    as_root cp -a "$stage/include/cutefish-ghostty-vt/." /usr/include/cutefish-ghostty-vt/

    cat > "$dir/cutefish-ghostty-vt.pc" <<EOF
libdir=/usr/lib/cutefish-ghostty-vt
includedir=/usr/include/cutefish-ghostty-vt

Name: cutefish-ghostty-vt
Description: libghostty-vt, static, for building Cutefish
Version: $GHOSTTY_VERSION
Cflags: -I\${includedir} -DGHOSTTY_STATIC
Libs: -L\${libdir} -lghostty-vt -lm
EOF
    as_root install -Dm644 "$dir/cutefish-ghostty-vt.pc" /usr/share/pkgconfig/cutefish-ghostty-vt.pc

    installed=$(pkg-config --modversion cutefish-ghostty-vt 2>/dev/null || true)
    [[ $installed == "$GHOSTTY_VERSION" ]] || \
        die "pkg-config found cutefish-ghostty-vt '$installed' after install; expected $GHOSTTY_VERSION."
    info "libghostty-vt $GHOSTTY_VERSION installed."
}

install_lzfse() {
    local dir="$WORKDIR/lzfse"
    local tarball="lzfse-$LZFSE_VERSION.tar.gz"
    local source="lzfse-lzfse-$LZFSE_VERSION"

    if [[ -f /usr/include/lzfse.h ]] && \
       { [[ -f /usr/lib/liblzfse.a ]] || [[ -f /usr/lib/liblzfse.so ]]; }; then
        info "LZFSE is already installed; skipping its build."
        return 0
    fi

    info "Building LZFSE $LZFSE_VERSION (needed by File Manager)"
    mkdir -p "$dir"
    cd "$dir"
    if [[ ! -f "$tarball" ]]; then
        retry curl -fL --retry 3 --retry-delay 3 --connect-timeout 20 -o "$tarball.part" \
            "https://github.com/lzfse/lzfse/archive/lzfse-$LZFSE_VERSION.tar.gz"
        mv -f "$tarball.part" "$tarball"
    fi
    printf '%s  %s\n' "$LZFSE_SHA256" "$tarball" | sha256sum -c - >/dev/null || {
        rm -f "$tarball"
        die "Checksum mismatch for $tarball. Run the script again to download it."
    }

    rm -rf "$source"
    tar --no-same-owner -xzf "$tarball"
    make -C "$source"
    [[ -f "$source/build/bin/liblzfse.a" && -f "$source/build/bin/lzfse" ]] || \
        die "LZFSE build did not produce liblzfse.a."

    as_root install -Dm755 "$source/build/bin/lzfse" /usr/bin/lzfse
    as_root install -Dm644 "$source/src/lzfse.h" /usr/include/lzfse.h
    as_root install -Dm644 "$source/build/bin/liblzfse.a" /usr/lib/liblzfse.a
    as_root install -Dm644 "$source/LICENSE" /usr/share/licenses/lzfse/LICENSE
    info "LZFSE $LZFSE_VERSION installed."
}

build_project() {
    local repo=$1
    local parallel=$2
    shift 2
    local src="$WORKDIR/$repo"
    local bld="$WORKDIR/build/$repo"

    [[ -f "$src/CMakeLists.txt" ]] || die "Missing source file: $src/CMakeLists.txt"
    info "Building $repo with $parallel job(s)"
    local flags=(-DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF)
    # A fast linker (mold, lld) cuts the long final link of the Qt and Skia
    # binaries; both are optional and only used when installed.
    if command -v mold >/dev/null 2>&1; then
        flags+=(-DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=mold -DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=mold)
    elif command -v ld.lld >/dev/null 2>&1; then
        flags+=(-DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld -DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=lld)
    fi
    # ccache makes a second install (or a rebuild after an update of the
    # sources) skip every object file that did not change.
    if command -v ccache >/dev/null 2>&1; then
        flags+=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
    fi
    cmake -S "$src" -B "$bld" -G Ninja "${flags[@]}" "$@"
    cmake --build "$bld" --parallel "$parallel"
    as_root cmake --install "$bld"
}

# Builds the given projects in parallel (one compile job each, at most JOBS
# projects at the same time) and installs them.
build_level() {
    local -a repos=("$@")
    local count=${#repos[@]}
    local per=$(( JOBS / count ))
    (( per < 1 )) && per=1
    local -a pids=()
    local failed=0 repo pid extra_args
    for repo in "${repos[@]}"; do
        # At most JOBS projects compile at the same time, each with one job:
        # a 4 GiB machine with JOBS=3 never starts twelve compilers at once.
        while (( ${#pids[@]} >= JOBS )); do
            wait "${pids[0]}" || failed=1
            pids=("${pids[@]:1}")
        done
        extra_args=()
        if [[ $repo == cutefish-compositor ]]; then
            if (( ENABLE_XWAYLAND )); then
                extra_args+=(-DCUTEFISH_ENABLE_XWAYLAND=ON)
            else
                extra_args+=(-DCUTEFISH_ENABLE_XWAYLAND=OFF)
            fi
            # The MacShell greeter replaces Cutefish's own lock screen unless
            # the user asked to keep the Cutefish greeter (or no greeter).
            if (( INSTALL_GREETER && ! KEEP_CUTEFISH_GREETER )); then
                extra_args+=(-DCUTEFISH_MACSHELL_GREETER=ON)
            else
                extra_args+=(-DCUTEFISH_MACSHELL_GREETER=OFF)
            fi
        fi
        if [[ $repo == qt-plugins ]]; then
            qtpaths=$(command -v qtpaths6 || true)
            if [[ -z $qtpaths && -x /usr/lib/qt6/bin/qtpaths6 ]]; then
                qtpaths=/usr/lib/qt6/bin/qtpaths6
            fi
            [[ -n $qtpaths ]] || die "qtpaths6 was not found. Install Qt 6 (qt6-base / qt6-qtbase-devel)."
            extra_args+=(-DQT_PATHS_EXECUTABLE="$qtpaths")
        fi
        (
            build_project "$repo" "$per" "${extra_args[@]}"
        ) > "$WORKDIR/build-$repo.log" 2>&1 &
        pids+=("$!")
    done
    for pid in "${pids[@]}"; do
        wait "$pid" || failed=1
    done
    if (( failed )); then
        for repo in "${repos[@]}"; do
            [[ -s $WORKDIR/build-$repo.log ]] && { info "Last lines of $repo:"; tail -n 12 "$WORKDIR/build-$repo.log"; }
        done
        die "A build in this step failed. The full output of each project is in $WORKDIR/build-<repo>.log."
    fi
}

if (( BUILD_DESKTOP )) && { (( DO_FULL )) || (( UPD_DESKTOP )); }; then
    level0=()
    level1=()
    level2=()
    if (( DO_FULL )); then
        # ---- full install / rebuild: fetch everything, apply every overlay, build all ----
        # Clone and update the repositories at the same time; each one is a
        # network-bound shallow fetch, so doing them one after another only waits.
        info "Fetching the Cutefish repositories in parallel"
        clone_pids=()
        clone_failed=0
        for repo in "${CLONE_REPOS[@]}"; do
            clone_or_update_repo "$repo" > "$WORKDIR/clone-$repo.log" 2>&1 &
            clone_pids+=("$!")
        done
        for pid in "${clone_pids[@]}"; do
            wait "$pid" || clone_failed=1
        done
        if (( clone_failed )); then
            for repo in "${CLONE_REPOS[@]}"; do
                [[ -s $WORKDIR/clone-$repo.log ]] && tail -n 3 "$WORKDIR/clone-$repo.log"
            done
            die "Cloning or updating a Cutefish repository failed. See $WORKDIR/clone-*.log"
        fi
        for repo in cutefish-toolkit cutefish-settings cutefish-compositor cutefish-core; do
            apply_overlay "$repo"
        done

        # Skia and PDFium are independent downloads: fetch both at once.
        info "Fetching pinned Skia and PDFium sources in parallel"
        retry bash "$WORKDIR/cutefish-toolkit/scripts/fetch-skia.sh" > "$WORKDIR/fetch-skia.log" 2>&1 &
        fetch_skia_pid=$!
        retry bash "$WORKDIR/cutefish-framework/scripts/fetch-pdfium.sh" > "$WORKDIR/fetch-pdfium.log" 2>&1 &
        fetch_pdfium_pid=$!
        fetch_failed=0
        wait "$fetch_skia_pid" || { fetch_failed=1; tail -n 10 "$WORKDIR/fetch-skia.log"; }
        wait "$fetch_pdfium_pid" || { fetch_failed=1; tail -n 10 "$WORKDIR/fetch-pdfium.log"; }
        (( fetch_failed )) && die "Fetching Skia or PDFium failed. See $WORKDIR/fetch-*.log"

        # libghostty-vt and LZFSE do not depend on each other or on Cutefish.
        install_ghostty_vt > "$WORKDIR/ghostty-vt-build.log" 2>&1 &
        ghostty_pid=$!
        install_lzfse > "$WORKDIR/lzfse-build.log" 2>&1 &
        lzfse_pid=$!
        helper_failed=0
        wait "$ghostty_pid" || { helper_failed=1; tail -n 10 "$WORKDIR/ghostty-vt-build.log"; }
        wait "$lzfse_pid" || { helper_failed=1; tail -n 10 "$WORKDIR/lzfse-build.log"; }
        (( helper_failed )) && die "Building libghostty-vt or LZFSE failed. See the logs in $WORKDIR."

        # Build the repositories in dependency levels. Everything inside a level
        # only needs the levels before it, so the projects compile at the same
        # time and share the JOBS compile jobs instead of waiting in a long chain.
        # Level 0: toolkit (Skia), icon theme, wallpapers. Level 1: framework
        # (PDFium). Level 2: core, apps, settings and the compositor. The optional
        # apps stay in archive order.
        for repo in "${BUILD_ORDER[@]}"; do
            case $repo in
                cutefish-toolkit|icons|wallpapers) level0+=("$repo") ;;
                cutefish-framework) level1+=("$repo") ;;
                *) level2+=("$repo") ;;
            esac
        done
        info "Building levels: 0 = toolkit, icons, wallpapers | 1 = framework | 2 = core, settings, apps and compositor"
    else
        # ---- update: only the projects whose sources changed (or that were never built) ----
        info "Update: building only the changed Cutefish projects: ${UPD_REPOS[*]}"
        if [[ ${ST_REPO_BASE:-$REPO_BASE} != "$REPO_BASE" ]]; then
            # --repo-base changed since the last install: the clones must come
            # from the new place before they are built.
            info "Repository base changed ($ST_REPO_BASE -> $REPO_BASE): updating the clones"
            for repo in "${CLONE_REPOS[@]}"; do
                clone_or_update_repo "$repo" || die "Updating $repo failed. See $WORKDIR/install.log"
            done
        else
            for repo in "${CLONE_REPOS[@]}"; do
                clone_missing_repo "$repo"
            done
        fi
        # Apply the Cuterfish sources to the projects that are built. The other
        # clones keep the sources of the last install.
        for repo in cutefish-toolkit cutefish-settings cutefish-compositor cutefish-core; do
            project="$repo"
            [[ $repo == cutefish-settings ]] && project=settings
            if [[ " ${UPD_REPOS[*]} " == *" $project "* ]]; then
                apply_overlay "$repo"
            fi
        done
        # Skia and PDFium are needed only when their project is built; the fetch
        # scripts skip a download that is already in the work directory.
        if [[ " ${UPD_REPOS[*]} " == *" cutefish-toolkit "* ]]; then
            info "Fetching the pinned Skia sources"
            retry bash "$WORKDIR/cutefish-toolkit/scripts/fetch-skia.sh" >> "$WORKDIR/fetch-skia.log" 2>&1 || {
                tail -n 10 "$WORKDIR/fetch-skia.log"
                die "Fetching Skia failed. See $WORKDIR/fetch-skia.log"
            }
        fi
        if [[ " ${UPD_REPOS[*]} " == *" cutefish-framework "* ]]; then
            info "Fetching the pinned PDFium sources"
            retry bash "$WORKDIR/cutefish-framework/scripts/fetch-pdfium.sh" >> "$WORKDIR/fetch-pdfium.log" 2>&1 || {
                tail -n 10 "$WORKDIR/fetch-pdfium.log"
                die "Fetching PDFium failed. See $WORKDIR/fetch-pdfium.log"
            }
        fi
        if [[ " ${UPD_REPOS[*]} " == *" terminal "* ]]; then
            install_ghostty_vt >> "$WORKDIR/ghostty-vt-build.log" 2>&1 || {
                tail -n 10 "$WORKDIR/ghostty-vt-build.log"
                die "Building libghostty-vt failed. See $WORKDIR/ghostty-vt-build.log"
            }
        fi
        if [[ " ${UPD_REPOS[*]} " == *" filemanager "* ]]; then
            install_lzfse >> "$WORKDIR/lzfse-build.log" 2>&1 || {
                tail -n 10 "$WORKDIR/lzfse-build.log"
                die "Building LZFSE failed. See $WORKDIR/lzfse-build.log"
            }
        fi
        for repo in "${UPD_REPOS[@]}"; do
            case $repo in
                cutefish-toolkit|icons|wallpapers) level0+=("$repo") ;;
                cutefish-framework) level1+=("$repo") ;;
                *) level2+=("$repo") ;;
            esac
        done
        info "Rebuilding in parallel: ${UPD_REPOS[*]}"
    fi

    if (( ${#level0[@]} > 0 )); then
        build_level "${level0[@]}"
    fi
    if (( ${#level1[@]} > 0 )); then
        build_level "${level1[@]}"
    fi
    if (( ${#level2[@]} > 0 )); then
        build_level "${level2[@]}"
    fi

    for file in \
        /usr/bin/cutefish-compositor \
        /usr/bin/cutefish-session \
        /usr/bin/cutefish-wayland-session \
        /usr/bin/cutefish-filemanager \
        /usr/share/wayland-sessions/cutefish-wayland.desktop; do
        [[ -e $file ]] || die "Install finished, but this file is missing: $file"
    done
    missing_libs=$(ldd /usr/bin/cutefish-compositor 2>/dev/null | awk '/not found/ {print $1}' | sort -u || true)
    if [[ -n $missing_libs ]]; then
        warn "The Cutefish compositor is missing shared libraries:"
        while IFS= read -r lib; do
            [[ -n $lib ]] && warn "  $lib"
        done <<< "$missing_libs"
        warn "Install the packages that provide them (libseat.so.1 comes from seatd), then log in again."
    fi
    info "Core session files are installed."

    # Built from the current sources: remember which parts are installed now.
    if (( DO_FULL )); then
        set_new_fp repos
        set_new_fp overlay_toolkit
        set_new_fp overlay_core
        set_new_fp overlay_settings
        set_new_fp overlay_compositor
    else
        for repo in cutefish-toolkit cutefish-core cutefish-settings cutefish-compositor; do
            project="$repo"
            [[ $repo == cutefish-settings ]] && project=settings
            if [[ " ${UPD_REPOS[*]} " == *" $project "* ]]; then
                set_new_fp "overlay_${repo#cutefish-}"
            fi
        done
        set_new_fp repos
    fi
fi

# ---------------------------------------------------------------------------
# MacShell login screen (greetd + sway + quickshell)
# ---------------------------------------------------------------------------

install_greeter() {
    # quickshell runs on Wayland and loads QtMultimedia + QtQuick.Effects QML modules.
    # Debian and Ubuntu split them into their own packages; without them the login
    # screen exits at once ("Could not find the Qt platform plugin wayland",
    # "module QtMultimedia is not installed").
    local need_pkgs=0
    { command -v qs >/dev/null 2>&1 && command -v sway >/dev/null 2>&1; } || need_pkgs=1
    if ! find /usr/lib /usr/lib64 -maxdepth 7 -name 'libqwayland-generic.so' -print -quit 2>/dev/null | grep -q .; then
        need_pkgs=1
    fi
    if (( need_pkgs )) && (( INSTALL_DEPS )); then
        info "Installing the login screen packages (greetd, sway, quickshell)."
        case $PKG in
            pacman) as_root pacman -S --needed --noconfirm greetd sway quickshell jq 2>/dev/null || true ;;
            apt-get) as_root env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends greetd sway quickshell jq qt6-wayland qml6-module-qtmultimedia qml6-module-qtquick-effects 2>/dev/null || true ;;
            dnf) as_root dnf install -y greetd sway quickshell jq qt6-qtwayland qt6-qtmultimedia 2>/dev/null || true ;;
            zypper) as_root zypper --non-interactive install --no-recommends greetd sway quickshell jq qt6-wayland libQt6Multimedia6 qt6-multimedia-imports 2>/dev/null || true ;;
        esac
    fi
    if ! command -v qs >/dev/null 2>&1 || ! command -v sway >/dev/null 2>&1; then
        warn "quickshell (qs) or sway is not installed: the MacShell login screen was skipped."
        warn "Install greetd, sway and quickshell, then run the installer again."
        # Not installed: the caller keeps the old greeter state, so a later run
        # (once qs and sway are installed) tries again.
        return 1
    fi
    info "Installing the MacShell login screen"
    as_root install -Dm755 "$GREETER_DIR/macshell-greeter" /usr/local/bin/macshell-greeter
    as_root install -Dm755 "$GREETER_DIR/macshell-greeter-sync" /usr/local/bin/macshell-greeter-sync
    # Every file of the greeter: the QML pages, the shaders, the fonts and the
    # run script (the lock screen is made of several files; a missing shader or
    # font leaves the greeter blank, so copy the whole directory).
    local stage
    stage=$(mktemp -d)
    cp -a "$GREETER_DIR/." "$stage/"
    rm -f "$stage/macshell-greeter" "$stage/macshell-greeter-sync"
    as_root rm -rf /usr/local/share/macshell-greeter
    as_root install -d -m 755 /usr/local/share/macshell-greeter
    as_root cp -a "$stage/." /usr/local/share/macshell-greeter/
    as_root chown -R root:root /usr/local/share/macshell-greeter
    as_root find /usr/local/share/macshell-greeter -type d -exec chmod 755 {} +
    as_root find /usr/local/share/macshell-greeter -type f -exec chmod 644 {} +
    as_root chmod 755 /usr/local/share/macshell-greeter/run-greeter.sh
    rm -rf "$stage"
    if ! id greeter >/dev/null 2>&1; then
        local greeter_shell=/usr/sbin/nologin
        [[ -x $greeter_shell ]] || greeter_shell=/usr/bin/nologin
        as_root useradd --system --no-create-home --shell "$greeter_shell" --comment "MacShell login screen" greeter
    fi
    as_root install -d -m 1777 /var/lib/macshell-greeter /var/lib/macshell-greeter/state /var/lib/macshell-greeter/users
    # greetd starts the login screen; keep an existing greetd config as backup.
    if [[ -f /etc/greetd/config.toml && ! -f /etc/greetd/config.toml.pre-cuterfish ]]; then
        as_root cp -a /etc/greetd/config.toml /etc/greetd/config.toml.pre-cuterfish
    fi
    as_root install -d /etc/greetd
    printf '%s\n' \
        '# Written by the Cuterfish installer: greeter -> MacShell login screen.' \
        '[terminal]' \
        'vt = 1' \
        '' \
        '[default_session]' \
        'command = "/usr/local/bin/macshell-greeter"' \
        'user = "greeter"' \
        > "$WORKDIR/greetd-config.toml"
    as_root install -m 644 "$WORKDIR/greetd-config.toml" /etc/greetd/config.toml
    # Refresh the login profile of the installing user, and on every login.
    target_user=${SUDO_USER:-${USER:-}}
    if [[ -n $target_user && $target_user != root && $target_user != greeter ]]; then
        as_root install -d -m 755 "/var/lib/macshell-greeter/users/$target_user"
        as_root install -d -o "$target_user" -g "$target_user" -m 755 "/var/lib/macshell-greeter/users/$target_user"
        # The installer runs as the normal user: su/runuser need root.
        as_root su -s /bin/sh "$target_user" -c /usr/local/bin/macshell-greeter-sync </dev/null >/dev/null 2>&1 || \
            as_root runuser -u "$target_user" -- /usr/local/bin/macshell-greeter-sync </dev/null >/dev/null 2>&1 || \
            warn "Could not run macshell-greeter-sync for $target_user now; it runs at the next login."
    fi
    cat > "$WORKDIR/macshell-greeter-sync.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=MacShell login screen sync
Comment=Copy the name, picture and wallpaper to the login screen
Exec=/usr/local/bin/macshell-greeter-sync
OnlyShowIn=Cutefish;
NoDisplay=true
X-GNOME-Autostart-enabled=true
EOF
    as_root install -Dm644 "$WORKDIR/macshell-greeter-sync.desktop" /etc/xdg/autostart/macshell-greeter-sync.desktop
    # greetd is the display manager: it takes the display-manager.service link
    # over from SDDM, GDM, LightDM and friends, so the MacShell greeter is the
    # only login screen (at boot, on log out, and after every lock handover).
    as_root systemctl enable --force greetd.service >/dev/null 2>&1 || \
        warn "Could not enable greetd.service; enable it yourself: sudo systemctl enable --force greetd"
    info "MacShell login screen installed (greetd -> /usr/local/bin/macshell-greeter)."
}
# The Launchpad's "Delete App" action removes an app through this helper.
install_app_removal_helper() {
    local helper="$SYSTEM_DIR/tools/cutefish-uninstall-app"
    if [[ ! -f $helper ]]; then
        warn "Missing $helper: the Launchpad's Delete App action will not work."
        return 0
    fi
    info "Installing the Launchpad app removal helper"
    as_root install -Dm755 "$helper" /usr/local/bin/cutefish-uninstall-app
    local rule="$WORKDIR/cutefish-uninstall-app.sudoers"
    printf '%s\n' 'ALL ALL=(root) NOPASSWD: /usr/local/bin/cutefish-uninstall-app --root-delete [A-Za-z0-9_.+@-]*' > "$rule"
    if command -v visudo >/dev/null 2>&1 && ! visudo -cf "$rule" >/dev/null 2>&1; then
        warn "The sudoers rule for cutefish-uninstall-app did not validate; system-wide apps will need a password prompt."
        return 0
    fi
    as_root install -Dm440 "$rule" /etc/sudoers.d/cutefish-uninstall-app
}

HELPER_DONE=0
if (( BUILD_DESKTOP )) && { (( DO_FULL )) || (( UPD_DO_HELPER )); }; then
    if install_app_removal_helper; then
        HELPER_DONE=1
    else
        warn "The Launchpad app removal helper could not be installed."
    fi
fi

if (( DO_FULL || UPD_DO_GREETER )) && (( INSTALL_GREETER && ! KEEP_CUTEFISH_GREETER )); then
    if install_greeter; then
        as_root rm -f /etc/cutefish/keep-cutefish-greeter
        GREETER_DONE=1
    else
        warn "The MacShell login screen could not be installed."
    fi
elif (( KEEP_CUTEFISH_GREETER )) && { (( DO_FULL )) || (( UPD_DO_KEEP_GREETER )); }; then
    info "Keeping the Cutefish greeter (--keep-cutefish-greeter): the MacShell login screen was not installed."
    as_root install -d /etc/cutefish
    as_root touch /etc/cutefish/keep-cutefish-greeter
    KEPT_GREETER=1
    # If greetd was the display manager from an earlier Cuterfish install,
    # hand it back to SDDM (the Cutefish greeter's usual login manager).
    if command -v sddm >/dev/null 2>&1; then
        as_root systemctl enable --force sddm.service >/dev/null 2>&1 || true
    fi
fi

# ---------------------------------------------------------------------------
# Cuterfish theme and desktop enhancements
# ---------------------------------------------------------------------------

if (( APPLY_ENHANCEMENTS )) && { (( DO_FULL )) || (( UPD_DO_THEME )); }; then
    info "Applying the Cuterfish theme and desktop enhancements"
    export CUTEFISH_RUN_TS=${CUTEFISH_RUN_TS:-$(date +%Y%m%d-%H%M%S)}
    export CUTEFISH_SETUP_DM=$SETUP_DM
    export CUTEFISH_ALLOW_ROOT=${CUTEFISH_ALLOW_ROOT:-0}
    if bash "$SYSTEM_DIR/60-apply-theme.sh"; then
        THEME_DONE=1
    else
        warn "Theme setup reported an error; see the log above."
    fi
    if (( INSTALL_GREETER && ! KEEP_CUTEFISH_GREETER )); then
        info "MacShell greeter replaces Cutefish's lock screen; the SDDM theme step was skipped."
    elif [[ $IS_ARCH == 1 ]] || command -v sddm >/dev/null 2>&1; then
        CUTEFISH_SETUP_DM=$SETUP_DM bash "$SYSTEM_DIR/71-install-sddm-liquid-glass.sh" || \
            warn "SDDM theme setup reported an error; see the log above."
    else
        info "SDDM is not installed; the SDDM theme step was skipped."
    fi
    # 60-apply-theme.sh also applies the Firefox Glass theme.
    FIREFOX_DONE=$THEME_DONE
fi

# Update where only the Firefox Glass files changed: apply Firefox alone.
if (( APPLY_ENHANCEMENTS )) && (( ! DO_FULL )) && (( UPD_DO_FIREFOX )) && (( ! UPD_DO_THEME )); then
    info "Applying the Firefox Glass theme"
    if bash "$SYSTEM_DIR/apply-firefox.sh"; then
        FIREFOX_DONE=1
    else
        warn "Firefox Glass setup reported an error; see the log above."
    fi
fi

# ---------------------------------------------------------------------------
# Display manager
# ---------------------------------------------------------------------------

DM_MESSAGE=
if (( DO_FULL || UPD_DO_GREETER || UPD_DO_KEEP_GREETER || UPD_DO_INSTALLER )); then
if (( INSTALL_GREETER && ! KEEP_CUTEFISH_GREETER )) && command -v greetd >/dev/null 2>&1; then
    # The MacShell greeter is the only login and lock screen; the compositor was
    # built with CUTEFISH_MACSHELL_GREETER for it.
    as_root systemctl enable --force greetd.service >/dev/null 2>&1 || true
    DM_MESSAGE="Reboot. The MacShell login screen (greetd) starts at boot; the power button and idle lock open it too."
elif (( SETUP_DM && BUILD_DESKTOP )); then
    enabled_dm=
    for unit in sddm gdm lightdm greetd ly cosmic-greeter lemurs regreet; do
        if systemctl is-enabled --quiet "$unit.service" 2>/dev/null; then
            enabled_dm=$unit
            break
        fi
    done
    if [[ -z $enabled_dm && ( -e /etc/systemd/system/display-manager.service || -L /etc/systemd/system/display-manager.service ) ]]; then
        enabled_dm=$(basename "$(readlink -f /etc/systemd/system/display-manager.service)" .service)
    fi
    if [[ -n $enabled_dm ]]; then
        info "Display manager '$enabled_dm' is already enabled. It was not changed."
        if [[ $enabled_dm == sddm ]]; then
            DM_MESSAGE="Log out or reboot. Log in with the Cutefish Liquid Glass SDDM theme, then choose \"Cutefish (Wayland)\"."
        else
            DM_MESSAGE="Log out. Choose \"Cutefish (Wayland)\" in the login screen, then log in."
        fi
    else
        if ! command -v sddm >/dev/null 2>&1 && (( INSTALL_DEPS )); then
            info "No enabled display manager was found. Installing SDDM."
            case $PKG in
                pacman) as_root pacman -S --needed --noconfirm sddm ;;
                apt-get) as_root env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends sddm ;;
                dnf) as_root dnf install -y sddm ;;
                zypper) as_root zypper --non-interactive install --no-recommends sddm ;;
            esac
        fi
        if command -v sddm >/dev/null 2>&1; then
            as_root systemctl enable sddm.service && DM_MESSAGE="Reboot. Choose \"Cutefish (Wayland)\" in SDDM, then log in."
        else
            DM_MESSAGE="No display manager is enabled. Install and enable one (for example SDDM), then choose \"Cutefish (Wayland)\"."
        fi
    fi
elif (( ! SETUP_DM )); then
    DM_MESSAGE="No display manager was touched (--no-dm). Enable one yourself before you log in."
else
    DM_MESSAGE="No desktop was built (--skip-desktop)."
fi
fi

# ---------------------------------------------------------------------------
# Update guard: keep the changes across system updates
# ---------------------------------------------------------------------------

install_update_guard() {
    local guard="$SYSTEM_DIR/tools/cuterfish-guard"
    if [[ ! -f $guard ]]; then
        warn "Missing $guard: system updates can undo the Cuterfish changes."
        return 0
    fi
    info "Installing the update guard (keeps the changes across system updates)"
    as_root install -Dm755 "$guard" /usr/local/bin/cuterfish-guard
    if [[ $IS_ARCH == 1 ]]; then
        as_root install -d /etc/pacman.d/hooks
        as_root tee /etc/pacman.d/hooks/90-cuterfish-guard.hook >/dev/null <<'HOOK'
[Trigger]
Operation = Install
Operation = Upgrade
Operation = Remove
Type = Package
Target = *

[Action]
Description = Keeping the Cuterfish changes in place...
When = PostTransaction
Exec = /usr/local/bin/cuterfish-guard restore
HOOK
    fi
    if [[ $PKG == apt-get ]]; then
        as_root tee /etc/apt/apt.conf.d/99-cuterfish-guard >/dev/null <<'APT'
DPkg::Post-Invoke { "/usr/local/bin/cuterfish-guard restore >/dev/null 2>&1 || true"; };
APT
    fi
    if command -v systemctl >/dev/null 2>&1; then
        as_root tee /etc/systemd/system/cuterfish-guard.service >/dev/null <<'UNIT'
[Unit]
Description=Keep the Cuterfish changes in place
After=local-fs.target

[Service]
Type=oneshot
ExecStart=/usr/local/bin/cuterfish-guard restore
UNIT
        as_root tee /etc/systemd/system/cuterfish-guard.timer >/dev/null <<'TIMER'
[Unit]
Description=Check the Cuterfish changes after updates

[Timer]
OnBootSec=2min
OnUnitActiveSec=1h
Persistent=true

[Install]
WantedBy=timers.target
TIMER
        as_root systemctl daemon-reload >/dev/null 2>&1 || true
        as_root systemctl enable --now cuterfish-guard.timer >/dev/null 2>&1 || \
            warn "Could not enable cuterfish-guard.timer; run: sudo systemctl enable --now cuterfish-guard.timer"
    fi
    local list
    list=$(mktemp)
    {
        for manifest in "$WORKDIR"/build/*/install_manifest.txt; do
            [[ -f $manifest ]] && cat "$manifest"
        done
        printf '%s\n' \
            /usr/local/bin/cuterfish-guard \
            /usr/local/share/macshell-greeter /usr/local/bin/macshell-greeter \
            /usr/local/bin/macshell-greeter-sync /etc/greetd/config.toml \
            /etc/xdg/autostart/macshell-greeter-sync.desktop \
            /usr/local/bin/cutefish-uninstall-app /etc/sudoers.d/cutefish-uninstall-app \
            /usr/share/cutefish-enhancements /usr/share/Kvantum/CutefishGlass \
            /usr/share/sddm/themes/cutefish-liquid-glass /etc/sddm.conf.d \
            /usr/share/wayland-sessions/cutefish-wayland.desktop \
            /usr/share/icons/Cutefish
        # Firefox Glass in every user's profiles: a Firefox update or a reset
        # profile gets the files back.
        for home in /home/* /root; do
            for profile in "$home"/.mozilla/firefox/* "$home"/.config/mozilla/firefox/*; do
                [[ -d $profile/chrome ]] || continue
                for f in userChrome.css userContent.css user.js; do
                    [[ -f $profile/chrome/$f ]] && printf '%s\n' "$profile/chrome/$f"
                done
            done
        done
    } | sort -u > "$list"
    as_root xargs -d '\n' -r /usr/local/bin/cuterfish-guard snapshot < "$list"
    rm -f "$list"
}

GUARD_DONE=0
if (( DO_FULL || UPD_DO_GUARD )); then
    if install_update_guard; then
        GUARD_DONE=1
    else
        warn "The update guard could not be installed completely."
    fi
fi

# ---------------------------------------------------------------------------
# Installer state: what is installed now, for the next run
# ---------------------------------------------------------------------------

if (( DO_FULL )); then
    NEW_KEEP_GREETER=$KEEP_CUTEFISH_GREETER
    NEW_INSTALL_GREETER=$INSTALL_GREETER
else
    NEW_KEEP_GREETER=${ST_KEEP_GREETER:-0}
    NEW_INSTALL_GREETER=${ST_INSTALL_GREETER:-1}
    if (( KEPT_GREETER )); then
        NEW_KEEP_GREETER=1
        NEW_INSTALL_GREETER=1
    elif (( GREETER_DONE )); then
        NEW_KEEP_GREETER=0
        NEW_INSTALL_GREETER=1
    fi
fi
set_new_fp installer
if (( HELPER_DONE )); then set_new_fp helper; fi
if (( THEME_DONE )); then set_new_fp theme; fi
if (( FIREFOX_DONE )); then set_new_fp firefox; fi
if (( GREETER_DONE || KEPT_GREETER )); then set_new_fp greeter; fi
if (( GUARD_DONE )); then set_new_fp guard; fi

write_state() {
    local tmp="$STATE_FILE.tmp.$$" suffix var
    {
        printf 'STATE_FORMAT=%s\n' "$STATE_FORMAT"
        printf 'ST_VERSION=%q\n' "$CUTERFISH_VERSION"
        printf 'ST_DATE=%q\n' "$(date '+%Y-%m-%d %H:%M:%S')"
        printf 'ST_MODE=%q\n' "$MODE"
        printf 'ST_BUILD_DESKTOP=%q\n' "$BUILD_DESKTOP"
        printf 'ST_ENABLE_XWAYLAND=%q\n' "$ENABLE_XWAYLAND"
        printf 'ST_INSTALL_GREETER=%q\n' "$NEW_INSTALL_GREETER"
        printf 'ST_KEEP_GREETER=%q\n' "$NEW_KEEP_GREETER"
        printf 'ST_APPLY_ENHANCEMENTS=%q\n' "$APPLY_ENHANCEMENTS"
        printf 'ST_SETUP_DM=%q\n' "$SETUP_DM"
        printf 'ST_REPO_BASE=%q\n' "$REPO_BASE"
        for suffix in "${FP_SUFFIXES[@]}"; do
            var="NEW_FP_$suffix"
            printf 'ST_FP_%s=%q\n' "$suffix" "${!var}"
        done
    } > "$tmp" && mv -f "$tmp" "$STATE_FILE"
}
if write_state; then
    info "Installer state saved: $STATE_FILE"
else
    rm -f "$STATE_FILE.tmp.$$" 2>/dev/null || true
    warn "Could not write the installer state file ($STATE_FILE); the next run will not know what changed."
fi

if [[ $ACTION == update ]]; then
    info "Cuterfish $CUTERFISH_VERSION update finished on $DISTRO_NAME."
else
    info "Cuterfish $CUTERFISH_VERSION finished on $DISTRO_NAME."
fi
printf '\nNext steps:\n'
if [[ -n $DM_MESSAGE ]]; then
    printf '  %s\n' "$DM_MESSAGE"
fi
cat <<EOF
  If the session fails, read $LOG.
  Sources and build files stay in: $WORKDIR
  Backups of changed files: ~/.local/share/cutefish-enhancements/backups/
  Run $SCRIPT_NAME again to see what changed since this install; it then offers
  an Update (only the changes) or a Rebuild (a clean build from scratch).
EOF
