#!/usr/bin/env bash
# Cuterfish library fetcher: keeps the files of a standalone install in
# ~/.local/share/cuterfish and downloads only what the selected features need.
# install.sh sources it after lib/common.sh; a checkout uses its own files and
# never calls it.

LIBRARY_DIR=
LIBRARY_TREE_JSON=
LIBRARY_TREE_TSV=
LIBRARY_STATE_FILE=
LIBRARY_RAW_URL=
declare -A LIBRARY_STATE=()

# Reuses the GitHub file listing for 60 seconds so a retry does not ask again.
LIBRARY_TREE_TTL=60

# The git blob SHA of a file: sha1("blob <bytes>\0" + content).
library_blob_sha() {
    local size
    size=$(wc -c < "$1" | tr -d '[:space:]') || return 1
    {
        printf 'blob %s\0' "$size"
        cat "$1"
    } | sha1sum | cut -d' ' -f1
}

library_human_size() {
    awk -v bytes="$1" 'BEGIN {
        if (bytes < 1024) printf "%d B", bytes
        else if (bytes < 1048576) printf "%.1f KiB", bytes / 1024
        else printf "%.1f MiB", bytes / 1048576
    }'
}

library_curl_escape() {
    local value=$1
    value=${value//\\/\\\\}
    value=${value//\"/\\\"}
    printf '%s' "$value"
}

library_state_load() {
    local sha path
    LIBRARY_STATE=()
    [[ -f $LIBRARY_STATE_FILE ]] || return 0
    while IFS=$'\t' read -r sha path; do
        [[ -n $path ]] && LIBRARY_STATE["$path"]=$sha
    done < "$LIBRARY_STATE_FILE"
}

library_state_save() {
    local path
    {
        for path in "${!LIBRARY_STATE[@]}"; do
            [[ -n $path ]] && printf '%s\t%s\n' "${LIBRARY_STATE[$path]}" "$path"
        done
    } | LC_ALL=C sort -k2 > "$LIBRARY_STATE_FILE.part" && mv -f "$LIBRARY_STATE_FILE.part" "$LIBRARY_STATE_FILE"
}

# Fetches the repository file listing (path, mode, size and blob SHA of every
# file on main) and parses it into LIBRARY_TREE_TSV. Downloads use the commit
# the listing belongs to, so every file comes from the same revision.
library_tree_ensure() {
    [[ -n $LIBRARY_DIR ]] || return 0
    local now mtime ref parsed=0
    now=$(date +%s)
    mtime=$(stat -c %Y "$LIBRARY_TREE_JSON" 2>/dev/null || printf 0)
    if [[ ! -s $LIBRARY_TREE_JSON ]] || (( now - mtime > LIBRARY_TREE_TTL )); then
        if curl -fsSL --retry 3 --retry-delay 2 --connect-timeout 20 --max-time 60 \
                -o "$LIBRARY_TREE_JSON.part" "$CUTERFISH_LIBRARY_TREE_URL" 2>/dev/null && \
                grep -q '"tree"' "$LIBRARY_TREE_JSON.part" && \
                ! grep -q '"truncated": *true' "$LIBRARY_TREE_JSON.part"; then
            mv -f "$LIBRARY_TREE_JSON.part" "$LIBRARY_TREE_JSON"
        else
            rm -f "$LIBRARY_TREE_JSON.part"
            [[ -s $LIBRARY_TREE_JSON ]] || die "Cannot download the Cuterfish file list from GitHub. Check your network and run the script again (GitHub limits anonymous requests for a short time)."
            warn "Could not refresh the Cuterfish file list; using the cached copy."
        fi
    fi
    ref=
    if command -v python3 >/dev/null 2>&1; then
        ref=$(python3 -c 'import json, sys; print(json.load(open(sys.argv[1])).get("sha", ""))' "$LIBRARY_TREE_JSON" 2>/dev/null || true)
    fi
    [[ -n $ref ]] || ref=$(awk -F'"' '/"sha":/ { print $4; exit }' "$LIBRARY_TREE_JSON")
    [[ -n $ref ]] || die "The Cuterfish file list is damaged: $LIBRARY_TREE_JSON. Remove it and run the script again."
    LIBRARY_RAW_URL=${CUTERFISH_LIBRARY_URL%/}
    if [[ $LIBRARY_RAW_URL == */main ]]; then
        LIBRARY_RAW_URL=${LIBRARY_RAW_URL%/main}/$ref
    fi
    if command -v python3 >/dev/null 2>&1; then
        if python3 - "$LIBRARY_TREE_JSON" > "$LIBRARY_TREE_TSV.part" <<'PY'
import json
import sys

with open(sys.argv[1], encoding="utf-8") as fh:
    data = json.load(fh)
for item in data.get("tree", []):
    if item.get("type") == "blob":
        sys.stdout.write("%s\t%s\t%s\t%s\n" % (
            item.get("sha", ""), item.get("mode", "100644"), item.get("size") or 0, item["path"]))
PY
        then
            parsed=1
        else
            rm -f "$LIBRARY_TREE_TSV.part"
        fi
    fi
    if (( ! parsed )); then
        awk '
            /"path":/ { line = $0; sub(/^[^"]*"path": *"/, "", line); sub(/",?[ \t]*$/, "", line); path = line }
            /"mode":/ { line = $0; sub(/^[^"]*"mode": *"/, "", line); sub(/".*$/, "", line); mode = line }
            /"type":/ { line = $0; sub(/^[^"]*"type": *"/, "", line); sub(/".*$/, "", line); type = line }
            /"sha":/  { line = $0; sub(/^[^"]*"sha": *"/, "", line); sub(/".*$/, "", line); sha = line }
            /"size":/ {
                line = $0; sub(/^[^"]*"size": */, "", line); sub(/,?[ \t]*$/, "", line); size = line
                if (type == "blob" && path != "") printf "%s\t%s\t%s\t%s\n", sha, mode, size, path
            }
        ' "$LIBRARY_TREE_JSON" > "$LIBRARY_TREE_TSV.part"
    fi
    [[ -s $LIBRARY_TREE_TSV.part ]] || {
        rm -f "$LIBRARY_TREE_TSV.part"
        die "Cannot read the Cuterfish file list. Remove $LIBRARY_TREE_JSON and run the script again."
    }
    mv -f "$LIBRARY_TREE_TSV.part" "$LIBRARY_TREE_TSV"
}

# Prints the TSV entries whose path is one of EXACT, starts with PREFIXES, and
# does not start with SKIP. The lists are space separated.
library_tree_filter() {
    local exact=$1 prefixes=$2 skip=$3
    awk -F'\t' -v exact="$exact" -v prefixes="$prefixes" -v skip="$skip" '
        BEGIN {
            ne = split(exact, e, " ")
            np = split(prefixes, p, " ")
            ns = split(skip, s, " ")
        }
        {
            for (i = 1; i <= ns; i++) if (s[i] != "" && index($4, s[i]) == 1) next
            for (i = 1; i <= ne; i++) if ($4 == e[i]) { print; next }
            for (i = 1; i <= np; i++) if (p[i] != "" && index($4, p[i]) == 1) { print; next }
        }
    ' "$LIBRARY_TREE_TSV"
}

# Verifies the downloaded .part files listed in ENTRY_FILE (sha, mode, path)
# and moves them into place. Prints the paths that failed.
library_finalize_parts() {
    local entry_file=$1
    if command -v python3 >/dev/null 2>&1; then
        python3 - "$LIBRARY_DIR" "$entry_file" <<'PY'
import hashlib
import os
import sys

lib, entries = sys.argv[1], sys.argv[2]
failed = []
with open(entries, encoding="utf-8") as fh:
    for line in fh:
        line = line.rstrip("\n")
        if not line:
            continue
        sha, mode, path = line.split("\t", 2)
        part = os.path.join(lib, path + ".part")
        dest = os.path.join(lib, path)
        try:
            with open(part, "rb") as f:
                data = f.read()
            if hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest() != sha:
                raise ValueError("checksum mismatch")
            os.makedirs(os.path.dirname(dest), exist_ok=True)
            if mode == "120000":
                os.unlink(part)
                if os.path.lexists(dest):
                    os.unlink(dest)
                os.symlink(data.decode(), dest)
            else:
                os.chmod(part, 0o755 if mode == "100755" else 0o644)
                os.replace(part, dest)
        except Exception:
            failed.append(path)
            try:
                os.unlink(part)
            except OSError:
                pass
print("\n".join(failed))
PY
        return 0
    fi
    # Without python3: check the files one by one.
    local sha mode path part dest actual target failed=""
    while IFS=$'\t' read -r sha mode path; do
        [[ -n $path ]] || continue
        part="$LIBRARY_DIR/$path.part"
        dest="$LIBRARY_DIR/$path"
        actual=
        [[ -f $part ]] && actual=$(library_blob_sha "$part" 2>/dev/null || true)
        if [[ $actual == "$sha" ]]; then
            if [[ $mode == 120000 ]]; then
                target=$(cat "$part")
                rm -f "$part" "$dest"
                mkdir -p "$(dirname "$dest")"
                if ! ln -s "$target" "$dest"; then failed+="$path"$'\n'; fi
            else
                mkdir -p "$(dirname "$dest")"
                if ! mv -f "$part" "$dest"; then
                    failed+="$path"$'\n'
                    continue
                fi
                if [[ $mode == 100755 ]]; then chmod 755 "$dest"; else chmod 644 "$dest"; fi
            fi
        else
            rm -f "$part"
            failed+="$path"$'\n'
        fi
    done < "$entry_file"
    printf '%s' "$failed"
}

# Syncs the TSV entries read from stdin into the library directory: files
# whose cached copy already matches are kept, missing or changed ones are
# downloaded with one parallel curl and verified.
library_sync_entries() {
    local label=$1
    local sha mode size path dest actual target computed job pid total=0 bytes=0 changed=0
    local -a jobs=()
    while IFS=$'\t' read -r sha mode size path; do
        [[ -n $path ]] || continue
        dest="$LIBRARY_DIR/$path"
        if [[ ${LIBRARY_STATE[$path]:-} == "$sha" ]]; then
            if [[ $mode == 120000 && -L $dest ]]; then
                continue
            elif [[ $mode != 120000 && -f $dest && ! -L $dest ]]; then
                if [[ $mode == 100755 && ! -x $dest ]]; then
                    chmod 755 "$dest" 2>/dev/null || true
                fi
                continue
            fi
        fi
        if [[ $mode == 120000 ]]; then
            if [[ -L $dest ]]; then
                target=$(readlink "$dest" 2>/dev/null || true)
                computed=$(printf 'blob %s\0%s' "$(printf '%s' "$target" | wc -c | tr -d '[:space:]')" "$target" | sha1sum | cut -d' ' -f1)
                if [[ $computed == "$sha" ]]; then
                    LIBRARY_STATE[$path]=$sha
                    changed=1
                    continue
                fi
            fi
        elif [[ -f $dest && ! -L $dest ]]; then
            actual=$(library_blob_sha "$dest" 2>/dev/null || true)
            if [[ $actual == "$sha" ]]; then
                if [[ $mode == 100755 && ! -x $dest ]]; then chmod 755 "$dest" 2>/dev/null || true; fi
                LIBRARY_STATE[$path]=$sha
                changed=1
                continue
            fi
        fi
        jobs+=("$sha"$'\t'"$mode"$'\t'"$size"$'\t'"$path")
        total=$(( total + 1 ))
        bytes=$(( bytes + size ))
    done
    if (( changed )); then library_state_save; fi
    (( total > 0 )) || return 0
    info "Fetching $total file(s) for $label ($(library_human_size "$bytes"))"
    local attempt entry_file cfg failed_out failed_path
    local -a pending=("${jobs[@]}") failed_jobs=()
    local -A failed=()
    for attempt in 1 2; do
        (( ${#pending[@]} > 0 )) || break
        entry_file=$(work_temp_file fetch-entries) || die "Cannot create a temporary file."
        cfg=$(work_temp_file curl-config) || { rm -f "$entry_file"; die "Cannot create a temporary file."; }
        : > "$entry_file"
        : > "$cfg"
        for job in "${pending[@]}"; do
            IFS=$'\t' read -r sha mode size path <<< "$job"
            printf '%s\t%s\t%s\n' "$sha" "$mode" "$path" >> "$entry_file"
            rm -f "$LIBRARY_DIR/$path.part"
            printf 'url = "%s"\n' "$(library_curl_escape "$LIBRARY_RAW_URL/$path")" >> "$cfg"
            printf 'output = "%s"\n' "$(library_curl_escape "$LIBRARY_DIR/$path.part")" >> "$cfg"
        done
        curl --fail --silent --show-error --location --retry 3 --retry-delay 2 \
            --connect-timeout 20 --max-time 300 --create-dirs --parallel --parallel-max 16 \
            -K "$cfg" 2>/dev/null || true
        if ! failed_out=$(library_finalize_parts "$entry_file"); then
            failed_out=$(printf '%s\n' "${pending[@]}" | cut -f4)
        fi
        failed_path=$failed_out
        rm -f "$entry_file" "$cfg"
        failed=()
        if [[ -n $failed_path ]]; then
            while IFS= read -r path; do
                [[ -n $path ]] && failed["$path"]=1
            done <<< "$failed_path"
        fi
        failed_jobs=()
        for job in "${pending[@]}"; do
            IFS=$'\t' read -r sha mode size path <<< "$job"
            if [[ -n ${failed[$path]:-} ]]; then
                failed_jobs+=("$job")
            else
                LIBRARY_STATE[$path]=$sha
                changed=1
            fi
        done
        pending=("${failed_jobs[@]}")
    done
    if (( changed )); then library_state_save; fi
    if (( ${#pending[@]} > 0 )); then
        for job in "${pending[@]}"; do
            IFS=$'\t' read -r sha mode size path <<< "$job"
            printf 'warning: could not fetch %s from %s\n' "$path" "$LIBRARY_RAW_URL" >&2
        done
        die "Could not download every Cuterfish library file. Check your network and run the script again."
    fi
}

# Removes cached feature files that no longer exist in the repository.
library_prune() {
    [[ -d $LIBRARY_DIR/features ]] || return 0
    local tree_list local_list rel pruned=0
    tree_list=$(work_temp_file tree-list) || return 0
    local_list=$(work_temp_file local-list) || { rm -f "$tree_list"; return 0; }
    cut -f4 "$LIBRARY_TREE_TSV" > "$tree_list"
    ( cd "$LIBRARY_DIR" && find features \( -type f -o -type l \) -print ) > "$local_list"
    # awk lookup instead of comm: comm needs both inputs sorted in one
    # locale order, which differs between machines.
    while IFS= read -r rel; do
        [[ -n $rel ]] || continue
        rm -f "$LIBRARY_DIR/$rel"
        unset 'LIBRARY_STATE[$rel]'
        pruned=1
    done < <(awk 'NR == FNR { known[$0] = 1; next } !($0 in known) { print }' "$tree_list" "$local_list")
    rm -f "$tree_list" "$local_list"
    if (( pruned )); then
        library_state_save
        find "$LIBRARY_DIR/features" -mindepth 1 -type d -empty -delete 2>/dev/null || true
    fi
}

# True when the repository (or the checkout) has the given library file.
library_has_file() {
    local path=$1
    if (( CUTERFISH_LIBRARY_REMOTE )); then
        awk -F'\t' -v path="$path" '$4 == path { found = 1; exit } END { exit !found }' "$LIBRARY_TREE_TSV"
    else
        [[ -f $CUTERFISH_ROOT/$path ]]
    fi
}

# The installer, its helpers and every feature manifest (needed for the menu).
library_sync_core() {
    library_sync_entries "the feature list" < <(
        awk -F'\t' '
            $4 == "install.sh" || $4 == "lib/common.sh" || $4 == "lib/library.sh" ||
            $4 ~ /^features\/[^\/]+\/feature\.conf$/ { print }
        ' "$LIBRARY_TREE_TSV"
    )
}

# Entry point after install.sh sources the library: reads the listing and
# makes sure the installer and all feature manifests are cached and current.
library_init() {
    (( CUTERFISH_LIBRARY_REMOTE )) || return 0
    LIBRARY_DIR=$CUTERFISH_ROOT
    LIBRARY_TREE_JSON=$LIBRARY_DIR/.tree.json
    LIBRARY_TREE_TSV=$LIBRARY_DIR/.tree.tsv
    LIBRARY_STATE_FILE=$LIBRARY_DIR/.state.tsv
    library_tree_ensure
    library_state_load
    library_sync_core
    library_prune
}

# Fetches the scripts and payloads the given features need for MODE
# (install or remove) and drops cached files that left the repository.
library_prepare() {
    (( CUTERFISH_LIBRARY_REMOTE )) || return 0
    local mode=$1
    shift
    (( $# > 0 )) || return 0
    library_tree_ensure
    local id exact="" prefixes="" skip=""
    for id in "$@"; do
        case $id in
            desktop)
                prefixes+=" features/desktop/"
                # On Debian 13 the desktop installs pre-built packages and
                # never reads the source overlay; --from-source disables that.
                if [[ $mode != install ]] || (( CUTERFISH_PREBUILT )); then
                    skip+=" features/desktop/overlay/"
                fi
                ;;
            firefox-glass)
                # The Firefox layout runs the theme payload's Firefox script.
                exact+=" features/glass-theme/payload/system/apply-firefox.sh features/glass-theme/payload/system/theme-injector"
                prefixes+=" features/firefox-glass/ features/glass-theme/payload/system/lib/ features/glass-theme/payload/system/themes/firefox/"
                ;;
            *)
                prefixes+=" features/$id/"
                ;;
        esac
    done
    library_sync_entries "features: $*" < <(library_tree_filter "$exact" "$prefixes" "$skip")
    library_prune
}
