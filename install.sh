#!/usr/bin/env bash
#
# Cuterfish is a library of extra features for Cutefish 1.0 on Linux. Every
# feature lives in features/<name>/ and installs on its own, so you pick the
# ones you want: all of them, the defaults, or a hand-picked set.
#
#   ./install.sh                 pick features in a menu and install them
#   ./install.sh --list          show every feature and what is installed
#   ./install.sh --all           install every feature
#   ./install.sh --features glass-theme,firefox-glass
#   ./install.sh --remove aeri
#
# Run it as your normal user; it calls sudo when a feature needs root.
# Help: ./install.sh --help

set -Eeuo pipefail

SCRIPT_NAME=${0##*/}
SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
DISTRO_LABEL="this system"
if [[ -r /etc/os-release ]]; then
    # shellcheck disable=SC1091
    DISTRO_LABEL=$(. /etc/os-release; printf '%s' "${PRETTY_NAME:-${ID:-this system}}")
fi
export CUTERFISH_ROOT=$SCRIPT_DIR
export CUTERFISH_LIB="$SCRIPT_DIR/lib"

# shellcheck source=lib/common.sh
source "$CUTERFISH_LIB/common.sh"

usage() {
    cat <<EOF
Cuterfish: a library of extra features for Cutefish 1.0.

Usage: $SCRIPT_NAME [options]

Choose features:
  (no options)          Pick features in a menu (needs a terminal) and install them.
  --all                 Select every feature.
  --default             Select the features marked as default.
  --features a,b,c      Select these features (plus what they depend on).
  --exclude a,b,c       Do not install these features, even when --all, --default
                        or --features selects them. Repeatable and stackable.
  --remove a,b,c        Remove installed features that ship a remove script.
  --list, --status      Show every feature, its category, what it needs and
                        whether it is installed.
  --dry-run             Print the plan and exit; change nothing.

Build and install:
  -d, --dir PATH        Work directory for sources and builds (default ~/cuterfish-build).
  -j, --jobs N          Parallel compile jobs (default: CPU count, limited by RAM).
  --repo-base URL       Git base URL of the Cutefish 1.0 repositories
                        (default https://github.com/cutefishos).
  --full                Desktop feature: build all Cutefish apps (default).
  --minimal             Desktop feature: core desktop only.
  --no-xwayland         Desktop feature: build the compositor without XWayland.
  --no-greeter          Obsolete (the SDDM login screen needs no special build).
  --keep-cutefish-greeter
                        Obsolete; the session keeps Cutefish's own lock screen.
  --skip-deps           Do not install packages; use what is already installed.
  --prebuilt-dir PATH   Debian 13: install the pre-built .deb packages from PATH
                        (default: download them from the Cuterfish 1.0.0 release).
  --from-source         Debian 13: build from source even though pre-built
                        packages are available. On Debian 13 x86_64 the
                        installer uses the pre-built packages by default and
                        compiles nothing.
  -y, --yes             Do not ask; pass the non-interactive flag to packages.
  -h, --help            Show this help.

Features (see --list for the full table and README.md for details):
EOF
    local id
    while IFS= read -r id; do
        feature_meta "$id" || continue
        printf '  %-20s %s\n' "$id" "$F_TITLE"
    done < <(feature_order)
    cat <<'EOF'

Exit codes: 0 ok, 1 error, 2 bad option, 130 stopped by the user.
EOF
}

# ---------------------------------------------------------------------------
# Options
# ---------------------------------------------------------------------------

ACTION=menu
SELECTION=()
REMOVE=()
EXCLUDE=()
OPT_ALL=0
OPT_DEFAULT=0
OPT_LIST=0
while (( $# > 0 )); do
    case "$1" in
        --all)          OPT_ALL=1; ACTION=select ;;
        --default)      OPT_DEFAULT=1; ACTION=select ;;
        --features)
            (( $# >= 2 )) || die "$1 needs a value."
            IFS=',' read -r -a SELECTION <<< "$2"
            ACTION=select
            shift
            ;;
        --features=*)
            IFS=',' read -r -a SELECTION <<< "${1#*=}"
            ACTION=select
            ;;
        --exclude)
            (( $# >= 2 )) && [[ -n $2 && $2 != -* ]] || die "$1 needs a value."
            IFS=',' read -r -a _excluded <<< "$2"
            EXCLUDE+=("${_excluded[@]}")
            shift
            ;;
        --exclude=*)
            _exclude_value=${1#*=}
            [[ -n $_exclude_value ]] || die "--exclude needs a value."
            IFS=',' read -r -a _excluded <<< "$_exclude_value"
            EXCLUDE+=("${_excluded[@]}")
            ;;
        --remove)
            (( $# >= 2 )) || die "$1 needs a value."
            IFS=',' read -r -a REMOVE <<< "$2"
            ACTION=remove
            shift
            ;;
        --remove=*)
            IFS=',' read -r -a REMOVE <<< "${1#*=}"
            ACTION=remove
            ;;
        --list|--status) OPT_LIST=1; ACTION=list ;;
        --dry-run)       CUTERFISH_DRY_RUN=1 ;;
        -d|--dir)
            (( $# >= 2 )) || die "$1 needs a value."
            CUTERFISH_WORKDIR=$2
            shift
            ;;
        --dir=*)         CUTERFISH_WORKDIR=${1#*=} ;;
        -j|--jobs)
            (( $# >= 2 )) || die "$1 needs a value."
            CUTERFISH_JOBS=$2
            shift
            ;;
        --jobs=*)        CUTERFISH_JOBS=${1#*=} ;;
        --repo-base)
            (( $# >= 2 )) || die "$1 needs a value."
            CUTERFISH_REPO_BASE=$2
            shift
            ;;
        --repo-base=*)   CUTERFISH_REPO_BASE=${1#*=} ;;
        --full)          CUTERFISH_MODE=full ;;
        --minimal)       CUTERFISH_MODE=minimal ;;
        --no-xwayland)   CUTERFISH_XWAYLAND=0 ;;
        --no-greeter)    CUTERFISH_KEEP_CUTEFISH_GREETER=1 ;;
        --keep-cutefish-greeter) CUTERFISH_KEEP_CUTEFISH_GREETER=1 ;;
        --skip-deps)     CUTERFISH_SKIP_DEPS=1 ;;
        --prebuilt-dir)
            (( $# >= 2 )) || die "$1 needs a value."
            CUTERFISH_PREBUILT_DIR=$2
            shift
            ;;
        --prebuilt-dir=*) CUTERFISH_PREBUILT_DIR=${1#*=} ;;
        --from-source)   CUTERFISH_FROM_SOURCE=1 ;;
        -y|--yes)        CUTERFISH_YES=1 ;;
        -h|--help)       usage; exit 0 ;;
        --)              shift; break ;;
        -*)              printf 'error: unknown option: %s (try --help).\n' "$1" >&2; usage >&2; exit 2 ;;
        *)               printf 'error: unexpected argument: %s (try --help).\n' "$1" >&2; usage >&2; exit 2 ;;
    esac
    shift
done
(( $# == 0 )) || { printf 'error: unexpected argument: %s (try --help).\n' "$1" >&2; exit 2; }
CUTERFISH_REPO_BASE=${CUTERFISH_REPO_BASE%/}
if [[ -n $CUTERFISH_JOBS && ! $CUTERFISH_JOBS =~ ^[1-9][0-9]*$ ]]; then
    die "--jobs must be a positive number."
fi
case $CUTERFISH_WORKDIR in
    /*) ;;
    *) CUTERFISH_WORKDIR="$PWD/$CUTERFISH_WORKDIR" ;;
esac
[[ -n $CUTERFISH_WORKDIR && $CUTERFISH_WORKDIR != / ]] || die "Refusing to use '$CUTERFISH_WORKDIR' as the work directory."
if [[ -n ${CUTERFISH_PREBUILT_DIR:-} ]]; then
    case $CUTERFISH_PREBUILT_DIR in
        /*) ;;
        *) CUTERFISH_PREBUILT_DIR="$PWD/$CUTERFISH_PREBUILT_DIR" ;;
    esac
fi

# Debian 13 (trixie) and Cutefish x86_64 use the pre-built packages by
# default; nothing is compiled. --from-source keeps the source build, other
# systems always build.
if (( ! CUTERFISH_FROM_SOURCE )) && is_debian13 && [[ $(uname -m) == x86_64 ]]; then
    CUTERFISH_PREBUILT=1
fi
if [[ -n ${CUTERFISH_PREBUILT_DIR:-} ]] && (( ! CUTERFISH_PREBUILT )); then
    die "--prebuilt-dir needs Debian 13 (trixie) x86_64; the pre-built packages are built for that system."
fi
export CUTERFISH_PREBUILT_DIR CUTERFISH_PREBUILT CUTERFISH_FROM_SOURCE

# ---------------------------------------------------------------------------
# The feature table
# ---------------------------------------------------------------------------

mapfile -t ORDER < <(feature_order)
(( ${#ORDER[@]} > 0 )) || die "No features found under $SCRIPT_DIR/features."

declare -A TITLE SUMMARY CATEGORY DEPENDS DEFAULT NEEDS
for id in "${ORDER[@]}"; do
    feature_meta "$id"
    TITLE[$id]=$F_TITLE
    SUMMARY[$id]=$F_SUMMARY
    CATEGORY[$id]=$F_CATEGORY
    DEPENDS[$id]=$F_DEPENDS
    DEFAULT[$id]=$F_DEFAULT
    NEEDS[$id]=$F_NEEDS
done

feature_exists() { [[ -n ${TITLE[$1]:-} ]]; }

print_feature_table() {
    local id status
    printf '%-4s %-11s %-19s %-14s %s\n' "#" "STATUS" "FEATURE" "CATEGORY" "WHAT IT ADDS"
    for (( i = 0; i < ${#ORDER[@]}; i++ )); do
        id=${ORDER[$i]}
        if feature_installed "$id"; then status="installed"; else status="-"; fi
        printf '%-4s %-11s %-19s %-14s %s\n' "$(( i + 1 ))" "$status" "$id" "${CATEGORY[$id]}" "${TITLE[$id]}"
    done
}

show_list() {
    print_feature_table
    printf '\nDetails:\n'
    local id
    for id in "${ORDER[@]}"; do
        printf '\n%s (%s)%s\n' "$id" "${CATEGORY[$id]}" "$( [[ ${DEFAULT[$id]} == yes ]] && printf '  [default]' )"
        printf '  %s\n' "${SUMMARY[$id]}"
        if [[ -n ${DEPENDS[$id]} ]]; then printf '  needs: %s\n' "${DEPENDS[$id]}"; fi
        if [[ -n ${NEEDS[$id]} ]]; then printf '  requires on the system: %s\n' "${NEEDS[$id]}"; fi
    done
    exit 0
}
if (( OPT_LIST )); then show_list; fi

# ---------------------------------------------------------------------------
# Selection: --all, --default, --features, or the menu
# ---------------------------------------------------------------------------

declare -A SELECTED
select_all()     { local id; for id in "${ORDER[@]}"; do SELECTED[$id]=1; done; }
select_default() { local id; for id in "${ORDER[@]}"; do if [[ ${DEFAULT[$id]} == yes ]]; then SELECTED[$id]=1; fi; done; }

normalize_feature_id() {
    case $1 in
        cutefish-aeri) printf '%s' aeri ;;
        cutefish-greeter) printf '%s' greeter ;;
        *) printf '%s' "$1" ;;
    esac
}

add_with_depends() {
    local id=$1 dep
    id=$(normalize_feature_id "$id")
    feature_exists "$id" || die "Unknown feature: $id (see --list)."
    [[ -n ${SELECTED[$id]:-} ]] && return 0
    SELECTED[$id]=1
    for dep in ${DEPENDS[$id]}; do
        add_with_depends "$dep"
    done
}

# --exclude names features to leave out whatever --all, --default, --features
# or the menu picked. Unknown names fail like unknown --features names.
declare -A EXCLUDED
EXCLUDE_COUNT=0
exclude_ids() {
    local id
    for id in "${EXCLUDE[@]:-}"; do
        [[ -z $id ]] && continue
        id=$(normalize_feature_id "$id")
        feature_exists "$id" || die "Unknown feature to exclude: $id (see --list)."
        [[ -n ${EXCLUDED[$id]:-} ]] && continue
        EXCLUDED[$id]=1
        (( ++EXCLUDE_COUNT ))
    done
}
apply_excludes() {
    local id dep
    (( EXCLUDE_COUNT > 0 )) || return 0
    for id in "${ORDER[@]}"; do
        if [[ -n ${SELECTED[$id]:-} && -n ${EXCLUDED[$id]:-} ]]; then unset 'SELECTED[$id]'; fi
    done
    # A kept feature whose dependency was excluded cannot work without it.
    for id in "${ORDER[@]}"; do
        [[ -n ${SELECTED[$id]:-} ]] || continue
        for dep in ${DEPENDS[$id]}; do
            dep=$(normalize_feature_id "$dep")
            if [[ -n ${EXCLUDED[$dep]:-} ]]; then
                die "$id needs $dep, but --exclude leaves $dep out. Do not exclude $dep, or exclude $id too."
            fi
        done
    done
}

exclude_ids

if [[ $ACTION == select ]]; then
    if (( OPT_ALL )); then select_all; fi
    if (( OPT_DEFAULT )); then select_default; fi
    for id in "${SELECTION[@]:-}"; do
        [[ -z $id ]] && continue
        add_with_depends "$id"
    done
    apply_excludes
fi

if [[ $ACTION == menu ]]; then
    if [[ ! -t 0 || ! -t 1 ]]; then
        cat >&2 <<EOF
error: no feature selection given and there is no terminal for the menu.
  Use --all, --default or --features a,b,c. See --help.
EOF
        exit 2
    fi
    select_default
    while true; do
        printf '\n\033[1mCuterfish feature library\033[0m\n\n'
        printf '  %-4s %-4s %-19s %-13s %s\n' "No." "PICK" "FEATURE" "INSTALLED" "WHAT IT ADDS"
        for (( i = 0; i < ${#ORDER[@]}; i++ )); do
            id=${ORDER[$i]}
            mark=" "
            if [[ -n ${SELECTED[$id]:-} ]]; then mark="x"; fi
            if feature_installed "$id"; then status="yes"; else status="-"; fi
            printf '  %-4s [%s]  %-19s %-13s %s\n' "$(( i + 1 ))" "$mark" "$id" "$status" "${TITLE[$id]}"
        done
        printf '\n  Enter a number to pick or unpick a feature  |  a = all  n = none  d = defaults\n'
        printf '  i = install the picked features   q = quit\n'
        printf '\nChoice: '
        IFS= read -r answer || exit 130
        case $answer in
            ""|i|I|install) break ;;
            q|Q|quit) info "Cancelled: nothing was changed."; exit 0 ;;
            a|A|all) select_all ;;
            n|N|none) SELECTED=() ;;
            d|D|default) SELECTED=(); select_default ;;
            *[!0-9]*|"") printf '  Not a number: %s\n' "$answer" ;;
            *)
                if (( answer < 1 || answer > ${#ORDER[@]} )); then
                    printf '  No feature number %s\n' "$answer"
                else
                    id=${ORDER[$(( answer - 1 ))]}
                    if [[ -n ${SELECTED[$id]:-} ]]; then unset 'SELECTED[$id]'; else SELECTED[$id]=1; fi
                fi
                ;;
        esac
    done
    apply_excludes
fi

# ---------------------------------------------------------------------------
# Remove
# ---------------------------------------------------------------------------

if [[ $ACTION == remove ]]; then
    (( ${#REMOVE[@]} > 0 )) || die "--remove needs at least one feature."
    local_removed=0
    for id in "${REMOVE[@]}"; do
        id=$(normalize_feature_id "$id")
        [[ -n ${EXCLUDED[$id]:-} ]] && continue
        (( ++local_removed ))
        feature_exists "$id" || die "Unknown feature: $id (see --list)."
        dir="$(feature_dir "$id")"
        if [[ ! -f $dir/remove.sh ]]; then
            warn "$id has no remove script: it is removed by hand (see the feature's README)."
            continue
        fi
        if (( CUTERFISH_DRY_RUN )); then
            info "dry run: would run $dir/remove.sh"
            continue
        fi
        info "Removing $id"
        if CUTERFISH_FEATURE=$id bash "$dir/remove.sh"; then
            feature_mark_removed "$id"
            info "$id removed."
        else
            warn "$id was not removed completely."
        fi
    done
    (( local_removed > 0 )) || info "No features to remove after --exclude: nothing to do."
    exit 0
fi

# ---------------------------------------------------------------------------
# Install plan
# ---------------------------------------------------------------------------

SELECTED_ORDER=()
for id in "${ORDER[@]}"; do
    if [[ -n ${SELECTED[$id]:-} ]]; then SELECTED_ORDER+=("$id"); fi
done
if (( ${#SELECTED_ORDER[@]} == 0 )); then
    info "No features selected: nothing to do."
    exit 0
fi
for id in "${SELECTED_ORDER[@]}"; do
    [[ -f $(feature_dir "$id")/install.sh ]] || die "Feature '$id' is listed in the library but its install.sh is missing: $(feature_dir "$id")/install.sh"
done
CUTERFISH_INSTALLED_FEATURES=${SELECTED_ORDER[*]}
export CUTERFISH_INSTALLED_FEATURES

# The Cutefish login screen uses SDDM, which leaves the session's own lock
# screen in place; the compositor is no longer built for the MacShell handover.
CUTERFISH_INSTALL_GREETER=0
export CUTERFISH_INSTALL_GREETER

# Resolve (and if needed download) the pre-built Debian 13 packages before
# the plan, so every feature script gets the same folder. Only the package
# sets of the selected features are downloaded.
if (( CUTERFISH_PREBUILT )); then
    prebuilt_modes=()
    for id in "${SELECTED_ORDER[@]}"; do
        case $id in
            desktop) prebuilt_modes+=("$CUTERFISH_MODE") ;;
            aeri)    prebuilt_modes+=(aeri) ;;
            drop)    prebuilt_modes+=(drop) ;;
        esac
    done
    if (( ${#prebuilt_modes[@]} > 0 && ! CUTERFISH_DRY_RUN )); then
        CUTERFISH_PREBUILT_DIR=$(prebuilt_ensure "${prebuilt_modes[@]}") || exit 1
        export CUTERFISH_PREBUILT_DIR
    fi
fi

printf '\n\033[1mCuterfish plan\033[0m\n'
printf '  work directory: %s\n' "$CUTERFISH_WORKDIR"
printf '  backups:        %s\n' "$CUTERFISH_BACKUP_DIR"
if (( CUTERFISH_PREBUILT )); then
    printf '  packages:       pre-built Debian 13 packages (no source build)\n'
fi
printf '  features, in order:\n'
for id in "${SELECTED_ORDER[@]}"; do
    if feature_installed "$id"; then state="installed, will be updated"; else state="new"; fi
    printf '    %-19s %s (%s)\n' "$id" "${TITLE[$id]}" "$state"
done
if (( CUTERFISH_DRY_RUN )); then
    printf '\nDry run: nothing was changed.\n'
    exit 0
fi
printf '\n'

# ---------------------------------------------------------------------------
# Install
# ---------------------------------------------------------------------------

if (( EUID == 0 )) && [[ ${CUTERFISH_ALLOW_ROOT:-0} != 1 ]]; then
    die "Do not run this script as root. Run it as your normal user; it calls sudo when needed."
fi
command -v systemctl >/dev/null 2>&1 || warn "systemctl is not installed. Cutefish needs systemd."
mkdir -p "$CUTERFISH_WORKDIR" "$CUTERFISH_STATE_DIR" || die "Cannot create the work directory: $CUTERFISH_WORKDIR"
CUTERFISH_WORKDIR=$(cd "$CUTERFISH_WORKDIR" && pwd -P)
export CUTERFISH_WORKDIR
export CUTEFISH_RUN_TS=$CUTERFISH_RUN_TS
export CUTEFISH_SETUP_DM=$CUTERFISH_SETUP_DM
export CUTEFISH_ALLOW_ROOT=$CUTERFISH_ALLOW_ROOT
LIBRARY_LOG="$CUTERFISH_WORKDIR/library.log"

DONE=()
FAILED=
for id in "${SELECTED_ORDER[@]}"; do
    dir="$(feature_dir "$id")"
    [[ -f $dir/install.sh ]] || die "Feature $id has no install.sh."
    step "[$id] ${TITLE[$id]}"
    if CUTERFISH_FEATURE=$id bash "$dir/install.sh" 2>&1 | tee -a "$LIBRARY_LOG"; then
        :
    else
        FAILED=$id
        break
    fi
    feature_mark_installed "$id"
    DONE+=("$id")
done

if [[ -n $FAILED ]]; then
    printf '\n' >&2
    warn "Feature '$FAILED' failed. Features finished before it: ${DONE[*]:-none}."
    warn "Full log: $LIBRARY_LOG. Fix the cause, then run the same command again."
    exit 1
fi

printf '\n\033[1mCuterfish finished: %s\033[0m\n' "$DISTRO_LABEL"
printf '  installed features: %s\n' "${SELECTED_ORDER[*]}"
printf '  state file:         %s/features.state\n' "$CUTERFISH_STATE_DIR"
printf '  log:                %s\n' "$LIBRARY_LOG"
printf '  backups:            %s\n' "$CUTERFISH_BACKUP_DIR"
cat <<'EOF'

Next steps:
  - Log out and back in (or reboot) so the desktop, the theme and the login
    screen pick up the new files.
  - Run ./install.sh --list at any time to see what is installed, or
    ./install.sh --features <name> to add another feature later.
EOF
