#!/usr/bin/env bash
#
# Cuterfish is a library of extra features for Cutefish 1.0 on Linux. Every
# feature lives in features/<name>/ and installs on its own, so you pick the
# ones you want: all of them, the defaults, or a hand-picked set.
#
#   curl -fsSL https://6erk.github.io/cuterfish/install.sh | bash
#   bash install.sh              from a checkout: walkthrough
#   cuterfish                    walkthrough: pick features, review, install
#   cuterfish --list
#   cuterfish --features glass-theme,firefox-glass
#   cuterfish --remove aeri
#   cuterfish --help             every feature flag with a short note
#
# A standalone run downloads only the files of the selected features from
# GitHub and keeps them in ~/.local/share/cuterfish, with a cuterfish command
# in ~/.local/bin. A checkout uses the files next to it. Run it as your normal
# user; it calls sudo when a feature needs root.

set -Eeuo pipefail

SCRIPT_NAME=${0##*/}
case $SCRIPT_NAME in
    bash|sh|-bash|-sh) SCRIPT_NAME=install.sh ;;
esac
DISTRO_LABEL="this system"
if [[ -r /etc/os-release ]]; then
    # shellcheck disable=SC1091
    DISTRO_LABEL=$(. /etc/os-release; printf '%s' "${PRETTY_NAME:-${ID:-this system}}")
fi

# ---------------------------------------------------------------------------
# The library: a checkout uses its own files; a standalone copy keeps the
# files it needs in ~/.local/share/cuterfish and fetches only the features it
# installs or removes.
# ---------------------------------------------------------------------------

CUTERFISH_LIBRARY_URL=${CUTERFISH_LIBRARY_URL:-https://raw.githubusercontent.com/6erk/cuterfish/main}
CUTERFISH_LIBRARY_URL=${CUTERFISH_LIBRARY_URL%/}
CUTERFISH_LIBRARY_TREE_URL=${CUTERFISH_LIBRARY_TREE_URL:-https://api.github.com/repos/6erk/cuterfish/git/trees/main?recursive=1}
CUTERFISH_LIBRARY_DIR=${CUTERFISH_LIBRARY_DIR:-${XDG_DATA_HOME:-$HOME/.local/share}/cuterfish}
export CUTERFISH_LIBRARY_URL CUTERFISH_LIBRARY_TREE_URL CUTERFISH_LIBRARY_DIR

_self=${BASH_SOURCE[0]:-}
SCRIPT_DIR=
if [[ -n $_self && -f $_self ]]; then
    SCRIPT_DIR=$(cd "$(dirname "$_self")" && pwd -P)
fi

if [[ -n $SCRIPT_DIR && -f $SCRIPT_DIR/lib/common.sh && ! -e $SCRIPT_DIR/.cutefish-library ]]; then
    CUTERFISH_LIBRARY_REMOTE=0
    CUTERFISH_ROOT=$SCRIPT_DIR
else
    CUTERFISH_LIBRARY_REMOTE=1
    command -v curl >/dev/null 2>&1 || {
        printf 'error: curl is needed to download Cuterfish. Install curl, then run the script again.\n' >&2
        exit 1
    }
    mkdir -p "$CUTERFISH_LIBRARY_DIR/lib" || {
        printf 'error: cannot create the Cuterfish library directory: %s\n' "$CUTERFISH_LIBRARY_DIR" >&2
        exit 1
    }
    CUTERFISH_LIBRARY_DIR=$(cd "$CUTERFISH_LIBRARY_DIR" && pwd -P)
    _tree_json=$CUTERFISH_LIBRARY_DIR/.tree.json
    _now=$(date +%s)
    _mtime=$(stat -c %Y "$_tree_json" 2>/dev/null || printf 0)
    if [[ ! -s $_tree_json ]] || (( _now - _mtime > 60 )); then
        if curl -fsSL --retry 3 --retry-delay 2 --connect-timeout 20 --max-time 60 \
                -o "$_tree_json.part" "$CUTERFISH_LIBRARY_TREE_URL" 2>/dev/null && \
                grep -q '"tree"' "$_tree_json.part" && \
                ! grep -q '"truncated": *true' "$_tree_json.part"; then
            mv -f "$_tree_json.part" "$_tree_json"
        else
            rm -f "$_tree_json.part"
            if [[ ! -s $_tree_json ]]; then
                printf 'error: cannot read the Cuterfish file list from %s.\n' "$CUTERFISH_LIBRARY_TREE_URL" >&2
                printf 'Check your network connection, then run the script again. GitHub limits anonymous requests for a short time.\n' >&2
                exit 1
            fi
        fi
    fi
    _ref=
    if command -v python3 >/dev/null 2>&1; then
        _ref=$(python3 -c 'import json, sys; print(json.load(open(sys.argv[1])).get("sha", ""))' "$_tree_json" 2>/dev/null || true)
    fi
    [[ -n $_ref ]] || _ref=$(awk -F'"' '/"sha":/ { print $4; exit }' "$_tree_json")
    _raw_url=$CUTERFISH_LIBRARY_URL
    if [[ $_raw_url == */main && -n $_ref ]]; then
        _raw_url=${_raw_url%/main}/$_ref
    fi
    _saved=$CUTERFISH_LIBRARY_DIR/install.sh
    _fetch_self() {
        curl -fsSL --retry 3 --retry-delay 2 --connect-timeout 20 -o "$_saved.part" "$_raw_url/install.sh" 2>/dev/null
    }
    _link_command() {
        [[ -f $_saved ]] || return 0
        local link=$HOME/.local/bin/cuterfish tmp=$HOME/.local/bin/cuterfish.part.$$ quoted
        [[ -e $link || -L $link ]] && return 0
        mkdir -p "$HOME/.local/bin" 2>/dev/null || return 0
        quoted=${_saved//\'/\'\\\'\'}
        {
            printf '#!/bin/sh\n'
            printf 'exec bash '\''%s'\'' "$@"\n' "$quoted"
        } > "$tmp" 2>/dev/null || { rm -f "$tmp"; return 0; }
        chmod +x "$tmp" 2>/dev/null || { rm -f "$tmp"; return 0; }
        mv -f "$tmp" "$link" 2>/dev/null || rm -f "$tmp"
    }
    if [[ -z $SCRIPT_DIR || $SCRIPT_DIR/install.sh != "$_saved" ]]; then
        # Save this installer and run the saved copy, so a rerun, a piped
        # script and the files it downloads always match one revision.
        if _fetch_self; then
            mv -f "$_saved.part" "$_saved"
            chmod +x "$_saved" 2>/dev/null || true
        else
            rm -f "$_saved.part"
            if [[ ! -f $_saved ]]; then
                printf 'error: cannot download the Cuterfish installer from %s/install.sh\n' "$_raw_url" >&2
                exit 1
            fi
            printf 'warning: could not refresh the installer; using the cached copy.\n' >&2
        fi
        if { : </dev/tty; } 2>/dev/null; then
            exec bash "$_saved" "$@" </dev/tty
        else
            exec bash "$_saved" "$@" </dev/null
        fi
    else
        _link_command
        # The saved copy refreshes itself when the repository has a new one.
        if _fetch_self; then
            if ! cmp -s "$_saved.part" "$_saved"; then
                mv -f "$_saved.part" "$_saved"
                chmod +x "$_saved" 2>/dev/null || true
                if { : </dev/tty; } 2>/dev/null; then
                    exec bash "$_saved" "$@" </dev/tty
                else
                    exec bash "$_saved" "$@" </dev/null
                fi
            fi
            rm -f "$_saved.part"
        else
            rm -f "$_saved.part"
            printf 'warning: could not refresh the installer; using the cached copy.\n' >&2
        fi
    fi
    touch "$CUTERFISH_LIBRARY_DIR/.cutefish-library"
    _fetch_lib() {
        local rel=$1 dest="$CUTERFISH_LIBRARY_DIR/$1"
        if curl -fsSL --retry 3 --retry-delay 2 --connect-timeout 20 -o "$dest.part" "$_raw_url/$rel" 2>/dev/null; then
            mv -f "$dest.part" "$dest"
        else
            rm -f "$dest.part"
            if [[ ! -f $dest ]]; then
                printf 'error: cannot download %s from %s/%s\n' "$rel" "$_raw_url" "$rel" >&2
                exit 1
            fi
            printf 'warning: could not refresh %s; using the cached copy.\n' "$rel" >&2
        fi
    }
    _fetch_lib lib/common.sh
    _fetch_lib lib/library.sh
    CUTERFISH_ROOT=$CUTERFISH_LIBRARY_DIR
fi
export CUTERFISH_ROOT CUTERFISH_LIBRARY_REMOTE
export CUTERFISH_LIB="$CUTERFISH_ROOT/lib"

# shellcheck source=lib/common.sh
source "$CUTERFISH_LIB/common.sh"
# shellcheck source=lib/library.sh
source "$CUTERFISH_LIB/library.sh"

if (( CUTERFISH_LIBRARY_REMOTE )); then
    library_init
fi

usage() {
    local id state
    if (( CUTERFISH_LIBRARY_REMOTE )); then
        cat <<'EOF'
Cuterfish: a library of extra features for Cutefish 1.0.

Usage: cuterfish [options]

Start here:
  curl -fsSL https://6erk.github.io/cuterfish/install.sh | bash
                        Fetch and run the installer. With no options it starts
                        a walkthrough: answer the CutefishOS/Debian question,
                        pick features, review the list, confirm.
  cuterfish             Short command for the saved installer, linked in
                        ~/.local/bin. Log out and back in once to get it on
                        your PATH.
  ~/.local/share/cuterfish/install.sh
                        Run the saved installer again at any time (the default
                        library location; XDG_DATA_HOME moves it).
  cuterfish --list      Show every feature, its category, what it needs and
                        whether it is installed.
  cuterfish --help      Show this help with a short note on every feature.

The first run saves the installer and the files of the picked features in
~/.local/share/cuterfish (or $XDG_DATA_HOME/cuterfish). It downloads only the
files of the features you pick. The walkthrough asks whether this is the
regular Debian-based CutefishOS: yes uses pre-built .deb packages, no builds
from source.
EOF
    else
        cat <<'EOF'
Cuterfish: a library of extra features for Cutefish 1.0.

Usage: bash install.sh [options]    (from a source checkout)

Start here:
  bash install.sh       Walkthrough: pick features, review the list, confirm.
  bash install.sh --list
                        Show every feature, its category, what it needs and
                        whether it is installed.
  bash install.sh --help
                        Show this help with a short note on every feature.
  curl -fsSL https://6erk.github.io/cuterfish/install.sh | bash
                        One-script install without a clone: saves the installer
                        and the picked features in ~/.local/share/cuterfish and
                        links the cuterfish command in ~/.local/bin.

This checkout uses the files next to it and does not create the library in
~/.local/share/cuterfish or the cuterfish command. A standalone run downloads
only the files of the features you pick. The walkthrough asks whether this is
the regular Debian-based CutefishOS: yes uses pre-built .deb packages, no
builds from source.
EOF
    fi
    cat <<'EOF'

Choose features:
  (no options)          Walkthrough (needs a terminal): first answer whether
                        this is the regular Debian-based CutefishOS (yes uses
                        pre-built .deb packages, no builds from source). Then
                        pick features from an empty list, review, confirm.
                        Press d to pick the defaults instead. When drop is
                        picked without desktop and the desktop is not yet
                        installed, it asks whether to install the desktop
                        too; drop works on its own either way.
  --all                 Bundle every feature.
  --default             Bundle the features marked default below.
  --features a,b,c      Bundle these features (plus what they depend on).
  --exclude a,b,c       Leave these features out, even when --all, --default
                        or --features selects them. Repeatable and stackable.
  --remove a,b,c        Remove installed features that ship a remove script.
  --list, --status      Show every feature and what is installed.
  --dry-run             Print the plan and exit; nothing is installed.

Unattended use (for scripts, no walkthrough):
  curl -fsSL https://6erk.github.io/cuterfish/install.sh | bash -s -- --default
  cuterfish --features drop,spotlight
  cuterfish --all --exclude desktop

Build and install:
  -d, --dir PATH        Work directory for sources and builds (default ~/cuterfish).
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
                        (default: download the selected ones from GitHub).
  --from-source         Build from source on Debian 13 x86_64 too. Unattended
                        runs on Debian 13 x86_64 use the pre-built packages by
                        default; the walkthrough asks first and builds from
                        source when the answer is n.
  -y, --yes             Do not ask; pass the non-interactive flag to packages.
  -h, --help            Show this help.

Feature flags (use the id with --features, --exclude or --remove):
EOF
    while IFS= read -r id; do
        feature_meta "$id" || continue
        state=optional
        [[ $F_DEFAULT == yes ]] && state=default
        printf '\n  %s  -  %s\n' "$id" "$F_TITLE"
        printf '      %s, %s\n' "$F_CATEGORY" "$state"
        printf '      %s\n' "$F_SUMMARY"
        if [[ -n $F_DEPENDS ]]; then
            printf '      needs features: %s\n' "$F_DEPENDS"
        fi
        if [[ -n $F_NEEDS ]]; then
            printf '      needs on the system: %s\n' "$F_NEEDS"
        fi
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
        --from-source)   CUTERFISH_FROM_SOURCE=1; CUTERFISH_PREBUILT=0 ;;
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
if [[ -n ${CUTERFISH_PREBUILT_DIR:-} ]] && (( CUTERFISH_FROM_SOURCE )); then
    die "--from-source cannot be used with --prebuilt-dir."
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
declare -A USER_PICKS
select_all()     { local id; for id in "${ORDER[@]}"; do SELECTED[$id]=1; done; }
select_default() { local id; for id in "${ORDER[@]}"; do if [[ ${DEFAULT[$id]} == yes ]]; then SELECTED[$id]=1; fi; done; }

normalize_feature_id() {
    case $1 in
        cutefish-aeri) printf '%s' aeri ;;
        cutefish-greeter) printf '%s' greeter ;;
        *) printf '%s' "$1" ;;
    esac
}

# Drop works on its own: source builds build the Cutefish Toolkit they need,
# and the pre-built package brings cutefish-toolkit with it.
feature_depends() {
    local id=$1
    printf '%s\n' ${DEPENDS[$id]}
}

add_with_depends() {
    local id=$1 dep
    id=$(normalize_feature_id "$id")
    feature_exists "$id" || die "Unknown feature: $id (see --list)."
    [[ -n ${SELECTED[$id]:-} ]] && return 0
    SELECTED[$id]=1
    for dep in $(feature_depends "$id"); do
        add_with_depends "$dep"
    done
}

# Adds missing dependencies of the selected features for the walkthrough.
# ADDED_DEPENDS records "feature:dependency" pairs to show a note.
add_missing_depends() {
    local id dep
    ADDED_DEPENDS=()
    for id in "$@"; do
        [[ -n ${SELECTED[$id]:-} ]] || continue
        for dep in $(feature_depends "$id"); do
            dep=$(normalize_feature_id "$dep")
            if [[ -z ${SELECTED[$dep]:-} && -z ${EXCLUDED[$dep]:-} ]]; then
                add_with_depends "$dep"
                ADDED_DEPENDS+=("$id:$dep")
            fi
        done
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
        for dep in $(feature_depends "$id"); do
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
    MENU_FD=0
    if [[ ! -t 0 ]]; then
        # curl | bash runs the script from stdin: ask the terminal for input.
        if [[ -r /dev/tty ]] && { exec 3</dev/tty; } 2>/dev/null; then
            MENU_FD=3
        fi
    fi
    if [[ ! -t 1 ]] || { [[ ! -t 0 ]] && (( MENU_FD == 0 )); }; then
        cat >&2 <<EOF
error: no feature selection given and there is no terminal for the walkthrough.
  Run it in a terminal to pick features, or pass --all, --default or
  --features a,b,c. See --help.
EOF
        exit 2
    fi

    read_choice() {
        if (( MENU_FD == 0 )); then
            IFS= read -r answer || exit 130
        else
            IFS= read -r answer <&3 || exit 130
        fi
    }

    toggle_pick() {
        local token=$1 pick number
        token=$(normalize_feature_id "$token")
        if [[ $token =~ ^[0-9]+$ ]]; then
            number=$(( 10#$token ))
            if (( number < 1 || number > ${#ORDER[@]} )); then
                printf '  No feature number %s\n' "$token"
                return 0
            fi
            pick=${ORDER[$(( number - 1 ))]}
        elif feature_exists "$token"; then
            pick=$token
        else
            printf '  Unknown feature or number: %s\n' "$token"
            return 0
        fi
        if [[ -n ${SELECTED[$pick]:-} ]]; then unset 'SELECTED[$pick]'; else SELECTED[$pick]=1; fi
    }

    show_selected_details() {
        local id shown=0
        printf '\n\033[1mPicked features\033[0m\n'
        for id in "${ORDER[@]}"; do
            [[ -n ${SELECTED[$id]:-} ]] || continue
            shown=1
            printf '\n  %s  -  %s (%s)\n' "$id" "${TITLE[$id]}" "${CATEGORY[$id]}"
            printf '    %s\n' "${SUMMARY[$id]}"
        done
        (( shown )) || printf '\n  No features are picked yet.\n'
    }

    printf '\n\033[1mCuterfish walkthrough\033[0m\n'
    if (( ! CUTERFISH_FROM_SOURCE )) && [[ -z ${CUTERFISH_PREBUILT_DIR:-} ]]; then
        printf 'Are you running the regular CutefishOS based on Debian? (Y/n)\n'
        printf '  Y: install pre-built .deb packages (no build)\n'
        printf '  n: build from source\n'
        while true; do
            printf '\nCutefishOS on Debian? [Y/n]: '
            read_choice
            case $answer in
                ""|y|Y|yes|YES)
                    if ! is_debian13 || [[ $(uname -m) != x86_64 ]] || ! command -v apt-get >/dev/null 2>&1; then
                        printf '  The pre-built packages need Debian 13 / CutefishOS x86_64 with apt-get. Answer n to build from source.\n'
                        continue
                    fi
                    CUTERFISH_PREBUILT=1
                    CUTERFISH_FROM_SOURCE=0
                    break
                    ;;
                n|N|no|NO)
                    CUTERFISH_PREBUILT=0
                    CUTERFISH_FROM_SOURCE=1
                    break
                    ;;
                q|Q|quit) info "Cancelled: nothing was changed."; exit 0 ;;
                *) printf '  Please answer y or n.\n' ;;
            esac
        done
        export CUTERFISH_PREBUILT CUTERFISH_FROM_SOURCE
    fi
    if (( CUTERFISH_PREBUILT )); then
        printf 'Install method: pre-built .deb packages (no build).\n'
    else
        printf 'Install method: build from source.\n'
    fi
    printf 'No features are picked at first. Pick the features you want ([x]).\n'
    while true; do
        while true; do
            printf '\n  %-4s %-4s %-19s %-11s %-11s %s\n' "No." "PICK" "FEATURE" "CATEGORY" "INSTALLED" "WHAT IT ADDS"
            for (( i = 0; i < ${#ORDER[@]}; i++ )); do
                id=${ORDER[$i]}
                mark=" "
                if [[ -n ${SELECTED[$id]:-} ]]; then mark="x"; fi
                if feature_installed "$id"; then status="yes"; else status="-"; fi
                printf '  %-4s [%s]  %-19s %-11s %-11s %s\n' "$(( i + 1 ))" "$mark" "$id" "${CATEGORY[$id]}" "$status" "${TITLE[$id]}"
            done
            printf '\n  Type a number or name to pick or unpick a feature. You can type several: 1 3 7 or 1,3,7\n'
            printf '  a = all  n = none  d = use defaults  s = show details  i = install  q = quit\n'
            printf '\nChoice: '
            read_choice
            case $answer in
                "") continue ;;
                i|I|install|done) break ;;
                q|Q|quit) info "Cancelled: nothing was changed."; exit 0 ;;
                a|A|all) select_all ;;
                n|N|none) SELECTED=() ;;
                d|D|default|defaults) SELECTED=(); select_default ;;
                s|S|show|details) show_selected_details ;;
                *)
                    _pick_input=${answer//,/ }
                    _pick_input=${_pick_input//;/ }
                    read -r -a _pick_tokens <<< "$_pick_input"
                    if (( ${#_pick_tokens[@]} == 0 )); then
                        printf '  Unknown choice: %s\n' "$answer"
                    else
                        for _pick_token in "${_pick_tokens[@]}"; do
                            toggle_pick "$_pick_token"
                        done
                    fi
                    ;;
            esac
        done

        # Keep the user's own picks so declining the review drops dependencies
        # that were only added for that review.
        USER_PICKS=()
        for id in "${ORDER[@]}"; do
            [[ -n ${SELECTED[$id]:-} ]] && USER_PICKS[$id]=1
        done
        add_missing_depends "${ORDER[@]}"
        apply_excludes
        if (( ${#ADDED_DEPENDS[@]} > 0 )); then
            for note in "${ADDED_DEPENDS[@]}"; do
                printf '\n  Note: %s needs %s; added %s to the pick.\n' "${note%%:*}" "${note##*:}" "${note##*:}"
            done
        fi
        if [[ -n ${SELECTED[drop]:-} && -z ${SELECTED[desktop]:-} && -z ${EXCLUDED[desktop]:-} ]] && ! feature_installed desktop; then
            printf '\n  Drop works on its own, without the Cutefish desktop.\n'
            while true; do
                printf '  Install the Cutefish desktop too? [y/N]: '
                read_choice
                case $answer in
                    ""|n|N|no|NO) break ;;
                    y|Y|yes|YES)
                        SELECTED[desktop]=1
                        printf '  Added desktop to the pick.\n'
                        break
                        ;;
                    q|Q|quit) info "Cancelled: nothing was changed."; exit 0 ;;
                    *) printf '  Please answer y or n.\n' ;;
                esac
            done
        fi
        PICKED=()
        for id in "${ORDER[@]}"; do
            if [[ -n ${SELECTED[$id]:-} ]]; then PICKED+=("$id"); fi
        done
        if (( ${#PICKED[@]} == 0 )); then
            printf '\n  No features are picked. Pick at least one, or press q to quit.\n'
            continue
        fi
        printf '\n\033[1mYour features (%d)\033[0m\n\n' "${#PICKED[@]}"
        printf '  %-4s %-19s %-11s %s\n' "No." "FEATURE" "CATEGORY" "WHAT IT ADDS"
        for (( i = 0; i < ${#PICKED[@]}; i++ )); do
            id=${PICKED[$i]}
            printf '  %-4s %-19s %-11s %s\n' "$(( i + 1 ))" "$id" "${CATEGORY[$id]}" "${TITLE[$id]}"
        done
        printf '\n  Press Enter or y to install these features.\n'
        printf '  Press n to go back and change the pick, or q to quit.\n'
        printf '\nInstall these %d feature(s)? [Y/n]: ' "${#PICKED[@]}"
        read_choice
        case $answer in
            ""|y|Y|yes|YES) break ;;
            q|Q|quit) info "Cancelled: nothing was changed."; exit 0 ;;
            *)
                SELECTED=()
                for id in "${ORDER[@]}"; do
                    [[ -n ${USER_PICKS[$id]:-} ]] && SELECTED[$id]=1
                done
                continue
                ;;
        esac
    done
fi

# ---------------------------------------------------------------------------
# Remove
# ---------------------------------------------------------------------------

if [[ $ACTION == remove ]]; then
    (( ${#REMOVE[@]} > 0 )) || die "--remove needs at least one feature."
    remove_ids=()
    for id in "${REMOVE[@]}"; do
        id=$(normalize_feature_id "$id")
        [[ -n ${EXCLUDED[$id]:-} ]] && continue
        feature_exists "$id" || die "Unknown feature: $id (see --list)."
        remove_ids+=("$id")
    done
    if (( ! CUTERFISH_DRY_RUN && ${#remove_ids[@]} > 0 )); then
        library_prepare remove "${remove_ids[@]}"
    fi
    local_removed=0
    for id in "${REMOVE[@]}"; do
        id=$(normalize_feature_id "$id")
        [[ -n ${EXCLUDED[$id]:-} ]] && continue
        (( ++local_removed ))
        feature_exists "$id" || die "Unknown feature: $id (see --list)."
        dir="$(feature_dir "$id")"
        if ! library_has_file "features/$id/remove.sh"; then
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
CUTERFISH_INSTALLED_FEATURES=${SELECTED_ORDER[*]}
export CUTERFISH_INSTALLED_FEATURES

# The Cutefish login screen uses SDDM, which leaves the session's own lock
# screen in place; the compositor is no longer built for the MacShell handover.
CUTERFISH_INSTALL_GREETER=0
export CUTERFISH_INSTALL_GREETER

if (( ! CUTERFISH_DRY_RUN )); then
    if (( EUID == 0 )) && [[ ${CUTERFISH_ALLOW_ROOT:-0} != 1 ]]; then
        die "Do not run this script as root. Run it as your normal user; it calls sudo when needed."
    fi
    # A standalone install fetches the files of the selected features before
    # it starts, and the pre-built packages when they are in use.
    if (( CUTERFISH_LIBRARY_REMOTE )); then
        library_prepare install "${SELECTED_ORDER[@]}"
    fi
    for id in "${SELECTED_ORDER[@]}"; do
        [[ -f $(feature_dir "$id")/install.sh ]] || die "Feature '$id' is listed in the library but its install.sh is missing: $(feature_dir "$id")/install.sh"
    done
fi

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

command -v systemctl >/dev/null 2>&1 || warn "systemctl is not installed. Cutefish needs systemd."
migrate_legacy_workdirs "$CUTERFISH_WORKDIR"
mkdir -p "$CUTERFISH_WORKDIR" "$CUTERFISH_STATE_DIR" || die "Cannot create the work directory: $CUTERFISH_WORKDIR"
CUTERFISH_WORKDIR=$(cd "$CUTERFISH_WORKDIR" && pwd -P)
export CUTERFISH_WORKDIR
export CUTEFISH_RUN_TS=$CUTERFISH_RUN_TS
export CUTEFISH_SETUP_DM=$CUTERFISH_SETUP_DM
export CUTEFISH_ALLOW_ROOT=$CUTERFISH_ALLOW_ROOT
LIBRARY_LOG="$CUTERFISH_WORKDIR/library.log"

DONE=()
FAILED=
FEATURE_TOTAL=${#SELECTED_ORDER[@]}
FEATURE_INDEX=0
for id in "${SELECTED_ORDER[@]}"; do
    FEATURE_INDEX=$(( FEATURE_INDEX + 1 ))
    dir="$(feature_dir "$id")"
    [[ -f $dir/install.sh ]] || die "Feature $id has no install.sh."
    step "[$id] ${TITLE[$id]}"
    progress_line "Feature $id (${FEATURE_INDEX}/${FEATURE_TOTAL})" "$(( FEATURE_INDEX - 1 ))" "$FEATURE_TOTAL"
    if CUTERFISH_FEATURE=$id bash "$dir/install.sh" 2>&1 | tee -a "$LIBRARY_LOG"; then
        :
    else
        FAILED=$id
        break
    fi
    feature_mark_installed "$id"
    DONE+=("$id")
done
if [[ -z $FAILED ]]; then
    progress_line "All selected features finished" "$FEATURE_TOTAL" "$FEATURE_TOTAL"
fi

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
run_hint="bash install.sh"
walk_hint="bash install.sh"
if (( CUTERFISH_LIBRARY_REMOTE )); then
    run_hint="$CUTERFISH_ROOT/install.sh"
    walk_hint="$run_hint"
    printf '  library:            %s\n' "$CUTERFISH_ROOT"
    if [[ -x $HOME/.local/bin/cuterfish ]]; then
        walk_hint=cuterfish
        printf '  command:            %s (short command: cuterfish after the next login)\n' "$HOME/.local/bin/cuterfish"
    fi
fi
cat <<EOF

Next steps:
  - Log out and back in (or reboot) so the desktop, the theme and the login
    screen pick up the new files.
  - Run $run_hint --list at any time to see what is installed, or
    $run_hint --features <name> to add another feature later.
  - Run $walk_hint with no options to open the walkthrough again.
EOF
