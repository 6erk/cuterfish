#!/usr/bin/env bash
#
# Feature: Apple emojis. Installs Apple Color Emoji from the samuelngs/apple-emoji-ttf
# release (AppleColorEmoji-Linux.ttf) into /usr/share/fonts/truetype/apple-emoji,
# adds a fontconfig rule so emoji render with the Apple font in every app, and
# refreshes the font cache.
#
# Source lookup, in order:
#   1. $CUTEFISH_APPLE_EMOJI_FONT (a local AppleColorEmoji-Linux.ttf)
#   2. $CUTERFISH_WORKDIR/AppleColorEmoji-Linux.ttf (cached download)
#   3. the pinned release asset on GitHub
#
# Works on its own:  bash features/apple-emojis-ttf/install.sh

set -Eeuo pipefail
FEATURE_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
CUTERFISH_ROOT=$(cd "$FEATURE_DIR/../.." && pwd -P)
# shellcheck source=../../lib/common.sh
source "$CUTERFISH_ROOT/lib/common.sh"

(( CUTERFISH_DRY_RUN )) && { info "dry run: would install the Apple Color Emoji font and fontconfig rule"; exit 0; }

EMOJI_TAG=${CUTEFISH_APPLE_EMOJI_TAG:-macos-26-20260722-484daf4e}
EMOJI_URL=${CUTEFISH_APPLE_EMOJI_URL:-https://github.com/samuelngs/apple-emoji-ttf/releases/download/$EMOJI_TAG/AppleColorEmoji-Linux.ttf}
EMOJI_SHA256=${CUTEFISH_APPLE_EMOJI_SHA256:-e37c7af6265ac4a0af6d57bc65e86109a776d9966e8343334557f63da482516f}
FONT_DEST=/usr/share/fonts/truetype/apple-emoji/AppleColorEmoji.ttf
CONF_DEST=/etc/fonts/conf.d/65-apple-color-emoji.conf
OLD_CONF=/etc/fonts/conf.d/60-apple-color-emoji.conf

font=${CUTEFISH_APPLE_EMOJI_FONT:-}
if [[ -z $font && -f $CUTERFISH_WORKDIR/AppleColorEmoji-Linux.ttf ]]; then
    font="$CUTERFISH_WORKDIR/AppleColorEmoji-Linux.ttf"
fi
if [[ -z $font ]]; then
    command -v curl >/dev/null 2>&1 || die "curl is needed to download Apple Color Emoji."
    mkdir -p "$CUTERFISH_WORKDIR"
    font="$CUTERFISH_WORKDIR/AppleColorEmoji-Linux.ttf"
    if [[ ! -f $font ]]; then
        info "Downloading Apple Color Emoji ($EMOJI_TAG, about 111 MiB)"
        retry curl -fL --retry 3 --retry-delay 3 --connect-timeout 20 -o "$font.part" "$EMOJI_URL" || \
            die "Could not download $EMOJI_URL"
        mv -f "$font.part" "$font"
    fi
fi
[[ -f $font ]] || die "Apple Color Emoji font not found: $font"
if command -v sha256sum >/dev/null 2>&1 && [[ ${CUTEFISH_APPLE_EMOJI_FONT:-} == "" ]]; then
    actual=$(sha256sum "$font" | cut -d' ' -f1)
    [[ $actual == "$EMOJI_SHA256" ]] || die "Apple Color Emoji checksum mismatch: $actual"
fi

init_root
backup_dir=$(make_backup_dir apple-emojis-ttf)
backup_path "$FONT_DEST" "$backup_dir"
backup_path "$CONF_DEST" "$backup_dir"
backup_path "$OLD_CONF" "$backup_dir"
as_root install -d /usr/share/fonts/truetype/apple-emoji /etc/fonts/conf.d
tmp_font=$(mktemp)
cp "$font" "$tmp_font"
as_root install -Dm644 "$tmp_font" "$FONT_DEST"
rm -f "$tmp_font"

tmp_conf=$(mktemp)
cat > "$tmp_conf" <<'EOF'
<?xml version="1.0"?>
<!DOCTYPE fontconfig SYSTEM "fonts.dtd">
<fontconfig>
  <!-- Installed by Cuterfish (apple-emojis-ttf): use Apple Color Emoji for emoji only. -->
  <alias>
    <family>emoji</family>
    <prefer><family>Apple Color Emoji</family></prefer>
  </alias>
  <!-- Strong fallback only: the text font keeps letters and spaces. -->
  <alias binding="strong">
    <family>serif</family>
    <accept><family>Apple Color Emoji</family></accept>
  </alias>
  <alias binding="strong">
    <family>sans-serif</family>
    <accept><family>Apple Color Emoji</family></accept>
  </alias>
  <alias binding="strong">
    <family>monospace</family>
    <accept><family>Apple Color Emoji</family></accept>
  </alias>
  <match target="pattern">
    <test qual="any" name="family"><string>Noto Color Emoji</string></test>
    <edit name="family" mode="assign" binding="same"><string>Apple Color Emoji</string></edit>
  </match>
</fontconfig>
EOF
as_root install -Dm644 "$tmp_conf" "$CONF_DEST"
as_root rm -f "$OLD_CONF"
rm -f "$tmp_conf"

if command -v fc-cache >/dev/null 2>&1; then
    as_root fc-cache -f >/dev/null 2>&1 || true
fi
if [[ -x /usr/local/bin/cuterfish-guard ]]; then
    as_root /usr/local/bin/cuterfish-guard snapshot "$FONT_DEST" "$CONF_DEST" >/dev/null 2>&1 || true
    as_root /usr/local/bin/cuterfish-guard forget "$OLD_CONF" >/dev/null 2>&1 || true
fi
info "Apple Color Emoji installed: $FONT_DEST (fontconfig rule: $CONF_DEST). New apps use it at once."
