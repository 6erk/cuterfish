# Cuterfish website

A static, dependency-free showcase for Cuterfish. No build step, no external
fonts, scripts or CDNs: open it from any static host, from a local server or
straight from disk.

## Preview locally

```sh
cd website
python3 -m http.server 8080
# open http://localhost:8080
```

`index.html` also works when opened directly with `file://` because the
screenshot list is a plain script (`screenshots/manifest.js`), not a `fetch`.

## Files

| Path | Purpose |
| --- | --- |
| `index.html` | All content: hero, 20 feature cards, "How Cuterfish improves quality of life", install steps, repository links, footer |
| `css/style.css` | Dark Cutefish glass look with one blue accent; responsive down to phones; reduced-motion support |
| `js/main.js` | Screenshot carousels (arrows, dots, swipe, keyboard), image lightbox, copy buttons, mobile navigation, placeholder fallback |
| `assets/logo.svg` | Cuterfish mark, also used as the favicon |
| `screenshots/manifest.js` | **Edit this to add screenshots.** Maps each feature slug to a list of image paths |
| `screenshots/README.md` | How to add screenshots, with the full feature-folder table and shot suggestions |
| `screenshots/<slug>/` | The screenshots themselves (PNG, JPG or WebP) |

## Adding screenshots

See [screenshots/README.md](screenshots/README.md). In short: drop the image
into `screenshots/<slug>/`, add its path to that feature's list in
`screenshots/manifest.js`, reload. Empty lists show a clean placeholder that
tells visitors where the screenshots will go; a missing file falls back to the
placeholder too, so there are never broken images.

## Editing feature text

Each feature is one `<article class="feature-card" data-slug="...">` block in
`index.html`; the `data-slug` must match a key in `screenshots/manifest.js`.
The quality-of-life items are `.qol-item` blocks in the
`#quality-of-life` section, and the small line icons come from the inline SVG
sprite at the top of `index.html`.

## Publishing

Upload the `website/` folder to any static host (GitHub Pages, Netlify,
Cloudflare Pages, nginx). No server-side code or configuration is needed.
