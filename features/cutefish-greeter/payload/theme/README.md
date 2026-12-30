# Cutefish SDDM Theme

The Cutefish login screen for SDDM, restyled 1:1 after the MacShell greeter
(originally a fork of [openkylin/cutefish-sddm-theme](https://github.com/openkylin/cutefish-sddm-theme)).

![screenshot](screenshot.png)

## What it shows

- the selected user's wallpaper, with a gentle settle-in zoom and a top/bottom vignette;
- the big Liquid Glass clock (or solid vibrancy clock) with the date above it, using the same
  `liquidglass.frag` / `glasstext.frag` shaders as MacShell, rendered inside the QML scene over a
  pre-blurred copy of the wallpaper — the glass really refracts the wallpaper through it, and no
  compositor is needed behind SDDM;
- the account picture (or the name's first letter in a glossy circle), the account name and the
  glass password pill with placeholder, animated dots, Caps Lock symbol, arrow/spinner,
  error message and shake on a wrong password;
- chips along the bottom edge: session and keyboard layout on the left, user switcher in the
  middle, Sleep / Restart / Shut Down on the right;
- Wi-Fi / wired network and battery status in the top-right corner;
- translations for English, Russian, German and Spanish.

## Settings (Cutefish Settings → Login Manager)

The Login Manager page in Cutefish Settings stores its profile in
`/var/lib/cutefish-greeter/users/<user>/profile.json` (account name and picture, wallpaper,
24-hour clock, language, clock font/weight/style/glass amount/tint/date). `cutefish-greeter-sync`
reads those profiles (plus the last user/session and the network and battery state) and writes
the theme's `config.js`; `/usr/share/sddm/scripts/Xsetup` runs it as root each time the login
screen starts. The account picture and the user's wallpaper are copied into the same folder so the
greeter can read them.

## Install

Dependencies (Arch): `sddm qt6-declarative qt6-shadertools` (the `qsb` shaders are shipped
prebuilt; `xorg-server` is needed for SDDM's X11 greeter).

```sh
sudo cp -a . /usr/share/sddm/themes/cutefish
sudo install -Dm755 cutefish-greeter-sync /usr/local/bin/cutefish-greeter-sync
sudo install -d -m 1777 /var/lib/cutefish-greeter /var/lib/cutefish-greeter/users /var/lib/cutefish-greeter/state
# bundle the settings when the greeter starts
echo '[ -x /usr/local/bin/cutefish-greeter-sync ] && /usr/local/bin/cutefish-greeter-sync' | sudo tee -a /usr/share/sddm/scripts/Xsetup
sudo mkdir -p /etc/sddm.conf.d
printf '[General]\nDisplayServer=x11\n\n[Theme]\nCurrent=cutefish\n' | sudo tee /etc/sddm.conf.d/99-cutefish.conf
sudo systemctl disable greetd.service
sudo systemctl enable sddm.service
```

Build/install with CMake instead:

```sh
cmake -B build && sudo cmake --install build
```

## Files

- `Main.qml` — the login screen; `Glass.qml`, `MorphText.qml`, `ContourGlow.qml`,
  `RectangularShadow.qml` — Liquid Glass helpers.
- `*.frag` / `*.frag.qsb` — glass shaders shared with MacShell (see `NOTICE`).
- `fonts/` — Open Runde Regular/Semibold.
- `I18n.js` — translations; `config.js` — generated settings bundle.
- `cutefish-greeter-sync` — builds `config.js` from `/var/lib/cutefish-greeter`.
- `faces/.face.icon`, `debian/`, `LICENSE` — kept from the upstream repo.

## Credits

- Upstream: openkylin/cutefish-sddm-theme (GPL-3.0).
- Glass shaders and the MacShell lock screen look: MacShell (MIT, © 2026 Rickky).
- Open Runde font: SIL Open Font License 1.1.
