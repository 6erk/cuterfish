#!/usr/bin/env bash
#
# Feature: Cutefish login screen (SDDM + cutefish-sddm-theme, MacShell style).
#
# Installs SDDM and the Cutefish login theme (fork of openkylin/cutefish-sddm-theme,
# restyled after the MacShell greeter: Liquid Glass clock, glass password pill,
# bottom chips), the cutefish-greeter-sync helper that bundles the Login Manager
# settings into the theme at each login screen start, and makes SDDM the display
# manager instead of greetd/MacShell.
#
# Works on its own:  bash features/cutefish-greeter/install.sh

set -Eeuo pipefail
FEATURE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
CUTERFISH_ROOT=$(cd "$FEATURE_DIR/../.." && pwd -P)
# shellcheck source=../../lib/common.sh
source "$CUTERFISH_ROOT/lib/common.sh"

(( CUTERFISH_DRY_RUN )) && { info "dry run: would install the Cutefish login screen (SDDM + cutefish theme)"; exit 0; }

THEME_DIR="$FEATURE_DIR/payload/theme"
SYNC_SRC="$FEATURE_DIR/payload/cutefish-greeter-sync"
PREVIEW_SRC="$FEATURE_DIR/payload/cutefish-greeter-preview"
STATE_ROOT=/var/lib/cutefish-greeter
THEME_DEST=/usr/share/sddm/themes/cutefish
CONF_DEST=/etc/sddm.conf.d/99-cutefish.conf
DROPIN_DEST=/etc/systemd/system/sddm.service.d/10-cutefish-cursor.conf
WORKDIR=$CUTERFISH_WORKDIR
PKG=$(pkg_manager || true)
INSTALL_DEPS=1
(( CUTERFISH_SKIP_DEPS )) && INSTALL_DEPS=0

[[ -f $THEME_DIR/Main.qml ]] || die "Missing theme payload: $THEME_DIR"
[[ -f $SYNC_SRC ]] || die "Missing sync helper: $SYNC_SRC"
[[ -f $PREVIEW_SRC ]] || die "Missing preview helper: $PREVIEW_SRC"
mkdir -p "$WORKDIR"
chmod +x "$SYNC_SRC" "$PREVIEW_SRC" 2>/dev/null || true
init_root

install_preview_deps() {
    (( INSTALL_DEPS )) || return 0
    local missing=()
    command -v sway >/dev/null 2>&1 || missing+=(sway)
    command -v grim >/dev/null 2>&1 || missing+=(grim)
    command -v xrdb >/dev/null 2>&1 || missing+=(xrdb)
    (( ${#missing[@]} == 0 )) && return 0
    info "Installing the login screen preview and cursor helpers (${missing[*]})"
    local pkgs=("${missing[@]}")
    local i
    for i in "${!pkgs[@]}"; do
        [[ ${pkgs[i]} == xrdb ]] || continue
        case $PKG in
            pacman) pkgs[i]=xorg-xrdb ;;
            apt-get) pkgs[i]=x11-xserver-utils ;;
            dnf) pkgs[i]=xorg-x11-server-utils ;;
        esac
    done
    case $PKG in
        pacman|apt-get|dnf|zypper) pkg_install_missing "${pkgs[@]}" || \
            warn "Install sway, grim and xrdb for the live preview and the system cursor on the login screen." ;;
        *) warn "Install sway, grim and xrdb for the live preview and the system cursor on the login screen." ;;
    esac
}

install_theme_deps() {
    (( INSTALL_DEPS )) || return 0
    info "Installing the Qt Quick Effects module for the login screen theme"
    case $PKG in
        pacman) pkg_install_missing qt6-declarative || \
            warn "Install qt6-declarative: the Cutefish login theme needs QtQuick.Effects." ;;
        apt-get) pkg_install_missing qml6-module-qtquick-effects || \
            warn "Install qml6-module-qtquick-effects: the Cutefish login theme needs QtQuick.Effects." ;;
        dnf) pkg_install_missing qt6-qtdeclarative || \
            warn "Install qt6-qtdeclarative: the Cutefish login theme needs QtQuick.Effects." ;;
        zypper) pkg_install_missing qt6-declarative-imports || \
            warn "Install qt6-declarative-imports: the Cutefish login theme needs QtQuick.Effects." ;;
        *) warn "Install the Qt 6 QtQuick.Effects QML module: the Cutefish login theme needs it." ;;
    esac
    return 0
}

install_sddm() {
    command -v sddm-greeter-qt6 >/dev/null 2>&1 && command -v sddm >/dev/null 2>&1 && return 0
    if (( ! INSTALL_DEPS )); then
        warn "SDDM is not installed and dependencies are skipped (--skip-deps)."
        return 1
    fi
    info "Installing the login screen packages (sddm)"
    case $PKG in
        pacman) pkg_install sddm xorg-server xorg-xauth || return 1 ;;
        apt-get) pkg_install sddm xserver-xorg xauth || return 1 ;;
        dnf) pkg_install sddm xorg-x11-server-Xorg xorg-x11-xauth || return 1 ;;
        zypper) pkg_install sddm xorg-x11-server xauth || return 1 ;;
        *) warn "No supported package manager found; install sddm and Xorg by hand."; return 1 ;;
    esac
    command -v sddm-greeter-qt6 >/dev/null 2>&1
}

install_theme() {
    info "Installing the Cutefish login screen (SDDM theme)"
    as_root install -Dm755 "$SYNC_SRC" /usr/local/bin/cutefish-greeter-sync
    as_root install -Dm755 "$PREVIEW_SRC" /usr/local/bin/cutefish-greeter-preview

    local stage
    stage=$(work_temp_dir greeter)
    cp -a "$THEME_DIR/." "$stage/"
    as_root rm -rf "$THEME_DEST"
    as_root install -d -m 755 "$THEME_DEST"
    as_root cp -a "$stage/." "$THEME_DEST/"
    rm -rf "$stage"
    as_root chown -R root:root "$THEME_DEST"
    as_root find "$THEME_DEST" -type d -exec chmod 755 {} +
    as_root find "$THEME_DEST" -type f -exec chmod 644 {} +

    # Settings root: the Login Manager page (running as the user) saves the
    # profile, picture and wallpaper of the account here.
    as_root install -d -m 1777 "$STATE_ROOT" "$STATE_ROOT/users" "$STATE_ROOT/state"

    # Carry over the profiles and last choices of the old MacShell login screen.
    if [[ -d /var/lib/macshell-greeter/users ]]; then
        local d u
        for d in /var/lib/macshell-greeter/users/*/; do
            [[ -d $d ]] || continue
            u=$(basename "$d")
            [[ -e $STATE_ROOT/users/$u ]] && continue
            as_root cp -a "$d" "$STATE_ROOT/users/$u"
            if [[ -f $STATE_ROOT/users/$u/profile.json ]]; then
                as_root sed -i 's#/var/lib/macshell-greeter#/var/lib/cutefish-greeter#g' "$STATE_ROOT/users/$u/profile.json"
            fi
        done
    fi
    local f
    for f in last-user last-session; do
        if [[ -f /var/lib/macshell-greeter/state/$f && ! -f $STATE_ROOT/state/$f ]]; then
            as_root cp -a "/var/lib/macshell-greeter/state/$f" "$STATE_ROOT/state/$f"
        fi
    done
    as_root find "$STATE_ROOT/users" -name 'profile.json' -exec chmod 644 {} + 2>/dev/null || true

    # SDDM runs Xsetup as root before the X11 greeter starts: bundle the login
    # screen settings into the theme and set the system cursor on this display.
    if ! as_root grep -q 'cutefish-greeter-sync --xsetup' /usr/share/sddm/scripts/Xsetup 2>/dev/null; then
        if as_root grep -q cutefish-greeter-sync /usr/share/sddm/scripts/Xsetup 2>/dev/null; then
            as_root sed -i 's#^[[:space:]]*/usr/local/bin/cutefish-greeter-sync.*#    /usr/local/bin/cutefish-greeter-sync --xsetup || true#' \
                /usr/share/sddm/scripts/Xsetup
        else
            cat > "$WORKDIR/cutefish-xsetup.snippet" <<'EOF'

# Cutefish login screen: bundle the login screen settings for the theme
if [ -x /usr/local/bin/cutefish-greeter-sync ]; then
    /usr/local/bin/cutefish-greeter-sync --xsetup || true
fi
EOF
            as_root tee -a /usr/share/sddm/scripts/Xsetup < "$WORKDIR/cutefish-xsetup.snippet" >/dev/null
            as_root chmod 755 /usr/share/sddm/scripts/Xsetup
        fi
    fi

    # SDDM's X11 greeter runs `sddm-greeter`. Debian 13 ships only the Qt6
    # greeter as `sddm-greeter-qt6`, and on some distros `sddm-greeter` is a
    # Qt5 build whose optional Qt5 libraries are not installed. Point
    # `sddm-greeter` at the Qt6 greeter when it is missing or cannot load its
    # libraries; a working `sddm-greeter` stays untouched.
    if [[ -x /usr/bin/sddm-greeter-qt6 ]]; then
        local link_greeter=0
        if [[ ! -e /usr/bin/sddm-greeter && ! -L /usr/bin/sddm-greeter ]]; then
            link_greeter=1
        elif [[ -e /usr/bin/sddm-greeter ]] \
            && ldd /usr/bin/sddm-greeter 2>/dev/null | grep -q 'not found'; then
            link_greeter=1
        fi
        if (( link_greeter )); then
            if [[ -f /usr/bin/sddm-greeter && ! -L /usr/bin/sddm-greeter ]]; then
                as_root install -d -m 755 /usr/local/share/cutefish-greeter
                if [[ ! -e /usr/local/share/cutefish-greeter/sddm-greeter.qt5 ]]; then
                    as_root cp -p /usr/bin/sddm-greeter /usr/local/share/cutefish-greeter/sddm-greeter.qt5
                fi
            fi
            as_root ln -sfn /usr/bin/sddm-greeter-qt6 /usr/bin/sddm-greeter
        fi
    fi

    as_root install -d -m 755 /etc/sddm.conf.d
    as_root tee "$CONF_DEST" >/dev/null <<'EOF'
[General]
DisplayServer=x11

[Theme]
Current=cutefish
EOF
    as_root chmod 644 "$CONF_DEST"

    # SDDM reads the system cursor from its [Theme] section each time it starts;
    # a pre-start hook keeps those two keys in step with the appearance settings.
    as_root /usr/local/bin/cutefish-greeter-sync --sddm-config "$CONF_DEST" >/dev/null 2>&1 || true
    as_root install -d -m 755 "$(dirname "$DROPIN_DEST")"
    as_root tee "$DROPIN_DEST" >/dev/null <<'EOF'
[Service]
ExecStartPre=/usr/local/bin/cutefish-greeter-sync --sddm-config
EOF
    as_root chmod 644 "$DROPIN_DEST"
    as_root systemctl daemon-reload >/dev/null 2>&1 || true

    # Drop the older Cuterfish SDDM test themes/configs.
    as_root rm -f /etc/sddm.conf.d/99-cutefish-apple.conf
    as_root rm -rf /usr/share/sddm/themes/cutefish-apple /usr/share/sddm/themes/cutefish-liquid-glass

    as_root env CUTEFISH_GREETER_OUT="$THEME_DEST/config.js" /usr/local/bin/cutefish-greeter-sync || \
        warn "Could not generate the login screen settings bundle yet; it is made when the greeter starts."

    # SDDM takes the display-manager link over from greetd (or any other DM).
    as_root systemctl disable greetd.service >/dev/null 2>&1 || true
    as_root systemctl enable --force sddm.service >/dev/null 2>&1 || \
        warn "Could not enable sddm.service; enable it yourself: sudo systemctl enable --force sddm"
    info "Cutefish login screen installed (SDDM -> cutefish)."
}

install_preview_deps || true
install_theme_deps || true
if install_sddm && install_theme; then
    # The SDDM login screen is the login screen now; the old marker that kept
    # Cutefish's own greeter in the compositor is no longer needed.
    as_root rm -f /etc/cutefish/keep-cutefish-greeter
    # Remove the old MacShell greeter pieces: its sync autostart would run at
    # every login and start a helper that no longer has a login screen.
    as_root rm -rf /etc/xdg/autostart/macshell-greeter-sync.desktop \
        /usr/local/bin/macshell-greeter /usr/local/bin/macshell-greeter-sync \
        /usr/local/bin/macshell-greeter-apply /usr/local/share/macshell-greeter
    as_root rm -f /etc/greetd/config.toml
    if [[ -x /usr/local/bin/cuterfish-guard ]]; then
        as_root /usr/local/bin/cuterfish-guard forget /etc/cutefish/keep-cutefish-greeter >/dev/null 2>&1 || true
        as_root /usr/local/bin/cuterfish-guard snapshot "$THEME_DEST" /usr/local/bin/cutefish-greeter-sync \
            /usr/local/bin/cutefish-greeter-preview /usr/share/sddm/scripts/Xsetup "$CONF_DEST" \
            "$DROPIN_DEST" /usr/bin/sddm-greeter >/dev/null 2>&1 || true
        # config.js is regenerated at every login screen start: keep it out of the guard.
        as_root /usr/local/bin/cuterfish-guard forget "$THEME_DEST/config.js" >/dev/null 2>&1 || true
        as_root /usr/local/bin/cuterfish-guard forget /etc/sddm.conf.d/99-cutefish-apple.conf \
            /usr/share/sddm/themes/cutefish-apple /usr/share/sddm/themes/cutefish-liquid-glass \
            /usr/local/share/macshell-greeter /usr/local/bin/macshell-greeter \
            /usr/local/bin/macshell-greeter-sync /etc/xdg/autostart/macshell-greeter-sync.desktop \
            /etc/greetd/config.toml \
            >/dev/null 2>&1 || true
    fi
    info "Cutefish login screen is ready. Reboot to see it instead of the MacShell greeter."
else
    die "The Cutefish login screen could not be installed (SDDM is needed)."
fi
