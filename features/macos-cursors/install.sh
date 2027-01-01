#!/usr/bin/env bash
#
# Feature: MacOS-Like cursors (Dark and Light), bundled with Cuterfish.
#
# The two cursor themes are the cursor parts of the MacOS-Like icon themes by
# Scrimas (https://github.com/Scrimas/MacOS-Like, GPL-3.0, see the COPYING and
# AUTHORS files in payload/icons). Cuterfish ships them so the cursors work
# offline and need no external installer. This feature installs them into
# /usr/share/icons and points the Cutefish desktop at the Dark theme (the
# theme paired with the current Cutefish appearance).
#
# Works on its own:  bash features/macos-cursors/install.sh

set -Eeuo pipefail
FEATURE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
CUTERFISH_ROOT=$(cd "$FEATURE_DIR/../.." && pwd -P)
# shellcheck source=../../lib/common.sh
source "$CUTERFISH_ROOT/lib/common.sh"

(( CUTERFISH_DRY_RUN )) && { info "dry run: would install MacOS-Like-Dark and MacOS-Like-Light cursors into /usr/share/icons"; exit 0; }

PAYLOAD="$FEATURE_DIR/payload/icons"
DARK=MacOS-Like-Dark
LIGHT=MacOS-Like-Light
for theme in "$DARK" "$LIGHT"; do
    [[ -d $PAYLOAD/$theme/cursors ]] || die "Missing cursor payload: $PAYLOAD/$theme/cursors"
done

# The target user: the user who ran the installer (not root when sudo was used).
TARGET_USER=${SUDO_USER:-${USER:-$(id -un)}}
if [[ -z $TARGET_USER || $TARGET_USER == root ]]; then
    TARGET_USER=${CUTERFISH_USER:-$(id -un)}
fi
TARGET_HOME=$(getent passwd "$TARGET_USER" 2>/dev/null | cut -d: -f6 || true)
[[ -n $TARGET_HOME ]] || TARGET_HOME=${HOME:-/root}

init_root

info "Installing the MacOS-Like cursor themes into /usr/share/icons"
for theme in "$DARK" "$LIGHT"; do
    src="$PAYLOAD/$theme"
    dst="/usr/share/icons/$theme"
    if [[ -d $dst ]]; then
        backup_path "$dst" "$(make_backup_dir macos-cursors)" >/dev/null
        as_root rm -rf "$dst"
    fi
    as_root install -d -m 755 "$dst"
    as_root cp -a "$src/cursors" "$src/index.theme" "$dst/"
    for extra in AUTHORS COPYING; do
        [[ -f $src/$extra ]] && as_root cp -a "$src/$extra" "$dst/"
    done
    as_root chown -R root:root "$dst"
    as_root find "$dst" -type d -exec chmod 755 {} +
    info "  $dst ($(du -sh "$dst" | cut -f1))"
done

# Cutefish reads its appearance settings from ~/.config/cutefish/services.conf.
conf="$TARGET_HOME/.config/cutefish/services.conf"
theme=$DARK
size=24
if [[ -f $conf ]]; then
    existing_theme=$(python3 - "$conf" <<'PY'
import sys, configparser
c = configparser.ConfigParser(interpolation=None, strict=False)
c.optionxform = str
try:
    c.read(sys.argv[1], encoding='utf-8')
except Exception:
    sys.exit(0)
print(c.get('Appearance', 'CursorTheme', fallback=''))
PY
)
    existing_size=$(python3 - "$conf" <<'PY'
import sys, configparser
c = configparser.ConfigParser(interpolation=None, strict=False)
c.optionxform = str
try:
    c.read(sys.argv[1], encoding='utf-8')
except Exception:
    sys.exit(0)
print(c.get('Appearance', 'CursorSize', fallback=''))
PY
)
    case $existing_theme in
        MacOS-Like-*) theme=$existing_theme ;;
    esac
    [[ -n $existing_size && $existing_size =~ ^[0-9]+$ ]] && size=$existing_size
fi
stage=$(work_temp_dir macos-cursors)
python3 - "$conf" "$stage/services.conf" "$theme" "$size" <<'PY'
import sys, configparser
src, dst, theme, size = sys.argv[1:5]
c = configparser.ConfigParser(interpolation=None, strict=False)
c.optionxform = str
try:
    c.read(src, encoding='utf-8')
except Exception:
    pass
if not c.has_section('Appearance'):
    c.add_section('Appearance')
c.set('Appearance', 'CursorTheme', theme)
c.set('Appearance', 'CursorSize', size)
with open(dst, 'w', encoding='utf-8') as f:
    c.write(f, space_around_delimiters=False)
PY
mkdir -p "$TARGET_HOME/.config/cutefish"
if [[ -f $conf ]]; then
    backup_path "$conf" "$(make_backup_dir macos-cursors)" >/dev/null
fi
install -m 644 "$stage/services.conf" "$conf"
if [[ $TARGET_USER != "$(id -un)" ]]; then
    chown "$TARGET_USER:$TARGET_USER" "$conf"
fi
rm -rf "$stage"
info "Cutefish cursor theme set to $theme (size $size) in $conf"

# GTK apps (Firefox, file pickers) follow the same setting through gsettings.
if [[ -x /usr/bin/gsettings && -n ${DBUS_SESSION_BUS_ADDRESS:-} ]]; then
    as_root su -s /bin/sh "$TARGET_USER" -c "gsettings set org.gnome.desktop.interface cursor-theme '$theme'" 2>/dev/null || true
    as_root su -s /bin/sh "$TARGET_USER" -c "gsettings set org.gnome.desktop.interface cursor-size '$size'" 2>/dev/null || true
fi

# The login screen keeps its own copy of the cursor theme; refresh it when a
# greeter is installed.
if [[ -x /usr/local/bin/cutefish-greeter-sync && -d /var/lib/cutefish-greeter ]]; then
    as_root /usr/local/bin/cutefish-greeter-sync </dev/null >/dev/null 2>&1 || true
elif [[ -x /usr/local/bin/macshell-greeter-sync && -d /var/lib/macshell-greeter ]]; then
    as_root su -s /bin/sh "$TARGET_USER" -c /usr/local/bin/macshell-greeter-sync </dev/null >/dev/null 2>&1 || true
fi

# The update guard keeps these directories across icon-theme package updates.
if [[ -x /usr/local/bin/cuterfish-guard ]]; then
    as_root /usr/local/bin/cuterfish-guard snapshot /usr/share/icons/$DARK /usr/share/icons/$LIGHT >/dev/null 2>&1 || true
fi

info "MacOS-Like cursors installed. Log out and back in, or pick the theme in Settings > Appearance."
