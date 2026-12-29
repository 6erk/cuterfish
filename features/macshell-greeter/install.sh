#!/usr/bin/env bash
#
# Feature: MacShell login and lock screen (greetd + sway + quickshell).
#
# Installs the greeter (macshell-greeter), its sync helper, the QML/shader/font
# payload under /usr/local/share/macshell-greeter, the autostart entry, the
# greeter user and /etc/greetd/config.toml, and makes greetd the display
# manager. Installs greetd, sway and quickshell when they are missing.
#
# Works on its own:  bash features/macshell-greeter/install.sh

set -Eeuo pipefail
FEATURE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
CUTERFISH_ROOT=$(cd "$FEATURE_DIR/../.." && pwd -P)
# shellcheck source=../../lib/common.sh
source "$CUTERFISH_ROOT/lib/common.sh"

(( CUTERFISH_DRY_RUN )) && { info "dry run: would install the MacShell login screen (greetd + sway + quickshell)"; exit 0; }

GREETER_DIR="$FEATURE_DIR/payload/greeter"
WORKDIR=$CUTERFISH_WORKDIR
INSTALL_DEPS=1
(( CUTERFISH_SKIP_DEPS )) && INSTALL_DEPS=0
PKG=$(pkg_manager || true)
[[ -f $GREETER_DIR/macshell-greeter ]] || die "Missing greeter payload: $GREETER_DIR"
mkdir -p "$WORKDIR"
ensure_payload_exec "$GREETER_DIR"
init_root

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

if install_greeter; then
    # The MacShell login screen is the login and lock screen now, not only the
    # lock handover: drop the mark that keeps Cutefish's own greeter.
    as_root rm -f /etc/cutefish/keep-cutefish-greeter
    if [[ -x /usr/local/bin/cuterfish-guard ]]; then
        as_root /usr/local/bin/cuterfish-guard forget /etc/cutefish/keep-cutefish-greeter >/dev/null 2>&1 || true
    fi
    info "MacShell login screen is now the login and lock screen. Reboot to see it."
else
    die "The MacShell login screen could not be installed (greetd, sway and quickshell are needed)."
fi
