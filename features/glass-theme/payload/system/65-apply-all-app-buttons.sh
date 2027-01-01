#!/usr/bin/env bash
# Give every app the Cutefish window buttons, now and for apps installed later.
#
# The buttons are Cutefish's own stock drawing: monochrome circular plates with
# ink glyphs (x, minus, expand corners) at the top left, sitting in the app's
# own header or titlebar. No red/yellow/green traffic lights, and no extra
# system titlebar above client-side headers.
#
# What this script does:
#   - Cutefish apps and compositor windows: ColoredWindowControls=false, so the
#     stock Cutefish window-control code draws the glyph plates.
#   - Environment (system-wide and user): Qt asks for the compositor titlebar
#     (Cutefish plates), Firefox asks for its own top bar, GTK/Firefox/
#     Electron run on Wayland, and GTK apps ask xdg-desktop-portal for file
#     dialogs so they open Cutefish's own file picker. GTK_CSD is not set: it
#     made GTK and Firefox draw a second header bar on top of their own.
#   - GTK 3, GTK 4 and libadwaita: the apps keep their own header. CSS restyles
#     their existing header window buttons in place with Cutefish's plate
#     drawing, in the Cutefish order (close, minimize, maximize on the left).
#     The symbolic close/minimize/maximize/restore icons are replaced with
#     the Cutefish window-control glyphs in the icon theme. Installed
#     system-wide, in the user config, in /etc/skel and in /etc/gtk-*, so
#     future apps get it too.
#   - Qt/KDE: Kvantum CutefishGlass as the default for all users.
#   - Firefox: tabs stay in Firefox's own top bar, with client-side decoration
#     forced. userChrome.css redraws the existing window buttons in place with
#     the Cutefish plate drawing and the toolkit's window-control glyphs. It
#     also styles Firefox's back/forward buttons like Cutefish Settings'
#     NavigationButtons pill and its sidebar button like Cutefish Calendar's
#     sidebar button.
#   - Aeri (ytm-rs): its own titlebar mode draws the window buttons in its own
#     top row, so no extra system titlebar on top. A YTM_NATIVE_TITLEBAR
#     value in its launcher or autostart entry (which forces the system
#     titlebar) is removed.
#   - Chromium/Chrome/Brave/Edge: keep their own titlebar (no extra system
#     titlebar). This script removes the old system-titlebar policy and pref
#     from earlier versions of this script.
#
# Usage: ./65-apply-all-app-buttons.sh [BACKUP_DIR]

set -Eeuo pipefail

SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
# shellcheck source-path=SCRIPTDIR
# shellcheck source=lib/common.sh
source "$SCRIPT_DIR/lib/common.sh"

if (( $# > 0 )); then
    case "$1" in
        -h|--help)
            cat <<EOF
Usage: ${0##*/} [BACKUP_DIR]

Apply the Cutefish window buttons to all apps and future apps: stock Cutefish
buttons in Cutefish apps, system-wide and per-user environment, GTK 3/4 and
libadwaita in-place button styling, Qt/Kvantum defaults, and Firefox in-place
button styling. Backups go to BACKUP_DIR, or to a new timestamped directory
under ~/.local/share/cutefish-enhancements/backups/. Log out and back in after
it runs.
EOF
            exit 0
            ;;
        -*) die "Unknown option: $1" ;;
    esac
fi

init_sudo
init_target
command -v python3 >/dev/null 2>&1 || die "python3 is required to edit browser profiles and policies."

if (( $# >= 1 )); then
    backup=$1
else
    backup=$(make_backup_dir all-app-buttons)
fi
mkdir -p "$backup"

# Back up a file whether it is a user file or a system file.
backup_any() {
    local src=$1
    [[ -e $src || -L $src ]] || return 0
    local rel=${src#/}
    mkdir -p "$backup/$(dirname "$rel")"
    if ! cp -a -- "$src" "$backup/$rel" 2>/dev/null; then
        as_root cat -- "$src" > "$backup/$rel" 2>/dev/null || true
    fi
}

# ---------------------------------------------------------------------------
# 1. Cutefish apps and compositor windows: use the stock Cutefish button
#    drawing (monochrome circular plates with ink glyphs), not the coloured
#    red/yellow/green traffic-light mode.
# ---------------------------------------------------------------------------
info "Using the stock Cutefish window buttons in Cutefish apps"

services_conf="$TARGET_HOME/.config/cutefish/services.conf"
backup_any "$services_conf"
mkdir -p "$(dirname "$services_conf")"
ini_set "$services_conf" Appearance ColoredWindowControls false

# ---------------------------------------------------------------------------
# 2. Environment for every app: system-wide, per shell, and for this user.
# ---------------------------------------------------------------------------
info "Writing the all-app environment (Qt, GTK, Firefox, Chromium/Electron)"

env_vars=(
    QT_QPA_PLATFORMTHEME=cutefish
    QT_STYLE_OVERRIDE=kvantum
    QT_WAYLAND_DISABLE_WINDOWDECORATION=1
    QT_QPA_UPDATE_IDLE_TIME=10
    MOZ_ENABLE_WAYLAND=1
    # Firefox draws its own top bar; never ask the compositor for a titlebar.
    MOZ_GTK_TITLEBAR_DECORATION=client
    ELECTRON_OZONE_PLATFORM_HINT=auto
    # GTK apps ask xdg-desktop-portal for file dialogs, which routes them to
    # Cutefish's native file picker instead of GTK's built-in chooser.
    GTK_USE_PORTAL=1
    # One icon/theme source for every GLib app, including those started
    # outside the Cutefish session (systemd user units, launchers).
    GSETTINGS_BACKEND=keyfile
)
# Keys that caused a second titlebar or double header bar, or force the
# system titlebar on Aeri, if they are present from an older setup. GTK_CSD=0
# is removed; the Firefox decoration value is replaced in place with "client"
# through env_vars.
obsolete_env_keys=(
    GTK_CSD
    YTM_NATIVE_TITLEBAR
)

stage=$(cuterfish_temp_dir app-buttons)
cleanup_stage() { rm -rf "$stage"; }
trap cleanup_stage EXIT

# 2a. systemd user manager, imported by cutefish-session for every app it starts.
env_conf_system=/etc/environment.d/60-cutefish-window-buttons.conf
backup_any "$env_conf_system"
{
    printf '# Managed by Cutefish Enhancements (65-apply-all-app-buttons.sh)\n'
    printf '%s\n' "${env_vars[@]}"
} > "$stage/system-environment.d.conf"
as_root install -Dm644 "$stage/system-environment.d.conf" "$env_conf_system"

# 2b. Login shells: terminals and anything started from them.
profile_conf=/etc/profile.d/60-cutefish-window-buttons.sh
backup_any "$profile_conf"
{
    printf '# Managed by Cutefish Enhancements (65-apply-all-app-buttons.sh)\n'
    for kv in "${env_vars[@]}"; do
        printf 'export %s\n' "$kv"
    done
} > "$stage/profile.sh"
as_root install -Dm644 "$stage/profile.sh" "$profile_conf"

# 2c. PAM login environment: reaches the session even without systemd import.
etc_environment=/etc/environment
backup_any "$etc_environment"
env_tmp="$stage/environment"
if [[ -f $etc_environment ]]; then
    cp "$etc_environment" "$env_tmp"
else
    : > "$env_tmp"
fi
for key in "${obsolete_env_keys[@]}"; do
    sed -i "/^${key}=/d" "$env_tmp"
done
for kv in "${env_vars[@]}"; do
    key=${kv%%=*}
    if grep -q "^${key}=" "$env_tmp"; then
        sed -i "s|^${key}=.*|${kv}|" "$env_tmp"
    else
        printf '%s\n' "$kv" >> "$env_tmp"
    fi
done
as_root install -Dm644 "$env_tmp" "$etc_environment"

# 2d. This user's environment.d file (also read by cutefish-session).
env_conf_user="$TARGET_HOME/.config/environment.d/60-cutefish-enhancements.conf"
backup_any "$env_conf_user"
{
    printf '# Managed by Cutefish Enhancements (65-apply-all-app-buttons.sh)\n'
    printf '%s\n' "${env_vars[@]}"
} > "$stage/user-environment.d.conf"
mkdir -p "$(dirname "$env_conf_user")"
install -m 644 "$stage/user-environment.d.conf" "$env_conf_user"

# ---------------------------------------------------------------------------
# 3. GTK 3, GTK 4 and libadwaita: Cutefish monochrome buttons in the app's own
#    header, never an added title bar.
# ---------------------------------------------------------------------------
info "Installing GTK 3/4 and libadwaita window-button styling"

as_root install -d /usr/share/cutefish-enhancements/gtk/icons
# The full Cutefish look for GTK 3 (cutefish-3.css, also installed under the
# stable gtk-3.0.css name that /etc/gtk-3.0/gtk.css imports), GTK 4 / libadwaita
# (gtk-4.0.css) and the default light/dark palettes.
as_root install -m 644 "$SYSTEM_THEMES_DIR/gtk/cutefish-3.css" /usr/share/cutefish-enhancements/gtk/cutefish-3.css
as_root install -m 644 "$SYSTEM_THEMES_DIR/gtk/cutefish-3.css" /usr/share/cutefish-enhancements/gtk/gtk-3.0.css
as_root install -m 644 "$SYSTEM_THEMES_DIR/gtk/gtk-4.0.css" /usr/share/cutefish-enhancements/gtk/gtk-4.0.css
as_root install -m 644 "$SYSTEM_THEMES_DIR/gtk/cutefish-light.css" /usr/share/cutefish-enhancements/gtk/cutefish-light.css
as_root install -m 644 "$SYSTEM_THEMES_DIR/gtk/cutefish-dark.css" /usr/share/cutefish-enhancements/gtk/cutefish-dark.css

# The live palette with the user's accent colour. cutefish-services rewrites it
# at login and when dark mode or the accent changes; install a default now so
# the user stylesheets never import a missing file.
palette_file="$TARGET_HOME/.config/cutefish/gtk-colors.css"
if [[ ! -f $palette_file ]]; then
    mkdir -p "$(dirname "$palette_file")"
    install -m 644 "$SYSTEM_THEMES_DIR/gtk/cutefish-light.css" "$palette_file"
fi

# Cutefish GTK 3 theme wrappers: GTK 3 apps pick their theme by name.
# Cutefish's appearance service names it "Cutefish-Light" in light mode and
# "Cutefish-Dark" in dark mode. GTK 3 resolves the name "Adwaita" itself to
# its built-in light theme and ignores a theme folder with that name, and it
# has no built-in "Cutefish-Dark" or "Adwaita-dark" (those names fell back to
# light Adwaita). These wrappers give the names the built-in Adwaita plus the
# Cutefish palette (cutefish-light.css or cutefish-dark.css) and the Cutefish
# look (cutefish-3.css, next to the wrapper). Installed for all users and in
# the user's own theme folder, which Flatpak apps can see too. The Adwaita and
# Adwaita-dark folders stay for apps and configurations that name them.
for theme in Cutefish-Light Cutefish-Dark Adwaita Adwaita-dark; do
    wrapper_dir="$SYSTEM_THEMES_DIR/gtk/adwaita/$theme/gtk-3.0"
    for root in /usr/share/themes "$TARGET_HOME/.local/share/themes"; do
        theme_dir="$root/$theme/gtk-3.0"
        for f in cutefish-light.css cutefish-dark.css cutefish-3.css gtk.css gtk-dark.css; do
            src="$wrapper_dir/$f"
            case $f in
                cutefish-*) src="$SYSTEM_THEMES_DIR/gtk/$f" ;;
            esac
            [[ -f $src ]] || continue
            target="$theme_dir/$f"
            backup_any "$target"
            if [[ $target == "$TARGET_HOME"/* ]]; then
                mkdir -p "$theme_dir"
                install -m 644 "$src" "$target"
            else
                as_root install -Dm644 "$src" "$target"
            fi
        done
    done
done

# The buttons in GTK headers draw the symbolic icons window-close-symbolic,
# window-minimize-symbolic, window-maximize-symbolic and window-restore-symbolic.
# Put the Cutefish window-control glyphs in their place, in the Cutefish icon
# theme and in hicolor as a fallback. The apps keep their own header and their
# own button widgets, but the glyphs are now the Cutefish ones.
for icon in close minimize maximize restore; do
    icon_src="$SYSTEM_THEMES_DIR/gtk/icons/window-$icon-symbolic.svg"
    as_root install -m 644 "$icon_src" "/usr/share/cutefish-enhancements/gtk/icons/window-$icon-symbolic.svg"
    for theme_dir in /usr/share/icons/Cutefish /usr/share/icons/Cutefish-dark; do
        [[ -d $theme_dir ]] || continue
        for sub in actions/symbolic actions@2x/symbolic actions@3x/symbolic symbolic/actions; do
            [[ -d $theme_dir/$sub ]] || continue
            target="$theme_dir/$sub/window-$icon-symbolic.svg"
            backup_any "$target"
            as_root install -m 644 "$icon_src" "$target"
        done
    done
    target="/usr/share/icons/hicolor/scalable/actions/window-$icon-symbolic.svg"
    backup_any "$target"
    as_root install -Dm644 "$icon_src" "$target"
    # Flatpak and Snap apps see the user's icon folder, not the host's
    # /usr/share/icons, so put the same glyphs in the user's hicolor theme.
    user_hicolor="$TARGET_HOME/.local/share/icons/hicolor/scalable/actions"
    user_target="$user_hicolor/window-$icon-symbolic.svg"
    backup_any "$user_target"
    mkdir -p "$user_hicolor"
    install -m 644 "$icon_src" "$user_target"
done

# Sidebar toggles use the Cutefish panel glyph (rounded square with a chevron,
# from sidebar-show-symbolic.svg) instead of the GNOME/KDE hamburger. GTK apps
# ask for sidebar-show-symbolic (also aliased as show-sidebar-symbolic and
# view-sidebar-symbolic); Qt/KDE apps such as Dolphin ask for show-sidebar.
sidebar_symbolic="$SYSTEM_THEMES_DIR/gtk/icons/sidebar-show-symbolic.svg"
for icon in sidebar-show-symbolic show-sidebar-symbolic view-sidebar-symbolic; do
    as_root install -m 644 "$sidebar_symbolic" "/usr/share/cutefish-enhancements/gtk/icons/$icon.svg"
    for theme_dir in /usr/share/icons/Cutefish /usr/share/icons/Cutefish-dark; do
        [[ -d $theme_dir ]] || continue
        for sub in actions/symbolic actions@2x/symbolic actions@3x/symbolic symbolic/actions; do
            [[ -d $theme_dir/$sub ]] || continue
            target="$theme_dir/$sub/$icon.svg"
            backup_any "$target"
            as_root install -m 644 "$sidebar_symbolic" "$target"
        done
    done
    target="/usr/share/icons/hicolor/scalable/actions/$icon.svg"
    backup_any "$target"
    as_root install -Dm644 "$sidebar_symbolic" "$target"
    user_target="$TARGET_HOME/.local/share/icons/hicolor/scalable/actions/$icon.svg"
    backup_any "$user_target"
    mkdir -p "$(dirname "$user_target")"
    install -m 644 "$sidebar_symbolic" "$user_target"
done
sidebar_symbol="$SYSTEM_THEMES_DIR/gtk/icons/show-sidebar.svg"
for size in 16 22 24; do
    target="/usr/share/icons/Cutefish/actions/$size/show-sidebar.svg"
    backup_any "$target"
    as_root install -Dm644 "$sidebar_symbol" "$target"
done
for theme_dir in /usr/share/icons/Cutefish /usr/share/icons/Cutefish-dark; do
    [[ -d $theme_dir ]] || continue
    for sub in actions/symbolic actions@2x/symbolic actions@3x/symbolic symbolic/actions; do
        [[ -d $theme_dir/$sub ]] || continue
        target="$theme_dir/$sub/show-sidebar.svg"
        backup_any "$target"
        as_root install -m 644 "$sidebar_symbol" "$target"
    done
done
for target in /usr/share/icons/hicolor/scalable/actions/show-sidebar.svg \
    "$TARGET_HOME/.local/share/icons/hicolor/scalable/actions/show-sidebar.svg"; do
    backup_any "$target"
    if [[ $target == "$TARGET_HOME"/* ]]; then
        mkdir -p "$(dirname "$target")"
        install -m 644 "$sidebar_symbol" "$target"
    else
        as_root install -Dm644 "$sidebar_symbol" "$target"
    fi
done

# Cutefish icon pack: aliases for common third-party GTK/Qt apps and Adwaita
# in the fallback chain, so non-Cutefish apps get native Cutefish icons and no
# standard symbolic icon turns up blank or transparent. No app-specific icons
# are added to the Cutefish pack itself.
if [[ -d /usr/share/icons/Cutefish ]]; then
    icon_index=/usr/share/icons/Cutefish/index.theme
    if [[ -f $icon_index ]]; then
        python3 - "$icon_index" "$stage/index.theme" <<'ICONPY'
import sys
text = open(sys.argv[1], encoding="utf-8", errors="replace").read().splitlines()
out, replaced = [], False
for line in text:
    if line.strip().startswith("Inherits="):
        if not replaced:
            out.append("Inherits=hicolor,breeze,Adwaita")
            replaced = True
        continue
    out.append(line)
if not replaced:
    out.insert(1, "Inherits=hicolor,breeze,Adwaita")
open(sys.argv[2], "w", encoding="utf-8").write("\n".join(out) + "\n")
ICONPY
        if ! cmp -s "$icon_index" "$stage/index.theme"; then
            backup_any "$icon_index"
            as_root install -Dm644 "$stage/index.theme" "$icon_index"
        fi
    fi

    while read -r alias target; do
        [[ -n $alias && -f /usr/share/icons/Cutefish/apps/scalable/$target ]] || continue
        link="/usr/share/icons/Cutefish/apps/scalable/$alias"
        if [[ ! -e $link && ! -L $link ]]; then
            as_root ln -sfn "$target" "$link"
        fi
    done <<'ICONALIAS'
org.gnome.Nautilus.svg system-file-manager.svg
nautilus.svg system-file-manager.svg
org.kde.dolphin.svg system-file-manager.svg
dolphin.svg system-file-manager.svg
org.gnome.Calendar.svg calendar.svg
org.gnome.Calendar.Devel.svg calendar.svg
org.gnome.TextEditor.svg accessories-text-editor.svg
org.gnome.gedit.svg accessories-text-editor.svg
gedit.svg accessories-text-editor.svg
org.gnome.Terminal.svg utilities-terminal.svg
org.gnome.Console.svg utilities-terminal.svg
kgx.svg utilities-terminal.svg
org.kde.konsole.svg utilities-terminal.svg
konsole.svg utilities-terminal.svg
org.kde.kate.svg accessories-text-editor.svg
kate.svg accessories-text-editor.svg
org.gnome.Evince.svg accessories-document-viewer.svg
org.gnome.Papers.svg accessories-document-viewer.svg
org.kde.okular.svg accessories-document-viewer.svg
vlc.svg multimedia-video-player.svg
org.gnome.Rhythmbox3.svg cutefish-music.svg
spotify.svg cutefish-music.svg
org.gnome.Settings.svg preferences-system.svg
gnome-control-center.svg preferences-system.svg
org.gnome.Software.svg system-software-install.svg
org.gnome.DiskUtility.svg gnome-disks.svg
org.gnome.SystemMonitor.svg utilities-system-monitor.svg
org.gnome.NautilusPreviewer.svg cutefish-preview.svg
anytype.svg accessories-text-editor.svg
localsend.svg network-workgroup.svg
ICONALIAS
fi

# GTK looks icons up through each theme's icon-theme.cache. A cache built
# before icons were installed makes GTK and the toolkit show empty slots, so
# rebuild it after every icon change (Cutefish, hicolor and user hicolor).
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    for theme_dir in /usr/share/icons/Cutefish /usr/share/icons/Cutefish-dark /usr/share/icons/hicolor; do
        [[ -d $theme_dir ]] || continue
        as_root gtk-update-icon-cache -f -t "$theme_dir" >/dev/null 2>&1 || true
    done
    user_hicolor_root="$TARGET_HOME/.local/share/icons/hicolor"
    if [[ -d $user_hicolor_root ]]; then
        gtk-update-icon-cache -f -t "$user_hicolor_root" >/dev/null 2>&1 || true
    fi
fi

cs_start='/* >>> Cutefish Enhancements window buttons (managed) >>> */'
cs_end='/* <<< Cutefish Enhancements window buttons <<< */'

css_block() {
    local src=$1 out=$2
    {
        printf '%s\n' "$cs_start"
        cat "$src"
        printf '%s\n' "$cs_end"
    } > "$out"
}

# The Cutefish rules live inline in the user CSS so native, Flatpak and Snap
# GTK apps all get them. The stylesheets use named colours, so the palette is
# imported first (cutefish-services rewrites it when dark mode or the accent
# changes; rewriting the user file then makes running apps reload it).
gtk4_header='/* Cutefish GTK 4 managed stylesheet: imports then the Cutefish rules. */'

gtk_css_content() {
    local ver=$1
    if [[ $ver == 3.0 ]]; then
        printf '%s\n' "$SYSTEM_THEMES_DIR/gtk/cutefish-3.css"
    else
        printf '%s\n' "$SYSTEM_THEMES_DIR/gtk/gtk-4.0.css"
    fi
}

write_user_css() {
    local ver=$1 css palette_import
    css="$TARGET_HOME/.config/gtk-$ver/gtk.css"
    palette_import="file://$TARGET_HOME/.config/cutefish/gtk-colors.css"
    backup_any "$css"
    mkdir -p "$(dirname "$css")"
    local block="$stage/gtk-$ver-block.css"
    css_block "$(gtk_css_content "$ver")" "$block"
    if [[ $ver == 4.0 && -f $css ]] && ! grep -qF "$gtk4_header" "$css"; then
        # A foreign stylesheet (an old theme dump made of thousands of @define-color
        # rules) would override the Cutefish palette. The backup keeps a copy.
        rm -f "$css"
    fi
    if [[ $ver == 4.0 ]]; then
        replace_managed_block "$css" "$cs_start" "$cs_end" "$block"
        if ! grep -qF "$gtk4_header" "$css"; then
            sed -i "1i\\$gtk4_header" "$css"
        fi
    else
        replace_managed_block "$css" "$cs_start" "$cs_end" "$block"
    fi
    ensure_css_import "$css" "file:///usr/share/cutefish-services/gtk/gtk-$ver.css"
    ensure_css_import "$css" "$palette_import"
}

for ver in 3.0 4.0; do
    write_user_css "$ver"
done

# Same block in /etc/skel so a new user account starts with it. The palette
# import is added at login by cutefish-services, which knows the user's home.
if [[ -d /etc/skel ]]; then
    for ver in 3.0 4.0; do
        skel_css=/etc/skel/.config/gtk-$ver/gtk.css
        backup_any "$skel_css"
        css_block "$(gtk_css_content "$ver")" "$stage/skel-gtk-$ver-block.css"
        skel_tmp="$stage/skel-gtk-$ver.css"
        if [[ $ver == 4.0 && -f $skel_css ]] && ! grep -qF "$gtk4_header" "$skel_css"; then
            : > "$skel_tmp"
        elif [[ -f $skel_css ]]; then
            cp "$skel_css" "$skel_tmp"
        else
            : > "$skel_tmp"
        fi
        replace_managed_block "$skel_tmp" "$cs_start" "$cs_end" "$stage/skel-gtk-$ver-block.css"
        if [[ $ver == 4.0 ]] && ! grep -qF "$gtk4_header" "$skel_tmp"; then
            sed -i "1i\\$gtk4_header" "$skel_tmp"
        fi
        ensure_css_import "$skel_tmp" "file:///usr/share/cutefish-services/gtk/gtk-$ver.css"
        as_root install -Dm644 "$skel_tmp" "$skel_css"
    done
fi

# System-wide GTK CSS for all accounts, where GTK reads it: the default light
# palette first, then the Cutefish rules. A user's own gtk.css (the block
# above, with the live palette) is loaded after it and wins.
for ver in 3.0 4.0; do
    sys_css=/etc/gtk-$ver/gtk.css
    backup_any "$sys_css"
    sys_tmp="$stage/sys-gtk-$ver.css"
    if [[ -f $sys_css ]]; then cp "$sys_css" "$sys_tmp"; else : > "$sys_tmp"; fi
    ensure_css_import "$sys_tmp" "file:///usr/share/cutefish-enhancements/gtk/cutefish-light.css"
    ensure_css_import "$sys_tmp" "file:///usr/share/cutefish-enhancements/gtk/gtk-$ver.css"
    as_root install -Dm644 "$sys_tmp" "$sys_css"
done

# Put close, minimize, maximize on the left, as in the Cutefish apps, for GTK
# CSD headers too. Cutefish's appearance service rewrites this key at login;
# its own writer in cutefish-services must use the same layout.
gtk_icon_theme=()
[[ -d /usr/share/icons/Cutefish ]] && gtk_icon_theme=(gtk-icon-theme-name Cutefish)

for ver in 3.0 4.0; do
    ini_set "$TARGET_HOME/.config/gtk-$ver/settings.ini" Settings gtk-decoration-layout 'close,minimize,maximize:'
    if (( ${#gtk_icon_theme[@]} > 0 )); then
        ini_set "$TARGET_HOME/.config/gtk-$ver/settings.ini" Settings "${gtk_icon_theme[@]}"
    fi

    sys_settings=/etc/gtk-$ver/settings.ini
    backup_any "$sys_settings"
    sys_tmp="$stage/sys-gtk-$ver-settings.ini"
    if [[ -f $sys_settings ]]; then cp "$sys_settings" "$sys_tmp"; else : > "$sys_tmp"; fi
    ini_set "$sys_tmp" Settings gtk-decoration-layout 'close,minimize,maximize:'
    if (( ${#gtk_icon_theme[@]} > 0 )); then
        ini_set "$sys_tmp" Settings "${gtk_icon_theme[@]}"
    fi
    as_root install -Dm644 "$sys_tmp" "$sys_settings"

    if [[ -d /etc/skel ]]; then
        skel_settings=/etc/skel/.config/gtk-$ver/settings.ini
        backup_any "$skel_settings"
        skel_tmp="$stage/skel-gtk-$ver-settings.ini"
        if [[ -f $skel_settings ]]; then cp "$skel_settings" "$skel_tmp"; else : > "$skel_tmp"; fi
        ini_set "$skel_tmp" Settings gtk-decoration-layout 'close,minimize,maximize:'
        if (( ${#gtk_icon_theme[@]} > 0 )); then
            ini_set "$skel_tmp" Settings "${gtk_icon_theme[@]}"
        fi
        as_root install -Dm644 "$skel_tmp" "$skel_settings"
    fi
done

# Keep the GSettings keyfile copy in step too: GTK on Wayland reads the button
# layout from org.gnome.desktop.wm.preferences when the dconf/keyfile backend
# is active (Cutefish runs with GSETTINGS_BACKEND=keyfile).
if command -v gsettings >/dev/null 2>&1; then
    GSETTINGS_BACKEND=keyfile gsettings set org.gnome.desktop.wm.preferences button-layout 'close,minimize,maximize:' >/dev/null 2>&1 || true
fi

# GTK 4 reads theme, icon theme, font and button layout through the
# xdg-desktop-portal Settings interface on Wayland. Cutefish's portal does not
# implement Settings; xdg-desktop-portal-gtk does (from the keyfile GSettings
# backend, which has the Cutefish values). Put gtk first for Settings and make
# sure the gtk portal backend is not masked by an old GNOME-removal step.
info "Pointing the portal Settings interface at the GTK backend for GTK 4 apps"
portal_conf=/usr/share/xdg-desktop-portal/cutefish-portals.conf
if [[ -f $portal_conf ]]; then
    backup_any "$portal_conf"
    portal_tmp="$stage/cutefish-portals.conf"
    cp "$portal_conf" "$portal_tmp"
    if grep -q '^org\.freedesktop\.impl\.portal\.Settings=' "$portal_tmp"; then
        sed -i 's|^org\.freedesktop\.impl\.portal\.Settings=.*|org.freedesktop.impl.portal.Settings=gtk;cutefish;|' "$portal_tmp"
    else
        printf '\norg.freedesktop.impl.portal.Settings=gtk;cutefish;\n' >> "$portal_tmp"
    fi
    as_root install -Dm644 "$portal_tmp" "$portal_conf"
fi
gtk_portal_mask="$TARGET_HOME/.config/systemd/user/xdg-desktop-portal-gtk.service"
if [[ -L $gtk_portal_mask && $(readlink "$gtk_portal_mask") == /dev/null ]]; then
    backup_any "$gtk_portal_mask"
    rm -f "$gtk_portal_mask"
fi
if command -v systemctl >/dev/null 2>&1; then
    systemctl --user daemon-reload >/dev/null 2>&1 || true
    if systemctl --user is-active --quiet xdg-desktop-portal.service 2>/dev/null; then
        systemctl --user restart xdg-desktop-portal.service >/dev/null 2>&1 || true
    fi
fi

# ---------------------------------------------------------------------------
# 4. Qt/KDE: Kvantum CutefishGlass (light) and CutefishGlassDark (dark) as the
#    Qt default for all users and new apps.
# ---------------------------------------------------------------------------
info "Setting Kvantum CutefishGlass/CutefishGlassDark as the Qt default for all users"
accent_specs=("blue #1a76ff" "red #ff5c6d" "green #35bf56" "purple #8266ff" "pink #ca64ac" "orange #fea042" "grey #4f596b")
for variant in light dark; do
    if [[ $variant == dark ]]; then
        kv_base=/usr/share/Kvantum/KvMojave
        kv_base_name=KvMojave
        kv_prefix=CutefishGlassDark
    else
        kv_base=/usr/share/Kvantum/KvMojaveLight
        kv_base_name=KvMojaveLight
        kv_prefix=CutefishGlass
    fi
    for spec in "${accent_specs[@]}"; do
        read -r accent_name accent_hex <<< "$spec"
        accent_suffix=""
        [[ $accent_name != blue ]] && accent_suffix="${accent_name^}"
        kv_theme_name="$kv_prefix$accent_suffix"
        kv_theme="/usr/share/Kvantum/$kv_theme_name"
        if [[ -f "$kv_base/$kv_base_name.svg" && -f "$kv_base/$kv_base_name.kvconfig" ]]; then
            # Rebuild every run, as 60-apply-theme.sh does, so a rerun of this script
            # alone picks up a changed make-cutefish-glass.py.
            python3 "$SYSTEM_THEMES_DIR/kvantum/make-cutefish-glass.py" --variant "$variant" \
                --accent "$accent_hex" --base "$kv_base" --out "$stage/$kv_theme_name" || \
                die "Could not build the $kv_theme_name Kvantum theme."
            as_root rm -rf "$kv_theme"
            as_root install -d "$kv_theme"
            as_root cp -a "$stage/$kv_theme_name/." "$kv_theme/"
        elif [[ ! -f "$kv_theme/$kv_theme_name.kvconfig" ]]; then
            warn "Kvantum base ($kv_base) is not installed. Run 60-apply-theme.sh first; skipping $kv_theme_name."
        fi
    done
done

# Pick the theme for the current dark mode and accent (light and blue when unset).
services_conf="$TARGET_HOME/.config/cutefish/services.conf"
services_value() {
    awk -F= -v key="$2" '
        /^\[/ { in_section = ($0 == "[Appearance]"); next }
        in_section && $1 == key { sub(/^[^=]*=/, ""); print; exit }
    ' "$services_conf" 2>/dev/null || true
}
dark_mode=$(services_value "$services_conf" DarkMode)
accent_index=$(services_value "$services_conf" AccentColor)
case ${accent_index:-0} in
    1) accent_suffix=Red ;;
    2) accent_suffix=Green ;;
    3) accent_suffix=Purple ;;
    4) accent_suffix=Pink ;;
    5) accent_suffix=Orange ;;
    6) accent_suffix=Grey ;;
    *) accent_suffix="" ;;
esac
kv_theme_name=CutefishGlass
[[ ${dark_mode:-false} == true ]] && kv_theme_name=CutefishGlassDark
kv_theme_name+="$accent_suffix"
if [[ ! -f "/usr/share/Kvantum/$kv_theme_name/$kv_theme_name.kvconfig" ]]; then
    kv_theme_name=CutefishGlass
    [[ ${dark_mode:-false} == true ]] && kv_theme_name=CutefishGlassDark
fi
[[ -f "/usr/share/Kvantum/$kv_theme_name/$kv_theme_name.kvconfig" ]] || kv_theme_name=CutefishGlass

if [[ -f "/usr/share/Kvantum/$kv_theme_name/$kv_theme_name.kvconfig" ]]; then
    sys_kv=/etc/xdg/Kvantum/kvantum.kvconfig
    backup_any "$sys_kv"
    kv_tmp="$stage/kvantum.kvconfig"
    if [[ -f $sys_kv ]]; then cp "$sys_kv" "$kv_tmp"; else : > "$kv_tmp"; fi
    ini_set "$kv_tmp" General theme "$kv_theme_name"
    as_root install -Dm644 "$kv_tmp" "$sys_kv"

    ini_set "$TARGET_HOME/.config/Kvantum/kvantum.kvconfig" General theme "$kv_theme_name"

    for qtct in qt6ct qt5ct; do
        sys_qtct=/etc/xdg/$qtct/$qtct.conf
        backup_any "$sys_qtct"
        qt_tmp="$stage/$qtct.conf"
        if [[ -f $sys_qtct ]]; then cp "$sys_qtct" "$qt_tmp"; else : > "$qt_tmp"; fi
        ini_set "$qt_tmp" Appearance style kvantum
        ini_set "$qt_tmp" Appearance icon_theme Cutefish
        ini_set "$qt_tmp" Appearance standard_dialogs default
        as_root install -Dm644 "$qt_tmp" "$sys_qtct"

        user_qtct="$TARGET_HOME/.config/$qtct/$qtct.conf"
        mkdir -p "$(dirname "$user_qtct")"
        ini_set "$user_qtct" Appearance style kvantum
        ini_set "$user_qtct" Appearance icon_theme Cutefish
        ini_set "$user_qtct" Appearance standard_dialogs default
    done
fi

# ---------------------------------------------------------------------------
# 5. Firefox: tabs stay in Firefox's own top bar. userChrome.css redraws the
#    existing window buttons in place as Cutefish circles (no system titlebar).
#    Remove a system-titlebar policy if an earlier run of this script added it.
# ---------------------------------------------------------------------------
info "Setting Firefox to keep its own top bar with Cutefish window buttons"

cleanup_firefox_policy() {
    local file=$1
    backup_any "$file"
    local tmp="$stage/firefox-policies.json"
    if [[ -f $file ]]; then cp "$file" "$tmp"; else return 0; fi
    if python3 - "$tmp" <<'PY'
import json
import sys

path = sys.argv[1]
try:
    with open(path, encoding="utf-8") as f:
        data = json.load(f)
except Exception as exc:
    raise SystemExit(f"invalid JSON: {exc}")

if not isinstance(data, dict):
    raise SystemExit("policy root is not an object")
policies = data.get("policies")
if not isinstance(policies, dict):
    sys.exit(3)
prefs = policies.get("Preferences")
if not isinstance(prefs, dict):
    sys.exit(3)
changed = False
for key in ("browser.tabs.inTitlebar", "browser.tabs.drawInTitlebar"):
    if key in prefs:
        del prefs[key]
        changed = True
if not prefs:
    policies.pop("Preferences", None)
if not changed:
    sys.exit(3)
with open(path, "w", encoding="utf-8") as f:
    json.dump(data, f, indent=2)
    f.write("\n")
PY
    then
        as_root install -Dm644 "$tmp" "$file"
        info "Removed the old system-titlebar preference from $file"
    else
        status=$?
        if (( status != 3 )); then
            warn "Could not update $file (invalid JSON). The existing file is kept."
        fi
    fi
}

for policy_file in /etc/firefox/policies/policies.json /etc/librewolf/policies/policies.json; do
    cleanup_firefox_policy "$policy_file"
done

bash "$SCRIPT_DIR/apply-firefox.sh" "$backup"

# ---------------------------------------------------------------------------
# 5b. theme-injector: the universal Cutefish injector. Installs the assets
#     and applies the Cutefish icon pack, palette, accent and theme settings to
#     GTK, Qt/Kvantum, Firefox, Chromium/Electron and Flatpak apps.
# ---------------------------------------------------------------------------
if [[ -x $SCRIPT_DIR/theme-injector ]]; then
    as_root install -Dm755 "$SCRIPT_DIR/theme-injector" /usr/share/cutefish-enhancements/theme-injector
    as_root install -Dm755 "$SCRIPT_DIR/theme-injector" /usr/local/bin/theme-injector
    for f in user.js userChrome.css userContent.css; do
        [[ -f $SYSTEM_THEMES_DIR/firefox/$f ]] || continue
        as_root install -Dm644 "$SYSTEM_THEMES_DIR/firefox/$f" "/usr/share/cutefish-enhancements/firefox/$f"
    done
    if python3 "$SCRIPT_DIR/theme-injector" --home "$TARGET_HOME"; then
        info "theme-injector applied the Cutefish design and icon pack to all app configs."
    else
        warn "theme-injector failed; app configs were not fully injected."
    fi
fi

# ---------------------------------------------------------------------------
# 6. Aeri (ytm-rs): no extra titlebar strip on top. Aeri draws its own
#    interface with egui, so CSS cannot restyle its buttons. Its "own"
#    titlebar mode draws the window buttons in its own top row and asks the
#    compositor for no frame; "system", or YTM_NATIVE_TITLEBAR in the
#    environment, adds a titlebar above the app.
# ---------------------------------------------------------------------------
info "Configuring Aeri (ytm-rs) to use its own top row, with no extra titlebar"

# Aeri's data folder: $YTM_DATA_DIR, else $XDG_DATA_HOME/ytm-rs, else
# ~/.local/share/ytm-rs (src/main.rs, data_dir()).
aeri_data_dirs=(
    "$TARGET_HOME/.local/share/ytm-rs"
    "$TARGET_HOME/.local/share/aeri"
)
aeri_primary_dir="$TARGET_HOME/.local/share/ytm-rs"
if [[ -n ${XDG_DATA_HOME:-} && $XDG_DATA_HOME != "$TARGET_HOME/.local/share" ]]; then
    aeri_data_dirs+=("$XDG_DATA_HOME/ytm-rs" "$XDG_DATA_HOME/aeri")
    aeri_primary_dir="$XDG_DATA_HOME/ytm-rs"
fi
if [[ -n ${YTM_DATA_DIR:-} && -d $YTM_DATA_DIR ]]; then
    aeri_data_dirs+=("$YTM_DATA_DIR")
fi

aeri_detect=(
    "${aeri_data_dirs[@]}"
    "$TARGET_HOME/.local/lib/ytm-rs"
    "$TARGET_HOME/.local/bin/ytm-rs"
    "$TARGET_HOME/.local/bin/aeri"
    "$TARGET_HOME/.local/share/applications/ytm-rs.desktop"
    "$TARGET_HOME/.local/share/applications/aeri.desktop"
    /usr/bin/ytm-rs
    /usr/bin/aeri
    /usr/local/bin/ytm-rs
    /usr/local/bin/aeri
    /usr/lib/ytm-rs
    /usr/local/lib/ytm-rs
    /usr/share/applications/ytm-rs.desktop
    /usr/share/applications/aeri.desktop
    /usr/local/share/applications/ytm-rs.desktop
    /usr/local/share/applications/aeri.desktop
)
aeri_found=0
for candidate in "${aeri_detect[@]}"; do
    if [[ -e $candidate ]]; then
        aeri_found=1
        break
    fi
done

if (( aeri_found )); then
    # Aeri reads this choice at start from its data folder. "own" is its
    # "Aeri's" title bar option (Settings > Advanced > Title bar).
    aeri_wrote=0
    for dir in "${aeri_data_dirs[@]}"; do
        [[ -d $dir ]] || continue
        file="$dir/titlebar"
        backup_any "$file"
        printf 'own\n' > "$file"
        aeri_wrote=1
    done
    if (( ! aeri_wrote )); then
        # Installed, but Aeri has not written its data folder yet.
        file="$aeri_primary_dir/titlebar"
        backup_any "$file"
        mkdir -p "$aeri_primary_dir"
        printf 'own\n' > "$file"
    fi
    info "Aeri titlebar mode set to own (no system titlebar); restart Aeri to apply it."

    # Remove YTM_NATIVE_TITLEBAR from Aeri's launcher and autostart entries.
    # A launcher had it set to force system decorations, which brought the
    # extra titlebar back even with the "own" setting (src/ui/titlebar.rs:
    # decide() returns false whenever YTM_NATIVE_TITLEBAR is in the
    # environment). Only lines that contain the variable are rewritten.
    rewrite_aeri_desktop() {
        local file=$1 tmp status=0
        tmp=$(mktemp "$stage/aeri-desktop.XXXXXX")
        cp "$file" "$tmp"
        if python3 - "$tmp" <<'PY'
import re
import sys

path = sys.argv[1]
with open(path, encoding="utf-8", newline="") as f:
    lines = f.read().splitlines(keepends=True)

changed = False
out = []
for line in lines:
    if line.startswith("Exec=") and "YTM_NATIVE_TITLEBAR=" in line:
        raw = line[5:]
        body = raw.rstrip("\r\n")
        ending = raw[len(body):]
        new = re.sub(r"^YTM_NATIVE_TITLEBAR=\S+[ \t]+", "", body)
        new = re.sub(r"[ \t]+YTM_NATIVE_TITLEBAR=\S+", "", new)
        if new != body:
            # Drop the /usr/bin/env prefix when it only carried the removed
            # variable. Keep env for options (-S, --) and other assignments.
            match = re.match(r"^/usr/bin/env[ \t]+(\S+)(.*)$", new)
            if (match and not match.group(1).startswith("-")
                    and not re.match(r"^[A-Za-z_][A-Za-z0-9_]*=", match.group(1))):
                new = match.group(1) + match.group(2)
            line = "Exec=" + new + ending
            changed = True
    out.append(line)

if changed:
    with open(path, "w", encoding="utf-8", newline="") as f:
        f.writelines(out)
sys.exit(0 if changed else 3)
PY
        then
            if [[ $file == "$TARGET_HOME"/* ]]; then
                install -m 644 "$tmp" "$file"
            else
                as_root install -Dm644 "$tmp" "$file"
            fi
            info "Removed YTM_NATIVE_TITLEBAR from $file"
        else
            status=$?
            if (( status != 3 )); then
                warn "Could not update $file; it was not changed."
            fi
        fi
        rm -f "$tmp"
    }

    aeri_desktop_dirs=(
        "$TARGET_HOME/.local/share/applications"
        "$TARGET_HOME/.config/autostart"
        /usr/share/applications
        /usr/local/share/applications
    )
    for dir in "${aeri_desktop_dirs[@]}"; do
        [[ -d $dir ]] || continue
        for name in ytm-rs.desktop aeri.desktop; do
            file="$dir/$name"
            [[ -f $file ]] || continue
            backup_any "$file"
            rewrite_aeri_desktop "$file"
        done
    done
else
    info "Aeri (ytm-rs) is not installed; skipped its titlebar setting."
fi

# ---------------------------------------------------------------------------
# 7. Chromium, Chrome, Brave, Edge: keep their own titlebar. Remove the old
#    managed policy and restore the custom-frame pref from earlier runs so no
#    extra system titlebar appears above the browser's own top bar.
# ---------------------------------------------------------------------------
info "Restoring Chromium-based browsers to their own titlebar"

for policy_dir in \
    /etc/chromium/policies/managed \
    /etc/opt/chrome/policies/managed \
    /etc/brave/policies/managed \
    /etc/opt/edge/policies/managed; do
    policy_file="$policy_dir/60-cutefish-window-buttons.json"
    if as_root test -f "$policy_file"; then
        backup_any "$policy_file"
        as_root rm -f "$policy_file"
    fi
done

browser_running() {
    local proc
    for proc in chromium chrome google-chrome brave brave-browser msedge microsoft-edge vivaldi-bin; do
        if pgrep -u "$(id -u)" -x "$proc" >/dev/null 2>&1; then
            return 0
        fi
    done
    return 1
}

chrome_roots=(
    "$TARGET_HOME/.config/chromium"
    "$TARGET_HOME/.config/google-chrome"
    "$TARGET_HOME/.config/chromium-browser"
    "$TARGET_HOME/.config/BraveSoftware/Brave-Browser"
    "$TARGET_HOME/.config/microsoft-edge"
    "$TARGET_HOME/.config/vivaldi"
    "$TARGET_HOME/.var/app/org.chromium.Chromium/config/chromium"
    "$TARGET_HOME/.var/app/com.google.Chrome/config/google-chrome"
    "$TARGET_HOME/.var/app/com.brave.Browser/config/BraveSoftware/Brave-Browser"
    "$TARGET_HOME/.var/app/com.microsoft.Edge/config/microsoft-edge"
)

chrome_profiles=()
for root in "${chrome_roots[@]}"; do
    [[ -d $root ]] || continue
    while IFS= read -r prefs; do
        chrome_profiles+=("$prefs")
    done < <(find "$root" -mindepth 2 -maxdepth 2 -type f -name Preferences 2>/dev/null | sort)
done

if ((${#chrome_profiles[@]} > 0)); then
    if browser_running; then
        warn "A Chromium-based browser is running. Quit it and run this script again so its titlebar preference is restored."
    else
        changed=0
        for prefs in "${chrome_profiles[@]}"; do
            backup_any "$prefs"
            if python3 - "$prefs" <<'PY'
import json
import sys

path = sys.argv[1]
try:
    with open(path, encoding="utf-8") as f:
        data = json.load(f)
except Exception as exc:
    raise SystemExit(f"invalid JSON: {exc}")

if not isinstance(data, dict):
    raise SystemExit("root is not an object")
browser = data.get("browser")
if not isinstance(browser, dict):
    sys.exit(3)
if browser.get("custom_chrome_frame") is not False:
    sys.exit(3)
browser["custom_chrome_frame"] = True
with open(path, "w", encoding="utf-8") as f:
    json.dump(data, f)
PY
            then
                changed=$((changed + 1))
            else
                status=$?
                if (( status != 3 )); then
                    warn "Could not update the browser profile $prefs; it was not changed."
                fi
            fi
        done
        if (( changed > 0 )); then
            info "Restored Chromium's own titlebar in $changed browser profile(s)."
        fi
    fi
fi

printf '\n'
info "All-app window buttons applied. Backups: $backup"
info "Log out and back in (or reboot) so every app drops the old GTK_CSD and system-titlebar values from its environment. Restart Aeri after the script."
info "Firefox, Chromium, Chrome, Brave and Edge keep their own top bar; Firefox buttons are redrawn in place. Electron apps keep their own buttons. Aeri draws its own top row without an extra titlebar."
