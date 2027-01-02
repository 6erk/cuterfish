#!/usr/bin/env bash
# Cuterfish feature library: shared helpers for install.sh and the feature
# scripts under features/. Source this file; do not run it.

# Where the library lives. A feature script can be run on its own:
#   bash features/macos-cursors/install.sh
# lib/common.sh then finds the library root from its own path.
if [[ -z ${CUTERFISH_LIB:-} ]]; then
    CUTERFISH_LIB=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
fi
if [[ -z ${CUTERFISH_ROOT:-} ]]; then
    CUTERFISH_ROOT=$(cd "$CUTERFISH_LIB/.." && pwd -P)
fi
export CUTERFISH_LIB CUTERFISH_ROOT

# Defaults for the settings the library manager passes to every feature.
: "${CUTERFISH_WORKDIR:=$HOME/cuterfish}"
: "${CUTERFISH_JOBS:=}"
: "${CUTERFISH_REPO_BASE:=https://github.com/cutefishos}"
: "${CUTERFISH_YES:=0}"
: "${CUTERFISH_SKIP_DEPS:=0}"
: "${CUTERFISH_DRY_RUN:=0}"
: "${CUTERFISH_MODE:=full}"
: "${CUTERFISH_XWAYLAND:=1}"
: "${CUTERFISH_INSTALL_GREETER:=0}"
: "${CUTERFISH_KEEP_CUTEFISH_GREETER:=0}"
: "${CUTERFISH_SETUP_DM:=1}"
: "${CUTERFISH_RUN_TS:=$(date +%Y%m%d-%H%M%S)}"
: "${CUTERFISH_STATE_DIR:=${XDG_CONFIG_HOME:-$HOME/.config}/cuterfish}"
: "${CUTERFISH_BACKUP_DIR:=$HOME/.local/share/cutefish-enhancements/backups/$CUTERFISH_RUN_TS}"
: "${CUTERFISH_ALLOW_ROOT:=0}"
: "${CUTERFISH_INSTALLED_FEATURES:=}"
: "${CUTERFISH_FEATURE:=}"
: "${CUTERFISH_FROM_SOURCE:=0}"
: "${CUTERFISH_PREBUILT_DIR:=}"
: "${CUTERFISH_LIBRARY_REMOTE:=0}"
export CUTERFISH_WORKDIR CUTERFISH_JOBS CUTERFISH_REPO_BASE CUTERFISH_YES CUTERFISH_SKIP_DEPS
export CUTERFISH_DRY_RUN CUTERFISH_MODE CUTERFISH_XWAYLAND CUTERFISH_INSTALL_GREETER
export CUTERFISH_KEEP_CUTEFISH_GREETER CUTERFISH_SETUP_DM CUTERFISH_RUN_TS CUTERFISH_STATE_DIR
export CUTERFISH_BACKUP_DIR CUTERFISH_ALLOW_ROOT CUTERFISH_INSTALLED_FEATURES CUTERFISH_FEATURE
export CUTERFISH_PREBUILT CUTERFISH_FROM_SOURCE CUTERFISH_PREBUILT_DIR CUTERFISH_LIBRARY_REMOTE

# Make the bundled payload scripts executable on a fresh checkout.
ensure_payload_exec() {
    local dir=$1
    [[ -d $dir ]] || return 0
    find "$dir" -type f \( -name '*.sh' -o -name 'cutefish-*' -o -name 'cuterfish-*' -o \
        -name 'cutefish-greeter*' -o -name 'apply-*' \) -exec chmod +x {} + 2>/dev/null || true
}

# Pacman-like progress line for long installs. The bar goes to the terminal
# directly, so it stays visible while a feature redirects stdout to a log.
# Without a terminal it prints a plain line on stderr for logs and CI.
CUTERFISH_PROGRESS_ACTIVE=0
CUTERFISH_PROGRESS_SHOWN=0
CUTERFISH_PROGRESS_FD=
CUTERFISH_PROGRESS_PERCENT=0
CUTERFISH_PROGRESS_LABEL=

progress_terminal() {
    # A background subshell writes to its own log file; it must not draw on
    # the terminal of the parent installer.
    [[ ${BASHPID:-$$} == "$$" ]] || return 1
    if [[ -n ${CUTERFISH_PROGRESS_FD:-} ]]; then
        return 0
    fi
    if [[ -t 2 ]]; then
        CUTERFISH_PROGRESS_FD=2
    elif [[ -t 1 ]]; then
        CUTERFISH_PROGRESS_FD=1
    elif { exec {CUTERFISH_PROGRESS_FD}>/dev/tty; } 2>/dev/null; then
        :
    else
        CUTERFISH_PROGRESS_FD=
        return 1
    fi
}

progress_clear() {
    if [[ ${BASHPID:-$$} != "$$" ]]; then
        CUTERFISH_PROGRESS_ACTIVE=0
        return 0
    fi
    if (( ${CUTERFISH_PROGRESS_ACTIVE:-0} )) && [[ -n ${CUTERFISH_PROGRESS_FD:-} ]]; then
        printf '\r\033[K' >&"$CUTERFISH_PROGRESS_FD"
    fi
    CUTERFISH_PROGRESS_ACTIVE=0
}

progress_bar() {
    local label=$1 percent=${2:-0}
    (( percent < 0 )) && percent=0
    (( percent > 100 )) && percent=100
    CUTERFISH_PROGRESS_PERCENT=$percent
    CUTERFISH_PROGRESS_LABEL=$label
    if (( percent >= 100 )); then CUTERFISH_PROGRESS_SHOWN=0; else CUTERFISH_PROGRESS_SHOWN=1; fi
    local width=24 filled pad bar
    filled=$(( percent * width / 100 ))
    printf -v bar '%*s' "$filled" ''
    bar=${bar// /#}
    printf -v pad '%*s' "$(( width - filled ))" ''
    bar+=$pad
    if progress_terminal; then
        printf '\r\033[K\033[1m==>\033[0m %s [%s] %3d%%' "$label" "$bar" "$percent" >&"$CUTERFISH_PROGRESS_FD"
        CUTERFISH_PROGRESS_ACTIVE=1
        if (( percent >= 100 )); then
            printf '\n' >&"$CUTERFISH_PROGRESS_FD"
            CUTERFISH_PROGRESS_ACTIVE=0
        fi
    else
        printf '==> %s [%s] %3d%%\n' "$label" "$bar" "$percent" >&2
    fi
}

# Keeps the current percentage and changes only the label.
progress_label() {
    progress_bar "$1" "${CUTERFISH_PROGRESS_PERCENT:-0}"
}

# Redraws the bar below a message that replaced it.
progress_resume() {
    (( ${CUTERFISH_PROGRESS_SHOWN:-0} )) || return 0
    [[ -n ${CUTERFISH_PROGRESS_LABEL:-} ]] || return 0
    progress_terminal || return 0
    progress_bar "$CUTERFISH_PROGRESS_LABEL" "$CUTERFISH_PROGRESS_PERCENT"
}

# One finished progress line for the top-level feature list.
progress_line() {
    local label=$1 current=${2:-0} total=${3:-1} percent width=24 filled pad bar
    (( total < 1 )) && total=1
    percent=$(( current * 100 / total ))
    (( percent < 0 )) && percent=0
    (( percent > 100 )) && percent=100
    filled=$(( percent * width / 100 ))
    printf -v bar '%*s' "$filled" ''
    bar=${bar// /#}
    printf -v pad '%*s' "$(( width - filled ))" ''
    bar+=$pad
    if progress_terminal; then
        progress_clear
        printf '\033[1m==>\033[0m %s [%s] %3d%% (%d/%d)\n' "$label" "$bar" "$percent" "$current" "$total" >&"$CUTERFISH_PROGRESS_FD"
    else
        printf '==> %s [%s] %3d%% (%d/%d)\n' "$label" "$bar" "$percent" "$current" "$total" >&2
    fi
}

info()  {
    local resume=0
    if (( CUTERFISH_PROGRESS_SHOWN )) && progress_terminal; then resume=1; fi
    progress_clear
    printf '==> %s\n' "$*"
    if (( resume )); then progress_resume; fi
}
step()  {
    local resume=0
    if (( CUTERFISH_PROGRESS_SHOWN )) && progress_terminal; then resume=1; fi
    progress_clear
    printf '\n\033[1m==> %s\033[0m\n' "$*"
    if (( resume )); then progress_resume; fi
}
warn()  {
    local resume=0
    if (( CUTERFISH_PROGRESS_SHOWN )) && progress_terminal; then resume=1; fi
    progress_clear
    printf 'warning: %s\n' "$*" >&2
    if (( resume )); then progress_resume; fi
}
die()   { progress_clear; printf 'error: %s\n' "$*" >&2; exit 1; }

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

# Temporary files and staging trees live in the work directory, on the same
# disk as the sources, not in /tmp (which is often a small tmpfs).
work_temp_root() {
    local parent=${1:-${CUTERFISH_WORKDIR:-$HOME/cuterfish}}/tmp
    mkdir -p "$parent" || die "Cannot create temporary directory under $parent."
    printf '%s\n' "$parent"
}

work_temp_dir() {
    local parent
    parent=$(work_temp_root) || exit 1
    mktemp -d "$parent/${1:-tmp}.XXXXXX"
}

work_temp_file() {
    local parent
    parent=$(work_temp_root) || exit 1
    mktemp "$parent/${1:-tmp}.XXXXXX"
}

# Compilers, linkers and build tools keep scratch files in TMPDIR. Point it
# at the work directory too: /tmp is often a small tmpfs, and a full /tmp
# stops every compile ("error closing /tmp/...: No space left on device").
work_tmpdir() {
    TMPDIR=$(work_temp_root "${1:-}") || exit 1
    export TMPDIR
}

# Moves old visible work and helper folders from the home folder into the one
# work directory (~/cuterfish), so /home keeps a single Cuterfish folder.
migrate_legacy_workdirs() {
    local dest=$1 old entry name
    [[ -n ${HOME:-} && $dest == "$HOME/cuterfish" ]] || return 0
    if [[ -d $HOME/cuterfish-build ]]; then
        if [[ ! -e $dest ]]; then
            if mv "$HOME/cuterfish-build" "$dest"; then
                info "Moved ~/cuterfish-build to ~/cuterfish."
            else
                warn "Could not move ~/cuterfish-build to ~/cuterfish."
                return 0
            fi
        elif [[ -d $dest && -z $(ls -A "$dest" 2>/dev/null) ]]; then
            if rmdir "$dest" 2>/dev/null && mv "$HOME/cuterfish-build" "$dest"; then
                info "Moved ~/cuterfish-build to ~/cuterfish."
            else
                warn "Could not replace the empty ~/cuterfish with ~/cuterfish-build."
                return 0
            fi
        else
            mkdir -p "$dest" || { warn "Could not create ~/cuterfish."; return 0; }
            for entry in "$HOME/cuterfish-build"/* "$HOME/cuterfish-build"/.[!.]* "$HOME/cuterfish-build"/..?*; do
                [[ -e $entry || -L $entry ]] || continue
                name=$(basename "$entry")
                if [[ ! -e $dest/$name ]]; then
                    mv "$entry" "$dest/$name" || warn "Could not move $entry to $dest/$name."
                fi
            done
            if [[ -d $HOME/cuterfish-build ]]; then
                if rmdir "$HOME/cuterfish-build" 2>/dev/null; then
                    info "Merged ~/cuterfish-build into ~/cuterfish."
                elif [[ -e $dest/legacy/cuterfish-build ]]; then
                    warn "Some old files in ~/cuterfish-build conflict with ~/cuterfish; move them by hand."
                elif mkdir -p "$dest/legacy" && mv "$HOME/cuterfish-build" "$dest/legacy/cuterfish-build"; then
                    info "Moved the remaining ~/cuterfish-build files into ~/cuterfish/legacy."
                else
                    warn "Could not move the remaining files from ~/cuterfish-build."
                fi
            fi
        fi
    fi
    mkdir -p "$dest" || return 0
    if [[ -d $HOME/cutefish-drop-cxx && ! -e $dest/cutefish-drop ]]; then
        if mv "$HOME/cutefish-drop-cxx" "$dest/cutefish-drop"; then
            info "Moved ~/cutefish-drop-cxx to ~/cuterfish/cutefish-drop."
        else
            warn "Could not move ~/cutefish-drop-cxx to ~/cuterfish/cutefish-drop."
        fi
    fi
    for old in cutefish-drop-cxx cutefish-drop-build cuterfish-update; do
        [[ -e $HOME/$old || -L $HOME/$old ]] || continue
        mkdir -p "$dest/legacy" || return 0
        if [[ -e $dest/legacy/$old || -L $dest/legacy/$old ]]; then
            warn "Could not move ~/$old: ~/cuterfish/legacy/$old already exists."
        elif mv "$HOME/$old" "$dest/legacy/$old"; then
            info "Moved ~/$old into ~/cuterfish/legacy."
        else
            warn "Could not move ~/$old into ~/cuterfish/legacy."
        fi
    done
    return 0
}

# Microsoft Surface laptops need the Surface Aggregator and keyboard modules in
# the initramfs, or the built-in keyboard and trackpad are dead after boot.
surface_device() {
    local vendor= product=
    [[ -r /sys/class/dmi/id/sys_vendor ]] && IFS= read -r vendor < /sys/class/dmi/id/sys_vendor || true
    [[ -r /sys/class/dmi/id/product_name ]] && IFS= read -r product < /sys/class/dmi/id/product_name || true
    [[ $vendor == *Microsoft* && $product == *Surface* ]]
}

surface_modules_render() {
    local conf=$1
    local add="intel_lpss intel_lpss_pci surface_aggregator surface_aggregator_registry surface_aggregator_hub surface_hid_core 8250_dw surface_kbd"
    awk -v add="$add" '
        function emit(body, tail,   n, i, arr, w, suffix) {
            sub(/^[[:space:]]+/, "", body)
            sub(/[[:space:]]+$/, "", body)
            n = split(add, arr, " ")
            for (i = 1; i <= n; i++) {
                w = arr[i]
                if (index(" " body " ", " " w " ") == 0)
                    body = (body == "" ? w : body " " w)
            }
            suffix = substr(tail, 2)
            print "MODULES=(" body ")" suffix
        }
        BEGIN { collecting = 0; found = 0; body = "" }
        {
            if (collecting) {
                if (index($0, ")") > 0) {
                    split($0, parts, ")")
                    body = body " " parts[1]
                    tail = substr($0, index($0, ")"))
                    emit(body, tail)
                    collecting = 0
                } else {
                    body = body " " $0
                }
                next
            }
            if ($0 ~ /^[[:space:]]*MODULES=\(/) {
                found = 1
                line = $0
                sub(/^[[:space:]]*MODULES=\(/, "", line)
                if (index(line, ")") > 0) {
                    body = substr(line, 1, index(line, ")") - 1)
                    tail = substr(line, index(line, ")"))
                    emit(body, tail)
                } else {
                    body = line
                    collecting = 1
                }
                next
            }
            print
        }
        END {
            if (collecting)
                emit(body, ")")
            if (!found) {
                print ""
                print "MODULES=(" add ")"
            }
        }
    ' "$conf"
}

# Adds the Surface modules to /etc/mkinitcpio.conf when they are missing and
# rebuilds the initramfs. A missing module only warns; the installer continues.
ensure_surface_initramfs() {
    surface_device || return 0
    if ! command -v mkinitcpio >/dev/null 2>&1; then
        warn "Microsoft Surface detected, but mkinitcpio is not installed; the keyboard modules were not added."
        return 0
    fi
    local conf=/etc/mkinitcpio.conf
    [[ -f $conf ]] || { warn "Microsoft Surface detected, but $conf is missing."; return 0; }
    local tmp
    tmp=$(work_temp_file mkinitcpio.conf) || { warn "Cannot create a temporary file for mkinitcpio.conf."; return 0; }
    if ! surface_modules_render "$conf" > "$tmp"; then
        rm -f "$tmp"
        warn "Could not prepare the Surface modules for $conf."
        return 0
    fi
    if cmp -s "$conf" "$tmp"; then
        rm -f "$tmp"
        info "Surface keyboard modules are already in /etc/mkinitcpio.conf."
        return 0
    fi
    info "Adding Microsoft Surface keyboard and aggregator modules to /etc/mkinitcpio.conf"
    backup_path "$conf" "$(make_backup_dir desktop)" || true
    if ! as_root install -m 644 "$tmp" "$conf"; then
        rm -f "$tmp"
        warn "Could not update $conf with the Surface keyboard modules."
        return 0
    fi
    rm -f "$tmp"
    info "Rebuilding the initramfs with mkinitcpio -P"
    if ! as_root mkinitcpio -P; then
        warn "mkinitcpio -P failed. The old initramfs images are unchanged. Run 'sudo mkinitcpio -P' and fix any module it reports missing."
        return 0
    fi
    info "Initramfs rebuilt with the Surface keyboard modules."
}

# Default parallel compile jobs. Source builds can use 1-2 GiB per job, so
# cap the jobs by RAM (about one job per 2 GiB, leaving 1 GiB for the desktop)
# and by the CPU count. CUTERFISH_JOBS overrides this.
default_jobs() {
    if [[ -n ${CUTERFISH_JOBS:-} ]]; then
        printf '%s\n' "$CUTERFISH_JOBS"
        return 0
    fi
    local cpus mem_gib mem_jobs
    cpus=$(nproc 2>/dev/null || echo 1)
    mem_gib=$(awk '/^MemTotal:/ { print int($2 / 1048576) }' /proc/meminfo 2>/dev/null || echo 0)
    if (( mem_gib > 0 )); then
        mem_jobs=$(( (mem_gib - 1) / 2 ))
        (( mem_jobs < 1 )) && mem_jobs=1
        (( mem_jobs < cpus )) && cpus=$mem_jobs
    fi
    (( cpus < 1 )) && cpus=1
    printf '%s\n' "$cpus"
}

# Runs a heavy build command at low CPU and disk priority, so the desktop and
# pointer stay responsive while the compiler works.
run_low_priority() {
    local -a cmd=()
    command -v nice >/dev/null 2>&1 && cmd+=(nice -n 10)
    command -v ionice >/dev/null 2>&1 && cmd+=(ionice -c2 -n7)
    "${cmd[@]}" "$@"
}

# ---------------------------------------------------------------------------
# Package manager and root
# ---------------------------------------------------------------------------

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
    case $(pkg_manager || true) in
        pacman)  pacman -Qq "$1" >/dev/null 2>&1 ;;
        apt-get) dpkg-query -W -f='${Status}' "$1" 2>/dev/null | grep -q 'install ok installed' ;;
        dnf)     rpm -q "$1" >/dev/null 2>&1 ;;
        zypper)  rpm -q "$1" >/dev/null 2>&1 ;;
        *)       return 1 ;;
    esac
}

pkgs_installed() {
    local pkg
    (( $# > 0 )) || return 0
    for pkg in "$@"; do
        pkg_installed "$pkg" || return 1
    done
    return 0
}

pkg_install() {
    (( $# > 0 )) || return 0
    case $(pkg_manager || true) in
        pacman)  as_root pacman -S --needed --noconfirm "$@" ;;
        apt-get) as_root env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends "$@" ;;
        dnf)     as_root dnf install -y "$@" ;;
        zypper)  as_root zypper --non-interactive install --no-recommends "$@" ;;
        *)       warn "No supported package manager found; install by hand: $*"; return 1 ;;
    esac
}

# Keeps package installs short on every package manager: nothing to do when
# every requested package is already installed.
pkg_install_missing() {
    (( $# > 0 )) || return 0
    local pkg
    local -a missing=()
    case $(pkg_manager || true) in
        pacman)
            pacman -T "$@" >/dev/null 2>&1 && return 0
            pkg_install "$@"
            return $?
            ;;
    esac
    for pkg in "$@"; do
        pkg_installed "$pkg" || missing+=("$pkg")
    done
    (( ${#missing[@]} == 0 )) && return 0
    pkg_install "${missing[@]}"
}

# Root commands. Normal runs must be a regular user; stdin of a feature script
# stays usable because sudo only keeps its credentials alive in the background.
init_root() {
    if (( EUID == 0 )); then
        as_root() { "$@"; }
        return 0
    fi
    command -v sudo >/dev/null 2>&1 || die "sudo is not installed."
    if ! sudo -n true 2>/dev/null; then
        sudo -v || die "sudo authentication failed."
    fi
    ( while kill -0 "$$" 2>/dev/null; do sleep 50; sudo -n true 2>/dev/null || exit 0; done ) &
    CUTERFISH_SUDO_KEEPALIVE_PID=$!
    trap 'kill "${CUTERFISH_SUDO_KEEPALIVE_PID:-}" 2>/dev/null || true' EXIT
    as_root() { sudo "$@"; }
}

# ---------------------------------------------------------------------------
# Backups: ~/.local/share/cutefish-enhancements/backups/<stamp>/<feature>/
# ---------------------------------------------------------------------------

make_backup_dir() {
    local name=$1
    local dir="$CUTERFISH_BACKUP_DIR/$name"
    mkdir -p "$dir"
    printf '%s\n' "$dir"
}

backup_path() {
    local src=$1 dir=$2
    [[ -e $src || -L $src ]] || return 0
    mkdir -p "$dir"
    cp -a "$src" "$dir/" 2>/dev/null || true
}

# ---------------------------------------------------------------------------
# Features
# ---------------------------------------------------------------------------

feature_dir() {
    printf '%s/features/%s\n' "$CUTERFISH_ROOT" "$1"
}

# The install order: base desktop first, then the themes, then the login
# screen and helpers, then the apps. Features not listed here follow by name.
feature_order() {
    local id dir
    for id in desktop spotlight glass-theme firefox-glass greeter macos-cursors \
              apple-emojis-ttf app-removal-helper update-guard aeri drop; do
        [[ -f $CUTERFISH_ROOT/features/$id/feature.conf ]] && printf '%s\n' "$id"
    done
    for dir in "$CUTERFISH_ROOT"/features/*/; do
        [[ -f $dir/feature.conf ]] || continue
        id=$(basename "$dir")
        case " desktop spotlight glass-theme firefox-glass greeter macos-cursors apple-emojis-ttf app-removal-helper update-guard aeri drop " in
            *" $id "*) ;;
            *) printf '%s\n' "$id" ;;
        esac
    done
}

# Loads a feature.conf into F_ID, F_TITLE, F_SUMMARY, F_CATEGORY, F_DEPENDS,
# F_RECOMMENDS, F_DEFAULT and F_NEEDS.
feature_meta() {
    local id=$1 conf
    conf="$(feature_dir "$id")/feature.conf"
    F_ID=$id
    F_TITLE=$id
    F_SUMMARY=
    F_CATEGORY=Other
    F_DEPENDS=
    F_RECOMMENDS=
    F_DEFAULT=no
    F_NEEDS=
    [[ -f $conf ]] || return 1
    # feature.conf is a small KEY="value" file written by the library itself.
    # shellcheck disable=SC1090
    source "$conf"
}

# Is the feature recorded as installed?
feature_installed() {
    local id=$1 legacy=
    case $id in
        aeri) legacy=cutefish-aeri ;;
        greeter) legacy=cutefish-greeter ;;
    esac
    [[ -f $CUTERFISH_STATE_DIR/features.state ]] || return 1
    grep -q "^$id	" "$CUTERFISH_STATE_DIR/features.state" 2>/dev/null && return 0
    [[ -n $legacy ]] && grep -q "^$legacy	" "$CUTERFISH_STATE_DIR/features.state" 2>/dev/null
}

feature_mark_installed() {
    local id=$1 date tmp
    date=$(date '+%Y-%m-%d %H:%M:%S')
    mkdir -p "$CUTERFISH_STATE_DIR"
    tmp="$CUTERFISH_STATE_DIR/features.state.tmp.$$"
    {
        if [[ -f $CUTERFISH_STATE_DIR/features.state ]]; then
            grep -v -e "^$id	" -e "^cutefish-$id	" "$CUTERFISH_STATE_DIR/features.state" || true
        fi
        printf '%s\t%s\n' "$id" "$date"
    } > "$tmp" && mv -f "$tmp" "$CUTERFISH_STATE_DIR/features.state"
}

feature_mark_removed() {
    local id=$1 tmp
    [[ -f $CUTERFISH_STATE_DIR/features.state ]] || return 0
    tmp="$CUTERFISH_STATE_DIR/features.state.tmp.$$"
    grep -v "^$id	" "$CUTERFISH_STATE_DIR/features.state" > "$tmp" || true
    mv -f "$tmp" "$CUTERFISH_STATE_DIR/features.state"
}

# The demo install of a feature: skipped when the manager only prints the plan.
feature_dry_run() {
    (( CUTERFISH_DRY_RUN )) || return 1
    info "dry run: ${CUTERFISH_FEATURE:-$(basename "$(dirname "${BASH_SOURCE[1]}")")} would be installed"
    return 0
}

# ---------------------------------------------------------------------------
# Pre-built Debian 13 packages
# ---------------------------------------------------------------------------

# The packages are built ahead of time for Debian 13 (trixie) x86_64 and live
# under prebuilt/debian13 in the repository. On that system (and on Cutefish,
# which is built on Debian 13) the installer downloads only the packages of
# the selected features instead of compiling the Cutefish projects and Aeri.
# Everywhere else (or with --from-source) it builds from source as before.
CUTERFISH_PREBUILT_URL=${CUTERFISH_PREBUILT_URL:-}
PREBUILT_FULL_PKGS=(
    cutefish-toolkit cutefish-framework cutefish-qt-plugins cutefish-icons
    cutefish-wallpapers cutefish-core cutefish-filemanager cutefish-terminal
    cutefish-portal cutefish-settings cutefish-system-monitor cutefish-text-editor
    cutefish-video-player cutefish-calendar cutefish-calculator cutefish-clock
    cutefish-disk-utility cutefish-preview cutefish-compositor
)
PREBUILT_MINIMAL_PKGS=(
    cutefish-toolkit cutefish-framework cutefish-icons cutefish-wallpapers
    cutefish-core cutefish-filemanager cutefish-terminal cutefish-portal
    cutefish-settings cutefish-compositor
)

# True on Debian 13 (trixie) and on Cutefish, which is built on Debian 13.
# Cutefish reports ID=cutefish, ID_LIKE=debian and VERSION_CODENAME=trixie.
# Other Debian derivatives, such as Ubuntu, report their own codename and
# must not be mistaken for Debian 13 (Ubuntu 24.04 has /etc/debian_version
# "trixie/sid").
is_debian13() {
    [[ -r /etc/os-release ]] || return 1
    # shellcheck disable=SC1091
    (
        . /etc/os-release
        if [[ ${ID:-} == debian ]]; then
            [[ ${VERSION_ID:-} == 13 || ${VERSION_CODENAME:-} == trixie ]]
            exit
        fi
        case " ${ID_LIKE:-} " in
            *" debian "*) ;;
            *) exit 1 ;;
        esac
        if [[ -n ${VERSION_CODENAME:-} ]]; then
            [[ ${VERSION_CODENAME} == trixie ]]
            exit
        fi
        base=
        [[ -r /etc/debian_version ]] && read -r base < /etc/debian_version
        case $base in
            13|13.*|trixie*) exit 0 ;;
        esac
        exit 1
    )
}

# Standalone feature runs default to the pre-built packages on Debian 13 /
# Cutefish x86_64; install.sh and --from-source set CUTERFISH_PREBUILT directly.
if [[ -z ${CUTERFISH_PREBUILT:-} ]]; then
    if (( ! CUTERFISH_FROM_SOURCE )) && is_debian13 && [[ $(uname -m) == x86_64 ]]; then
        CUTERFISH_PREBUILT=1
    else
        CUTERFISH_PREBUILT=0
    fi
fi
export CUTERFISH_PREBUILT

# Aeri and Drop need Rust 1.95 or newer (Debian 13 ships 1.85). With
# install=1, installs Rust stable with rustup when the current rustc is older
# or missing; with install=0, only checks the current rustc.
ensure_rust() {
    local install=${1:-1} version
    export PATH="${CARGO_HOME:-$HOME/.cargo}/bin:$PATH"
    version=$(rustc --version 2>/dev/null | awk '{print $2}' || true)
    if [[ -n $version ]] && [[ $(printf '%s\n1.95\n' "$version" | sort -V | head -n 1) == 1.95 ]]; then
        return 0
    fi
    (( install )) || return 1
    command -v curl >/dev/null 2>&1 || { warn "curl is needed to install Rust 1.95 or newer."; return 1; }
    info "Installing Rust stable with rustup (found ${version:-no rustc}; 1.95 or newer is needed)" >&2
    curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs | sh -s -- -y --profile minimal --no-modify-path >/dev/null 2>&1 || {
        warn "rustup could not install Rust."
        return 1
    }
    export PATH="${CARGO_HOME:-$HOME/.cargo}/bin:$PATH"
    version=$(rustc --version 2>/dev/null | awk '{print $2}' || true)
    [[ -n $version ]] && [[ $(printf '%s\n1.95\n' "$version" | sort -V | head -n 1) == 1.95 ]]
}

prebuilt_enabled() {
    (( CUTERFISH_PREBUILT )) || return 1
    [[ $(uname -m) == x86_64 ]]
}

# The package names of one pre-built set: full, minimal, aeri or drop.
prebuilt_pkgs() {
    case $1 in
        full)    printf '%s\n' "${PREBUILT_FULL_PKGS[@]}" ;;
        minimal) printf '%s\n' "${PREBUILT_MINIMAL_PKGS[@]}" ;;
        aeri)    printf '%s\n' cutefish-aeri ;;
        drop)    printf '%s\n' cutefish-drop cutefish-toolkit ;;
        *)       die "Unknown pre-built package set: $1" ;;
    esac
}

# Where the pre-built packages are: --prebuilt-dir, a prebuilt/debian13 folder
# next to the installer (release archive), or the cached download.
prebuilt_default_dir() {
    if [[ -n ${CUTERFISH_PREBUILT_DIR:-} ]]; then
        printf '%s\n' "$CUTERFISH_PREBUILT_DIR"
        return 0
    fi
    if [[ -f $CUTERFISH_ROOT/prebuilt/debian13/SHA256SUMS ]]; then
        printf '%s\n' "$CUTERFISH_ROOT/prebuilt/debian13"
        return 0
    fi
    printf '%s\n' "$CUTERFISH_WORKDIR/prebuilt/debian13"
}

# Prints the directory with the .deb files. Only the package files for the
# given package sets are downloaded; cached copies are checked against the
# current index.
prebuilt_ensure() {
    local dir sums file base name hash actual line mode url
    local -a modes=("$@") pkgs=() missing=()
    local -A wanted=()
    (( ${#modes[@]} > 0 )) || modes=(full minimal aeri drop)
    dir=$(prebuilt_default_dir)
    if [[ -n ${CUTERFISH_PREBUILT_DIR:-} ]]; then
        [[ -f $dir/SHA256SUMS ]] || die "No pre-built package index in $dir (SHA256SUMS is missing)."
        printf '%s\n' "$dir"
        return 0
    fi
    # A checkout uses its own prebuilt/debian13 files directly. Only a
    # standalone install refreshes the index from GitHub.
    if [[ ${CUTERFISH_LIBRARY_REMOTE:-0} != 1 && -z ${CUTERFISH_PREBUILT_URL:-} && -f $dir/SHA256SUMS ]]; then
        printf '%s\n' "$dir"
        return 0
    fi
    command -v curl >/dev/null 2>&1 || die "curl is needed to download the pre-built Debian 13 packages."
    url=${CUTERFISH_PREBUILT_URL:-}
    if [[ -z $url ]]; then
        if [[ ${CUTERFISH_LIBRARY_REMOTE:-0} == 1 && -n ${LIBRARY_RAW_URL:-} ]]; then
            url="$LIBRARY_RAW_URL/prebuilt/debian13"
        else
            url="https://raw.githubusercontent.com/6erk/cuterfish/main/prebuilt/debian13"
        fi
    fi
    sums="$dir/SHA256SUMS"
    mkdir -p "$dir" || die "Cannot create $dir"
    [[ -f $sums ]] || info "Downloading the pre-built package index" >&2
    # Refresh the index on every run: packages can be rebuilt in place.
    if retry curl -fsSL --retry 3 --retry-delay 3 --connect-timeout 20 -o "$sums.part" "$url/SHA256SUMS"; then
        mv -f "$sums.part" "$sums"
    else
        rm -f "$sums.part"
        [[ -f $sums ]] || die "Could not download $url/SHA256SUMS"
        warn "Could not refresh the pre-built package index; using the cached copy."
    fi
    for mode in "${modes[@]}"; do
        while IFS= read -r base; do
            [[ " ${pkgs[*]:-} " == *" $base "* ]] && continue
            pkgs+=("$base")
        done < <(prebuilt_pkgs "$mode")
    done
    command -v sha256sum >/dev/null 2>&1 || die "sha256sum is needed to check the pre-built Debian 13 packages."
    for base in "${pkgs[@]}"; do
        while IFS= read -r line; do
            name=${line##* }
            [[ $name == "${base}_"*_amd64.deb ]] || continue
            wanted["$name"]=1
            if [[ -f $dir/$name ]]; then
                # Rebuilt packages keep their file name: check the cached copy
                # against the refreshed index.
                actual=$(sha256sum "$dir/$name" | cut -d' ' -f1)
                [[ $actual == "${line%% *}" ]] && continue
            fi
            missing+=("$name")
        done < "$sums"
    done
    # Drop cached packages of older versions of the selected sets.
    for base in "${pkgs[@]}"; do
        for file in "$dir/${base}_"*_amd64.deb; do
            [[ -f $file ]] || continue
            name=${file##*/}
            [[ -n ${wanted[$name]:-} ]] || rm -f "$file"
        done
    done
    if (( ${#missing[@]} == 0 )); then
        printf '%s\n' "$dir"
        return 0
    fi
    info "Downloading ${#missing[@]} pre-built Debian 13 package(s) for: ${modes[*]}" >&2
    for file in "${missing[@]}"; do
        line=$(awk -v n="$file" '$2 == n { print; exit }' "$sums")
        [[ -n $line ]] || die "No checksum for $file in $sums."
        hash=${line%% *}
        retry curl -fsSL --retry 3 --retry-delay 3 --connect-timeout 20 -o "$dir/$file.part" "$url/$file" || {
            rm -f "$dir/$file.part"
            die "Could not download $url/$file"
        }
        actual=$(sha256sum "$dir/$file.part" | cut -d' ' -f1)
        if [[ $actual != "$hash" ]]; then
            rm -f "$dir/$file.part"
            die "Checksum mismatch for $file. Run the script again to refresh the package index."
        fi
        mv -f "$dir/$file.part" "$dir/$file"
        info "Fetched $file" >&2
    done
    printf '%s\n' "$dir"
}

# Lists the .deb paths for a package set: full, minimal, aeri or drop.
prebuilt_debs() {
    local dir=$1 mode=$2 base f line name
    local -a pkgs=() out=()
    mapfile -t pkgs < <(prebuilt_pkgs "$mode")
    if [[ -f $dir/SHA256SUMS ]]; then
        for base in "${pkgs[@]}"; do
            while IFS= read -r line; do
                name=${line##* }
                [[ $name == "${base}_"*_amd64.deb && -f $dir/$name ]] || continue
                out+=("$dir/$name")
            done < "$dir/SHA256SUMS"
        done
    else
        for base in "${pkgs[@]}"; do
            for f in "$dir/${base}_"*_amd64.deb; do
                [[ -f $f ]] && out+=("$f")
            done
        done
    fi
    (( ${#out[@]} > 0 )) || die "No pre-built Debian 13 packages found in $dir for '$mode'."
    printf '%s\n' "${out[@]}"
}

# Installs a pre-built package set with apt (dependencies come from Debian).
prebuilt_install() {
    local dir=$1 mode=$2
    local -a debs=()
    mapfile -t debs < <(prebuilt_debs "$dir" "$mode")
    info "Installing ${#debs[@]} pre-built Debian 13 package(s) from $dir"
    as_root env DEBIAN_FRONTEND=noninteractive apt-get update -qq || \
        warn "apt-get update failed; trying the package lists that are already present."
    as_root env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends "${debs[@]}" || \
        die "apt-get could not install the pre-built Debian 13 packages from $dir."
}
