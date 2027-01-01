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

## Editing feature text

Each feature is one `<article class="feature-card" data-slug="...">` block in
`index.html`; the `data-slug` must match a key in `screenshots/manifest.js`.
The quality-of-life items are `.qol-item` blocks in the
`#quality-of-life` section, and the small line icons come from the inline SVG
sprite at the top of `index.html`.

## Install section

The install copy describes the standalone one-script install (fetched with
`curl`, no clone): the plain command opens the walkthrough, which first asks
`Are you running the regular CutefishOS based on Debian? (Y/n)` (`Y` installs
pre-built `.deb` packages with `apt`; `n` builds from source). It then lists
the features with nothing picked at first, lets you pick features (`d` picks
the defaults), asks whether to add the desktop when `drop` is picked alone and
the desktop is not installed yet, lists the picks again and asks to confirm. The first run saves
the installer in `~/.local/share/cuterfish` and links the short command
`cuterfish` in `~/.local/bin`; `cuterfish --help` lists every feature flag with
a short note on what it bundles. The installer downloads only the files of the
picked features and uses the pre-built or from-source path according to the
answer. The workflow copies `install.sh` to `website/install.sh`, so the site
also serves the installer at `/install.sh`.

## Publishing

Upload the `website/` folder to any static host (GitHub Pages, Netlify,
Cloudflare Pages, nginx). Copy `install.sh` into `website/` first (the Pages
workflow does this), so `/install.sh` serves the installer. No server-side code
or configuration is needed.
