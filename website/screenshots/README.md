# Adding screenshots to the Cuterfish website

Every feature card on the website has a screenshot carousel. Some cards
already have real screenshots. Cards without screenshots show a clean
placeholder that tells visitors where the images will go; they never show a
broken image.

## The short version

1. Pick the feature folder for your screenshot (see the table below).
2. Copy the image file into that folder, for example:

   ```
   website/screenshots/spotlight/spotlight-home.png
   ```

3. Open `website/screenshots/manifest.js` and add the path to that feature's
   list. The path is relative to the `screenshots/` folder:

   ```js
   "spotlight": [
     "spotlight/spotlight-home.png",
     "spotlight/spotlight-files.png"
   ]
   ```

4. Reload the page. The carousel picks up the new images in the order of the
   list.

Use PNG, JPG or WebP. A width around 1600–2300 px looks sharp on high-DPI
screens; a 16:10 or 3:2 desktop screenshot fills the frame best. The carousel
shows images with `object-fit: contain` on a dark backdrop, so nothing is
cropped.

To add a caption, use the longer form:

```js
"tiling": [
  { "src": "tiling/side-by-side.png", "caption": "Two apps side by side by default" }
]
```

## Feature folders

| Feature | Folder | In the manifest as | Currently |
| --- | --- | --- | --- |
| Glass menu bar & app menus | `menu-bar/` | `menu-bar` | real screenshots |
| Control Center & glass widgets | `control-center/` | `control-center` | real screenshots |
| Overview | `overview/` | `overview` | **add screenshots** |
| Tiling window management | `tiling/` | `tiling` | **add screenshots** |
| Dock | `dock/` | `dock` | real screenshot |
| Launchpad & app management | `launchpad/` | `launchpad` | **add screenshots** |
| App removal helper | `app-removal-helper/` | `app-removal-helper` | **add screenshots** (optional: the delete sheet or the uninstall log) |
| Notifications | `notifications/` | `notifications` | **add screenshots** |
| Spotlight | `spotlight/` | `spotlight` | **add screenshots** |
| Cutefish glass theme | `glass-theme/` | `glass-theme` | **add screenshots** |
| Firefox Glass | `firefox-glass/` | `firefox-glass` | **add screenshots** |
| MacOS-Like cursors | `cursors/` | `cursors` | **add screenshots** |
| Cutefish login screen (SDDM) | `login/` | `login` | real screenshots |
| Login Manager settings | `login-manager/` | `login-manager` | real screenshot |
| File manager | `file-manager/` | `file-manager` | real screenshots |
| Cutefish apps & desktop | `settings/` | `desktop-apps` | real screenshots (Settings pages) |
| Aeri | `aeri/` | `aeri` | real screenshots |
| Drop | `drop/` | `drop` | real screenshots |
| Update guard | `update-guard/` | `update-guard` | **add screenshots** (optional: this one is invisible, a terminal output works well) |

Suggested shots for the empty folders:

- **overview**: the Overview with a few open windows and the desk strip.
- **tiling**: two apps side by side, and one with a snapped full-height column.
  A close-up of window buttons next to scaled content is useful too.
- **launchpad**: the app grid, a folder open, and the Delete confirmation /
  selection bar with Bulk Delete.
- **notifications**: a notification with an image, the notification centre with
  Clear all, and the "Deleted" notification with the trash-bin icon.
- **spotlight**: the empty search, an app/file result list, the clipboard tab
  with an image preview, and the emoji tab.
- **glass-theme**: a Cutefish app, a GTK app and a Qt app in the glass look.
- **firefox-glass**: Firefox with the glass toolbar and a page in dark and
  light.
- **cursors**: the cursor set (Dark and Light) and a cursor on a desktop.
- **update-guard**: `sudo cuterfish-guard status` output, or the guard timer.

## Notes

- Files without a matching manifest entry are ignored; the website does not
  scan folders, so it also works when opened straight from disk (`file://`).
- A missing file named in the manifest falls back to the placeholder with a
  short "not found" hint, so a typo never breaks the page.
- `drop/drop-icon.png` is the Drop app icon for use in future sections and
  READMEs; it is not part of a carousel.
