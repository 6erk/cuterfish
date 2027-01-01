#!/usr/bin/env bash
# Tune the existing Firefox profile and add the Cutefish glass theme.
# Does not touch the Firefox account, logins, cookies, history or prefs.js.
#
# Usage: ./apply-firefox.sh [BACKUP_DIR]

set -Eeuo pipefail

SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
# shellcheck source-path=SCRIPTDIR
# shellcheck source=lib/common.sh
source "$SCRIPT_DIR/lib/common.sh"

init_target

if (( $# >= 1 )); then
    backup_root=$1
else
    backup_root=$(make_backup_dir firefox-run)
fi
backup="$backup_root/firefox"
mkdir -p "$backup"

# ---------------------------------------------------------------------------
# Find Firefox profiles anywhere on the system, not only in
# ~/.mozilla/firefox. CachyOS/Arch packages install Firefox under
# /usr/lib/firefox; profiles can also live in a custom folder, in Flatpak or
# Snap storage, or in another home directory.
# ---------------------------------------------------------------------------
declare -a profiles=()
declare -A seen_profiles=()

add_profile_dir() {
    local dir=$1
    [[ -n $dir && -d $dir && -f "$dir/prefs.js" ]] || return 0
    # Thunderbird profiles also have a prefs.js file; never touch them.
    case $dir in *thunderbird*|*Thunderbird*) return 0 ;; esac
    dir=$(cd "$dir" && pwd -P) || return 0
    [[ -n ${seen_profiles[$dir]:-} ]] && return 0
    seen_profiles[$dir]=1
    profiles+=("$dir")
}

profile_ini_paths() {
    local ini=$1 root=$2 rel
    local -a rel_paths=()
    mapfile -t rel_paths <<< "$(awk -F= '
        function trim(v) { gsub(/^[ \t]+|[ \t]+$/, "", v); return v }
        /^\[/ { sec = $0; gsub(/^\[|\]$/, "", sec); next }
        {
            key = trim($1)
            val = trim(substr($0, index($0, "=") + 1))
            if (key == "Path") path[sec] = val
            if (key == "Default" && val == "1") is_def[sec] = 1
            if (key == "Default" && sec ~ /^Install/) inst_def = val
        }
        END {
            any = 0
            for (s in is_def) {
                if (s in path) {
                    print path[s]
                    any = 1
                }
            }
            if (!any && inst_def != "") {
                for (s in path) {
                    if (path[s] == inst_def) {
                        print path[s]
                        any = 1
                    }
                }
            }
        }
    ' "$ini")"
    for rel in "${rel_paths[@]}"; do
        [[ -n $rel ]] || continue
        if [[ $rel == /* ]]; then
            add_profile_dir "$rel"
        else
            add_profile_dir "$root/$rel"
        fi
    done
}

profile_installs_defaults() {
    local ini=$1 root=$2 rel
    [[ -f $ini ]] || return 0
    while IFS= read -r rel; do
        [[ -n $rel ]] || continue
        if [[ $rel == /* ]]; then
            add_profile_dir "$rel"
        else
            add_profile_dir "$root/$rel"
        fi
    done < <(awk -F= '/^Default=/ { sub(/^[ \t]+/, "", $2); sub(/[ \t\r]+$/, "", $2); print $2 }' "$ini")
}

# A profile folder given by the user takes priority.
if [[ -n ${FIREFOX_PROFILE_DIR:-} ]]; then
    if [[ -f $FIREFOX_PROFILE_DIR/prefs.js ]]; then
        add_profile_dir "$FIREFOX_PROFILE_DIR"
    elif [[ -f $FIREFOX_PROFILE_DIR/profiles.ini ]]; then
        profile_ini_paths "$FIREFOX_PROFILE_DIR/profiles.ini" "$FIREFOX_PROFILE_DIR"
    fi
fi

# Usual profile folders first, then search the system for profiles.ini and
# loose profile folders (prefs.js + times.json).
standard_roots=(
    "$TARGET_HOME/.mozilla/firefox"
    "$TARGET_HOME/.var/app/org.mozilla.firefox/.mozilla/firefox"
    "$TARGET_HOME/snap/firefox/common/.mozilla/firefox"
    "$TARGET_HOME/.librewolf"
    "$TARGET_HOME/.var/app/io.gitlab.librewolf-community/.librewolf"
    "$TARGET_HOME/.zen"
    "$TARGET_HOME/.config/mozilla/firefox"
)
profile_search_roots=("$TARGET_HOME")
for root in /home /root /opt /usr/local /var/lib/flatpak /snap /var/lib/snapd /mnt /media /run/media; do
    [[ -d $root ]] && profile_search_roots+=("$root")
done

for root in "${standard_roots[@]}"; do
    if [[ -f $root/profiles.ini ]]; then
        profile_ini_paths "$root/profiles.ini" "$root"
    fi
    profile_installs_defaults "$root/installs.ini" "$root"
    if ((${#profiles[@]} == 0)) && [[ -d $root ]]; then
        newest=$(find "$root" -maxdepth 2 -name prefs.js -printf '%T@ %h\n' 2>/dev/null | sort -nr | head -n 1 | cut -d' ' -f2- || true)
        [[ -n $newest ]] && add_profile_dir "$newest"
    fi
done

# Search all readable places for profiles.ini or profile folders.
while IFS= read -r ini; do
    profile_ini_paths "$ini" "$(dirname "$ini")"
done < <(find "${profile_search_roots[@]}" -maxdepth 7 -type f -name profiles.ini 2>/dev/null | sort -u)

while IFS= read -r ini; do
    profile_installs_defaults "$ini" "$(dirname "$ini")"
done < <(find "${profile_search_roots[@]}" -maxdepth 7 -type f -name installs.ini 2>/dev/null | sort -u)

while IFS= read -r stamp; do
    add_profile_dir "$(dirname "$stamp")"
done < <(find "${profile_search_roots[@]}" -maxdepth 7 -type f -name times.json 2>/dev/null | sort -u)

if ((${#profiles[@]} == 0)); then
    warn "No Firefox profile was found on this system."
    warn "Looked for profiles.ini and profile folders under: ${profile_search_roots[*]}"
    warn "If Firefox uses a custom profile folder, run: FIREFOX_PROFILE_DIR=/path/to/profile ./apply-firefox.sh"
    exit 0
fi

# Find the installed Firefox program (native package, /opt, Flatpak, Snap).
firefox_bin=
for candidate in \
    "$(command -v firefox 2>/dev/null || true)" \
    /usr/lib/firefox/firefox \
    /usr/lib/firefox-esr/firefox \
    /usr/lib/librewolf/librewolf \
    /opt/firefox/firefox \
    /opt/firefox-esr/firefox; do
    if [[ -n $candidate && -x $candidate ]]; then
        firefox_bin=$candidate
        break
    fi
done
if [[ -n $firefox_bin ]]; then
    info "Firefox installation found: $firefox_bin"
else
    info "Firefox program not in a common path; using the profiles found under: ${profiles[*]}"
fi

user_js_src="$SYSTEM_THEMES_DIR/firefox/user.js"
user_chrome_src="$SYSTEM_THEMES_DIR/firefox/userChrome.css"
user_content_src="$SYSTEM_THEMES_DIR/firefox/userContent.css"
[[ -f $user_js_src && -f $user_chrome_src && -f $user_content_src ]] || die "Firefox theme files are missing from $SYSTEM_THEMES_DIR/firefox."

start_marker="// >>> Cutefish Enhancements (managed; remove to revert) >>>"
end_marker="// <<< Cutefish Enhancements <<<"
css_start_marker="/* >>> Cutefish Enhancements (managed; remove to revert) >>> */"
css_end_marker="/* <<< Cutefish Enhancements <<< */"
block_file=$(cuterfish_temp_file firefox-block)
user_chrome_file=$(cuterfish_temp_file firefox-chrome)
user_content_file=$(cuterfish_temp_file firefox-content)
cleanup_temps() { rm -f "$block_file" "$user_chrome_file" "$user_content_file"; }
trap cleanup_temps EXIT
{
    printf '%s\n' "$start_marker"
    cat "$user_js_src"
    printf '%s\n' "$end_marker"
} > "$block_file"

# The accent colour chosen in Cutefish Settings > Appearance becomes Firefox's
# accent: links and URLs in the URL bar dropdown, focus rings and selection.
# The index order matches overlay/cutefish-toolkit/src/ui/theme.h (accent).
accent_hex=#1A76FF
accent_conf="$TARGET_HOME/.config/cutefish/services.conf"
if [[ -r $accent_conf ]]; then
    accent_index=$(awk -F= '
        /^\[/ { sec = $0; gsub(/^\[|\]$/, "", sec); next }
        sec == "Appearance" {
            key = $1; gsub(/^[ \t]+|[ \t]+$/, "", key)
            if (key == "AccentColor") {
                v = $2; gsub(/^[ \t]+|[ \t\r]+$/, "", v); print v
            }
        }
    ' "$accent_conf" | tail -n 1)
    case $accent_index in
        0) accent_hex=#1A76FF ;;
        1) accent_hex=#FF5C6D ;;
        2) accent_hex=#35BF56 ;;
        3) accent_hex=#8266FF ;;
        4) accent_hex=#CA64AC ;;
        5) accent_hex=#FEA042 ;;
        6) accent_hex=#4F596B ;;
    esac
fi
sed "s/__CF_ACCENT__/${accent_hex}/g" "$user_chrome_src" > "$user_chrome_file"
{
    printf '%s\n' "$css_start_marker"
    sed "s/__CF_ACCENT__/${accent_hex}/g" "$user_content_src"
    printf '%s\n' "$css_end_marker"
} > "$user_content_file"
info "Firefox accent colour: $accent_hex"

for dir in "${profiles[@]}"; do
    name=$(basename "$dir")
    profile_backup="$backup/$name"
    mkdir -p "$profile_backup"
    info "Tuning Firefox profile: $dir"

    for rel in user.js chrome/userChrome.css chrome/userContent.css; do
        if [[ -e "$dir/$rel" || -L "$dir/$rel" ]]; then
            mkdir -p "$profile_backup/$(dirname "$rel")"
            cp -a "$dir/$rel" "$profile_backup/$rel"
        fi
    done

    replace_managed_block "$dir/user.js" "$start_marker" "$end_marker" "$block_file"
    mkdir -p "$dir/chrome"
    install -m 644 "$user_chrome_file" "$dir/chrome/userChrome.css"
    replace_managed_block "$dir/chrome/userContent.css" "$css_start_marker" "$css_end_marker" "$user_content_file"
    printf '%s\n' "$name" >> "$backup/tuned-profiles.txt"
done

# Refresh the managed profile before Firefox reads it. This also drops the old
# ui.systemUsesDarkTheme pref from prefs.js, so Firefox follows the Cutefish
# light/dark switch through the portal while it runs.
wrapper="$TARGET_HOME/.local/bin/cutefish-firefox"
mkdir -p "$(dirname "$wrapper")"
if [[ -f $wrapper ]]; then
    cp -a "$wrapper" "$backup/cutefish-firefox.user.orig"
fi
cat > "$wrapper" <<'WRAPPER'
#!/bin/sh
for injector in /usr/local/bin/theme-injector /usr/share/cutefish-enhancements/theme-injector; do
    if [ -x "$injector" ]; then
        "$injector" --apply --firefox-only >/dev/null 2>&1 || true
        break
    fi
done
exec "$@"
WRAPPER
chmod 755 "$wrapper"

# Launch the native Firefox desktop entry with Wayland enabled and client-side
# decorations forced, even from docks or launchers that ignore
# ~/.config/environment.d. Firefox keeps its own top bar and never gets a
# second system titlebar.
desktop_src=
desktop_search_dirs=(
    /usr/share/applications
    /usr/local/share/applications
    /var/lib/flatpak/exports/share/applications
    /var/lib/snapd/desktop/applications
)
for candidate in \
    /usr/share/applications/firefox.desktop \
    /usr/share/applications/firefox-esr.desktop \
    /usr/share/applications/org.mozilla.firefox.desktop \
    /usr/local/share/applications/firefox.desktop \
    /var/lib/flatpak/exports/share/applications/org.mozilla.firefox.desktop \
    /var/lib/snapd/desktop/applications/firefox_firefox.desktop; do
    if [[ -f $candidate ]]; then
        desktop_src=$candidate
        break
    fi
done
# Search the applications folders and /opt for any other Firefox desktop entry.
if [[ -z $desktop_src ]]; then
    while IFS= read -r candidate; do
        [[ -n $candidate ]] || continue
        desktop_src=$candidate
        break
    done < <(find "${desktop_search_dirs[@]}" /opt -maxdepth 4 -type f \
        \( -name '*firefox*.desktop' -o -name 'org.mozilla.firefox.desktop' \) 2>/dev/null | sort)
fi
if [[ -n $desktop_src ]]; then
    desktop_dir="$TARGET_HOME/.local/share/applications"
    desktop_dst="$desktop_dir/firefox.desktop"
    mkdir -p "$desktop_dir"
    if [[ -f $desktop_dst ]]; then
        cp -a "$desktop_dst" "$backup/firefox.desktop.user.orig"
    fi
    cp -a "$desktop_src" "$backup/firefox.desktop.system.orig"
    awk -v wrapper="$wrapper" '
        /^Exec=/ {
            rest = substr($0, 6)
            sub(/^\/usr\/bin\/env[ \t]+/, "", rest)
            while (rest ~ /^(MOZ_ENABLE_WAYLAND|MOZ_GTK_TITLEBAR_DECORATION|GTK_CSD)=[^ \t]+[ \t]+/)
                sub(/^(MOZ_ENABLE_WAYLAND|MOZ_GTK_TITLEBAR_DECORATION|GTK_CSD)=[^ \t]+[ \t]+/, "", rest)
            print "Exec=\"" wrapper "\" /usr/bin/env MOZ_ENABLE_WAYLAND=1 MOZ_GTK_TITLEBAR_DECORATION=client " rest
            next
        }
        { print }
    ' "$desktop_src" > "$desktop_dst"
    chmod 644 "$desktop_dst"
    if command -v update-desktop-database >/dev/null 2>&1; then
        update-desktop-database "$desktop_dir" >/dev/null 2>&1 || true
    fi
    info "Wayland launcher installed: $desktop_dst"
else
    warn "No native firefox.desktop was found. The Firefox profile was tuned anyway."
fi

# Run the shared injector once as well so prefs.js cleanup and backups use the
# same code path as the appearance service's live refresh.
if [[ -x $SCRIPT_DIR/theme-injector ]]; then
    python3 "$SCRIPT_DIR/theme-injector" --home "$TARGET_HOME" --no-system --apply --firefox-only >/dev/null 2>&1 || true
fi

info "Firefox tuning and theme applied. Backups: $backup"
info "Restart Firefox once to load the profile; later theme changes follow the desktop automatically."
