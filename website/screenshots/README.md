# Screenshots and recordings

Every feature card on the Cuterfish website has a media carousel. This folder
holds the images and screen recordings that feed the cards and the "In motion"
gallery. Files are listed in `manifest.js`; the site never scans folders, so it
also works when `index.html` is opened straight from disk (`file://`).

## The short version

1. Put the file in the folder for its feature (see the table below).
2. Add it to that feature's list in `manifest.js`, relative to this folder.
3. Reload the page. Items show in the order of the list.

```js
"notifications": [
  { "src": "menu-bar/notification-center.png",
    "caption": "Notification centre with cached image previews" },
  { "src": "drop/notification-drag-drop.mp4",
    "caption": "Drag a screenshot from its notification banner into Drop" }
]
```

### Images

PNG, JPG or WebP. A width around 1600–2300 px looks sharp on high-DPI screens;
a 16:10 or 3:2 desktop screenshot fills the frame best. The carousel shows
media with `object-fit: contain` on a soft backdrop, so nothing is cropped.

### Screen recordings

Use `.mp4` (H.264) or `.webm`. The carousel plays the active recording muted on
loop while it is on screen, and pauses it when it rolls away. Clicking a
recording opens the full-screen viewer with controls and sound. Keep clips
short (5–20 seconds) and around 2256×1504 / 60 fps, like the ones here.

A `poster` frame is optional: it makes a recording appear before it starts
playing and keeps the card light. A poster frame can be made with `ffmpeg`:

```sh
ffmpeg -ss 4 -i drop/notification-drag-drop.mp4 -frames:v 1 \
  -vf "scale=1280:-2" -q:v 4 drop/notification-drag-drop.poster.jpg
```

## What is here

| Feature | Manifest key | Files | Short description |
| --- | --- | --- | --- |
| Glass menu bar & app menus | `menu-bar` | `menu-bar/settings-menu-bar.mp4`, `return-menu-bar.mp4`, `edit-control-center.mp4`, `control-center.png`, `notification-center.png` | Menu Bar settings, the floating bar over the desktop, Control Center editing, and popup stills. |
| Control Center & glass widgets | `control-center` | `menu-bar/control-center.png`, `edit-control-center.mp4`, `music-tile-return.mp4` | One glass panel, editing widgets, and the square music tile. |
| Overview | `overview` | `overview/swap-workspace.png`, `overview-close.mp4` | Workspace switching and the overview with its workspace strip. |
| Tiling window management | `tiling` | `tiling/tiling-showcase.mp4`, `tiling-showcase.poster.jpg` | Equal tiling in motion. |
| Dock | `dock` | — | Placeholder until new screenshots are added. |
| Launchpad & app management | `launchpad` | `launchpad/bulk-delete-showcase.mp4` | Removing several apps at once. |
| App removal helper | `app-removal-helper` | — | Placeholder until new screenshots are added. |
| Notifications | `notifications` | `drop/notification-drag-drop.mp4`, `menu-bar/notification-center.png` | Dragging a cached screenshot from its banner into Drop, and the notification centre. |
| Spotlight | `spotlight` | `spotlight/spotlight-showcase.mp4` | Spotlight search in action. |
| Cutefish glass theme | `glass-theme` | — | Placeholder until new screenshots are added. |
| Firefox Glass | `firefox-glass` | `firefox-glass/firefox-glass-preview.png` | Firefox with the Cuterfish glass look. |
| MacOS-Like cursors | `cursors` | `cursors/cursors.png`, `cursors/emojis.png` | The bundled cursor set and Apple Color Emoji. |
| Cutefish login screen (SDDM) | `login` | `login-manager/login-theme.png` | The real login screen: Liquid Glass clock, account picture and power chips. |
| Login Manager settings | `login-manager` | `login-manager/settings-login-manager.png`, `login-theme.png` | Settings → Login Manager with the 1:1 live preview, plus the real login screen. |
| File manager | `file-manager` | `file-manager/gtk-files-picker.png`, `drop/file-manager-drop.mp4` | The file picker in the Cutefish look and Send via Drop from Files. |
| Cutefish apps & desktop | `desktop-apps` | `settings/settings-users.png` | Settings → Users: account picture picker. |
| Aeri | `aeri` | `aeri/aeri-home.png`, `aeri/aeri-rail.png` | Aeri home with the expanded sidebar and in rail mode. |
| Drop | `drop` | `drop/drop-send.png`, `drop-receive-dark.png`, `drop-receive-light.png`, `drop/notification-drag-drop.mp4` | Send, Receive dark and light, and dragging a screenshot from a notification into Drop. |
| Update guard | `update-guard` | — | Placeholder until a terminal capture is added. |

`drop/drop-icon.png` is the Drop app icon, used by the repository card; it is
not part of a carousel.

## Recording gallery

`window.CUTERFISH_RECORDINGS` in `manifest.js` lists the tabs of the "In
motion" gallery on the landing page. Each entry has a `tab` label, `src`,
optional `poster` and a short `caption`. The first tab is the notification
banner drag into Drop.

## README preview

The top of the repository README shows `docs/tiling-showcase.gif`, made from
`tiling/tiling-showcase.mp4`. Run this from `website/screenshots/` to rebuild
it after the recording changes:

```sh
ffmpeg -i tiling/tiling-showcase.mp4 \
  -vf "fps=16,scale=920:-2:flags=lanczos,split[s0][s1];[s0]palettegen=max_colors=200:stats_mode=diff[p];[s1][p]paletteuse=dither=bayer:bayer_scale=3:diff_mode=rectangle" \
  -loop 0 ../../docs/tiling-showcase.gif
```

## Notes

- A missing file in the manifest is skipped (or shows a "not found" hint when
  a whole feature has no working files), so a typo never breaks the page.
- Feature cards keep the same `data-slug` as the `CUTERFISH_SCREENSHOTS` key.
- Keep captions short (one sentence); they show under the carousel and in the
  full-screen viewer.
