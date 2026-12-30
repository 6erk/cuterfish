# Cuterfish website

A static, dependency-free showcase for Cuterfish. No build step, no external
fonts, scripts or CDNs: open it from any static host, from a local server or
straight from disk.

The design language takes cues from [cutefish.org](https://cutefish.org/) —
serif display headings, soft grey media stages, thin separators, pill buttons
and an adaptive light/dark scheme — but the site is about the features
Cuterfish adds to Cutefish 1.0.

## Preview locally

```sh
cd website
python3 -m http.server 8080
# open http://localhost:8080
```

`index.html` also works when opened directly with `file://` because the media
list is a plain script (`screenshots/manifest.js`), not a `fetch`.

## Files

| Path | Purpose |
| --- | --- |
| `index.html` | All content: hero, "In motion" recording gallery, 20 feature cards, "How Cuterfish improves quality of life", install steps, repository links, footer |
| `css/style.css` | Light-first Cutefish-inspired look with one blue accent and an automatic dark scheme; responsive down to phones; reduced-motion support |
| `js/main.js` | Screenshot/video carousels (arrows, dots, swipe, keyboard), captions, in-view video playback, full-screen lightbox with video controls, recording gallery, copy buttons, mobile navigation, placeholder fallback |
| `assets/logo.svg` | Cuterfish fish mark (the new app icon), also the favicon |
| `assets/favicon-32.png`, `assets/apple-touch-icon.png` | Raster favicons from the same icon |
| `screenshots/manifest.js` | **Edit this to add media.** Maps each feature slug to images/recordings with captions, and lists the "In motion" gallery tabs |
| `screenshots/README.md` | How to add screenshots and recordings, the feature table and poster instructions |
| `screenshots/<slug>/` | The screenshots, recordings and poster frames themselves |

## Media: images and recordings

Each carousel item is either a string path or an object:

```js
"notifications": [
  { "src": "menu-bar/notification-center.png",
    "caption": "Notification centre with cached image previews" },
  { "src": "drop/notification-drag-drop.mp4",
    "poster": "drop/notification-drag-drop.poster.jpg",
    "caption": "Drag a screenshot from its notification banner into Drop" }
]
```

`.mp4` and `.webm` files play muted on loop in the active carousel slide while
the card is on screen, show a "Recording" badge, and open in the full-screen
viewer with controls and sound. Captions show under each carousel and in the
viewer. Empty lists show a clean placeholder; a missing file is skipped, so
there are never broken images.

The notification banner drag recording (`screenshots/drop/notification-drag-drop.mp4`)
appears in the Notifications card, the Drop card, and as the first tab of the
"In motion" gallery. The Files → Drop recording appears in the File manager
card and in the gallery.

## Editing text and removing tiles (no code needed)

1. Open the site with `?edit` (for example `index.html?edit`) or press
   **Ctrl+Shift+E**. A button called **✎ Edit site** also sits in the bottom
   right corner.
2. The editor panel lists every feature card, quality-of-life tile, repository
   link, page section and gallery recording. Change the text in the boxes.
   Clear **Show** to remove that tile or section from the page.
3. Changes show on the page at once and stay in this browser.
4. Click **Download edits.js** and put the file in `website/edits.js`
   (replace the existing one). The site loads `edits.js`, so the changes apply
   for every visitor and every browser. `edits.js` holds only the changes; the
   original text stays in `index.html`.
5. **Reset browser edits** removes the changes made in this browser. To undo a
   change for everyone, edit or download a new `edits.js` and replace the file.

`edits.js` is a small text file and can also be edited by hand; the comments
at its top explain the format.

### Edit the HTML directly instead

You can also change text in `index.html` with any text editor. Each feature is
one `<article class="feature-card">` block; delete the whole block to remove
the tile. For many changes at once, `tools/edit-text.py` does the same, but the
editor above does not need a script.

## Editing feature text

Each feature is one `<article class="feature-card" data-slug="...">` block in
`index.html`; the `data-slug` must match a key in `screenshots/manifest.js`.
The quality-of-life items are `.qol-item` blocks in the
`#quality-of-life` section, and the small line icons come from the inline SVG
sprite at the top of `index.html`.

## Install section

The install copy describes the pre-built Debian 13 packages (the installer
downloads and installs `.deb` packages with `apt` instead of building from
source) and the from-source path for other distributions.

## Publishing

Upload the `website/` folder to any static host (GitHub Pages, Netlify,
Cloudflare Pages, nginx). No server-side code or configuration is needed.
