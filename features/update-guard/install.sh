#!/usr/bin/env bash
#
# Feature: update guard.
#
# Installs cuterfish-guard, the pacman hook (Arch), the apt DPkg::Post-Invoke
# hook (Debian, Ubuntu) and a systemd timer. After a system update or a
# Firefox reset the guard puts the files of the Cuterfish features back.
#
# Works on its own:  bash features/update-guard/install.sh

set -Eeuo pipefail
FEATURE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
CUTERFISH_ROOT=$(cd "$FEATURE_DIR/../.." && pwd -P)
# shellcheck source=../../lib/common.sh
source "$CUTERFISH_ROOT/lib/common.sh"

(( CUTERFISH_DRY_RUN )) && { info "dry run: would install the update guard (cuterfish-guard, hooks, timer)"; exit 0; }

WORKDIR=$CUTERFISH_WORKDIR
mkdir -p "$WORKDIR"
PKG=$(pkg_manager || true)
IS_ARCH=0
if [[ $PKG == pacman ]]; then IS_ARCH=1; fi
if [[ -r /etc/os-release ]]; then
    # shellcheck disable=SC1091
    . /etc/os-release
    case ${ID:-}${ID_LIKE:-} in *arch*) IS_ARCH=1 ;; esac
fi
command -v systemctl >/dev/null 2>&1 || die "systemctl is not installed; Cutefish needs systemd."
[[ -f $FEATURE_DIR/payload/cuterfish-guard ]] || die "Missing guard payload: $FEATURE_DIR/payload/cuterfish-guard"
init_root

install_update_guard() {
    local guard="$FEATURE_DIR/payload/cuterfish-guard"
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
            /usr/share/icons/Cutefish \
            /usr/local/bin/cutefish-study /usr/local/share/applications/cutefish-study.desktop \
            /usr/share/icons/hicolor/256x256/apps/cutefish-study.png \
            /usr/local/bin/cutefish-aeri /usr/local/share/applications/cutefish-aeri.desktop \
            /usr/share/icons/hicolor/256x256/apps/cutefish-aeri.png \
            /usr/share/icons/MacOS-Like-Dark /usr/share/icons/MacOS-Like-Light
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

install_update_guard || die "The update guard could not be installed."
info "Update guard installed: /usr/local/bin/cuterfish-guard. Check it with: sudo cuterfish-guard status"
