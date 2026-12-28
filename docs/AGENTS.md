# Cuterfish website — instructions for the next AI agent

Read this file and `design-system/cuterfish/MASTER.md` before you change the site.

## 0. Content rule: only what Cuterfish adds

**Show only what Cuterfish adds to Cutefish 1.0.** Cuterfish is an extension, not a replacement desktop. Every heading, card, demo note, screenshot caption and stat must describe a Cuterfish addition. Stock Cutefish 1.0 features must never be sold as Cuterfish features.

The ten Cuterfish additions, in site order:

1. **Glass theme** — continuous corners, glass capsule header buttons, monochrome circular window buttons (`ColoredWindowControls=false`) in Cutefish apps, the compositor, GTK 3/4, libadwaita, Qt/KDE (Kvantum `CutefishGlass`), Firefox and X11 apps under XWayland; light and dark mode also set the GTK theme; Liquid Glass SDDM theme when SDDM is the display manager.
2. **Live glass menu bar** — Settings › Menu Bar rewrite (profile picture, items, Size, Magnification, Glass effect, Floating/Docked, Show menu bar background, Glass background); Glass background off gives the stock Cutefish bar; Tiling and Screenshot items; hold-and-drag reorder (`MenuBar/Order`).
3. **Tiling and window management** — Command+Ctrl+← / → snap; Tiling mode (two windows share the top half, newest spans the lower half); utilities stay floating; the dock yields space while a window is maximized.
4. **Control Center tile editor** — Edit Controls: grip click switches card ↔ 56×56 symbol tile, grip drag resizes, − removes, body drag reorders, Done saves (`ControlCenter/Order`, `ControlCenter/Sizes`); free tile layout sizes.
5. **Notification center** — glass panel from the clock with month calendar and notification list; Do Not Disturb; banners in the top-right corner; trash button clears all.
6. **Launchpad app management** — right-click menu (New Window, New Private Window, Open Containing Folder, Pin to Dock, Run as Administrator, Move App to…, Delete App); info card; Delete Multiple (bulk delete); removal helper `cutefish-uninstall-app` with a narrow `sudoers` rule; both Super keys open Launchpad.
7. **Firefox Glass** — Safari-style layout, capsule tabs, equal-width tabs, one glass URL pill, + and tab overview at the end of the strip, clean expanding URL bar, reload steps aside, system accent colour, Cutefish glass window buttons; every Firefox profile, Thunderbird skipped.
8. **MacShell login screen** — greetd → sway → quickshell greeter with glass clock and blurred wallpaper; replaces the Cutefish lock screen through logind (open apps close; built-in lock is the fallback; wake from suspend not covered); locale date; single-letter avatar when no picture; tap-to-click follows the Touchpad page; Settings › General › Login Manager page; `macshell-greeter-sync`.
9. **Translations for the new text** — all new Cuterfish UI strings use the Cutefish gettext catalogs, including the MacShell greeter labels and date. (Do not say "23 languages" as a feature or "the whole desktop is translated by Cuterfish": 23 languages are stock Cutefish.)
10. **Installer and system plumbing** — `install.sh` for pacman/apt/dnf/zypper; overlays `overlay/`, `greeter/`, `system/`, `po/`; faster parallel dependency-level build; theme scripts `system/`; 15 flags; `cuterfish-guard` update guard; greeter packages.

**Not Cuterfish additions — never show these as features:**

- **Appearance page** (Light / Dark / Automatic, accent colour dots) and **Dock & Desktop page** (position, display mode, Floating/Docked, size, magnification, glass effect, minimise effect, minimised-windows area, hot corners) are stock Cutefish 1.0 pages.
- **"Every Cutefish language" / the 23 languages count** — stock Cutefish ships 23 languages. Cuterfish only translates its new strings and the greeter.
- **Skia / PDFium** — stock Cutefish 1.0 build dependencies, not an addition. They may appear only inside the installer "faster build" note.
- **Launchpad basics** (pages, search, page dots, Super key), **Control Center basics**, the **stock dock's smart hide**, and **Cutefish icons** are stock.

**How stock media is allowed to appear:**

- `img/appearance.jpg`, `img/dock.jpg`, `img/light-mode.jpg` are stock Settings pages with the Cuterfish glass theme. They live only in the **Glass theme** gallery filter, titled "Glass theme on the … page" / "Glass theme in light mode" and captioned as stock pages. Never use them in feature cards or as proof of a standalone feature.
- `media/settings.mp4` is the "Glass theme in Settings" clip. Its text says the Appearance and Dock & Desktop pages are stock and the glass look is the addition. Keep that framing.
- Saying "Glass background off returns the stock Cutefish bar" is correct; it describes an addition's off state.

## 1. Where this site lives

- **Live site:** https://6erk.github.io/cuterfish/
- **Real source:** the `docs/` folder on `main` in `6erk/cuterfish`.
- **This folder:** a working copy of that `docs/` folder. It has no build step. `index.html`, `style.css`, `script.js`, `img/` and `media/` are the whole site.
- The reworked site was built with the **UI/UX Pro Max** skill from https://github.com/nextlevelbuilder/ui-ux-pro-max-skill. Re-run the skill if you make a large visual change.

### Publishing (only when the user asks)

1. Keep media names and relative paths the same when you copy the files back into `docs/` in `6erk/cuterfish`.
2. Do **not** create `docs/docs/`. The contents of this folder go directly into `docs/`.
3. Do **not** overwrite the repository's root `AGENTS.md` with this file. This site's copy belongs at `docs/AGENTS.md`. Put `design-system/` at `docs/design-system/` beside it.
4. Commit and push to `main` only when the user asks. GitHub Pages serves `docs/` directly. Do not delete `docs/.nojekyll`.
5. The live URL does not change until the changes are copied into `docs/` and pushed. Say this when you finish a local-only change.
6. Keep `docs/media/` at 7 clips and their 7 posters, and `docs/img/` at 13 screenshots. If upstream `docs/media` has newer files, copy them in before publishing and re-check names/counts.

## 2. File map

| Path | What it owns |
| --- | --- |
| `index.html` | All page content, section order, inline SVG icons, metadata, `data-*` hooks. |
| `style.css` | Design tokens (`:root`), layout, components, responsive rules, reduced-motion rules. |
| `script.js` | `CLIPS` data, `PRESETS` data, mobile menu, scroll spy, copy buttons, demo theater, gallery filters, lightbox, installer presets. |
| `img/` | 13 screenshots, all 1920×1280 JPEG. Do not rename or delete them. |
| `media/` | 7 silent MP4 clips and their 7 poster images. Two clips are 1080×1080 (`menubar-settings-hold`, `control-center-edit`); five are 1920×1280 (`notifications`, `launchpad`, `tiling`, `settings`, `firefox`). |
| `design-system/cuterfish/MASTER.md` | Visual rules and tokens in more detail. Read it before restyling. |
| `.nojekyll` | Needed for GitHub Pages. Keep it. |
| `AGENTS.md` | This handoff file. Not linked from the page. |

No npm, no bundler, no framework. Do not add one for a normal content or style edit. External requests are only Google Fonts (Inter, JetBrains Mono) and links to GitHub.

## 3. Design direction

The site is a **dark glass product showcase** for the Cuterfish additions. It should feel calm and premium, not like a dense changelog.

- **Palette:** near-black navy background (`--bg: #070b12`), soft blue-white text, blue accent (`#63b3ff`), teal secondary (`#5fe0d0`). No purple/pink AI-gradient look.
- **Type:** Inter (400/500/600/700/800) for UI and headings; JetBrains Mono for commands and code. Headings use tight tracking; body uses 1.64 line height.
- **Shape:** rounded glass cards (16–24px), thin blue-tinted borders, soft depth on media. Glass blur is used on the sticky header, floating labels, playlist, overlays, and the illustrated `.theme-window`.
- **Layout:** `1180px` wrap, 4/8px spacing rhythm, 12-column bento on desktop, 2 columns on tablet, 1 column on phones. Breakpoints: 1120, 1020, 960, 900, 820, 800, 700, 640, 600, 560, 520, 500px.
- **Icons:** inline SVG only, stroke 1.8, Lucide-like round caps. GitHub is the one filled brand icon. No emoji as icons.
- **Motion:** one short entrance for the hero and micro-transitions (180–260ms). No continuous animation, no autoplaying video. `prefers-reduced-motion` must stay supported.
- **Tone:** short, plain English (ASD-STE100 style). The product name is **Cuterfish 1.1.0** on **Cutefish 1.0 Wayland**. Frame Cuterfish as an extension: "additions", "what stock Cutefish 1.0 lacks".

The skill search recommended "Liquid Glass", "Feature-Rich Showcase", "Bento Grid Showcase", "Product Demo + Features", Inter, visible focus, 44px touch targets, keyboard-safe modals, and reduced motion. We adapted those to the product's own blue glass brand instead of copying the skill's default warm-gold palette.

## 4. Page sections (keep this order)

1. **Header** — sticky glass bar; anchors: Features, Demos, Screenshots, Install; GitHub icon; "Get Cuterfish" CTA; mobile menu under 900px.
2. **Hero (`#top`)** — headline "Cutefish, extended.", lead listing the ten additions, two CTAs ("Install Cuterfish", "Watch the 7 demos"), quick install command with copy button, four distro names, desktop screenshot with two floating addition labels ("Live glass menu bar", "Tiling mode").
3. **Stats band** — 10 additions to Cutefish, 4 package managers, 7 desktop demos, 1 installer + update guard. Do not put a language count here.
4. **Features (`#features`)** — heading "Ten additions to Cutefish 1.0." and 10 bento cards covering the ten additions, then a collapsed `Full feature notes` reference with 10 numbered articles. Cards with "Watch the demo" links use `data-demo-target="<clip-id>"` to select that clip in the theater.
5. **Demos (`#demos`)** — heading "Seven real recordings. One desktop." One video stage + one playlist for all 7 clips + a detailed text panel. On desktop: stage and info left, playlist right. Under 900px: stage, horizontal clip strip, info. Square clips switch the stage to 1:1 under 700px.
6. **Screenshots (`#screenshots`)** — heading "The additions, up close." Filter chips (All 13, Glass theme 4, Menu bar & panels 3, Tiling 1, Apps 3, Firefox Glass 2) and a 13-card gallery. The first card is featured so the full grid fills cleanly: 2×2 at four columns, horizontal 2-column cards for the first and last tiles at three columns, full-width first card at two columns, and plain tiles at one column. Each card has `data-category`, `data-src`, `data-title`, `data-caption`, `data-alt`. Categories: `theme` (4), `panels` (3), `tiling` (1), `apps` (3), `browser` (2). Clicking opens the `<dialog>` lightbox.
7. **Install (`#install`)** — heading "One command. All ten additions." 3 steps, facts, terminal card with 5 presets and a copy button. A link goes to the flags reference.
8. **Flags (`#flags`)** — collapsed `<details>` panel with the 15-row flag table. The wrapper is a keyboard-focusable region and scrolls horizontally if needed; at 640px and below, each row stacks as a flag + description card so nothing needs sideways scrolling.
9. **CTA + footer** — "Add the missing pieces." and links.
10. **Lightbox dialog** — shared by every gallery image; sits at the end of `<body>`.

## 5. Content invariants

Do not silently drop or invent product claims. The canonical product facts are in the repository `README.md` → "What Cuterfish adds" and `install.sh`; confirm there before changing text. Re-check against the ten additions in section 0.

- Version on the site: **Cuterfish 1.1.0**, base **Cutefish 1.0 Wayland**.
- Distributions: Arch Linux/CachyOS (pacman), Debian 13/Ubuntu (apt-get), Fedora (dnf), openSUSE (zypper).
- **7 clips, in this order and with these ids:**
  1. `menubar-settings-hold` — "Menu Bar settings & hold to move" (Product demo, 35 s, 1080×1080, square; poster `media/menubar-settings-hold.jpg`). Replaced the old `menubar-settings` + `menubar-hold` clips.
  2. `control-center-edit` — "Control Center tile editor" (Product demo, 24 s, 1080×1080, square).
  3. `notifications` — "Notification center" (Feature clip, 21 s, 1920×1280, wide).
  4. `launchpad` — "Launchpad app management" (Feature clip, 31 s, wide).
  5. `tiling` — "Tiling & windows" (Feature clip, 24 s, wide).
  6. `settings` — "Glass theme in Settings" (Feature clip, 36 s, wide). Stock Appearance + Dock & Desktop pages with the glass theme — addition 1 only; the notes must say the pages are stock.
  7. `firefox` — "Firefox Glass" (Feature clip, 20 s, wide).
  - Clip ids `menubar-settings` and `menubar-hold` no longer exist. Do not restore their files or tabs.
- **13 screenshots:** 4 Glass theme (`desktop.jpg`, `appearance.jpg`, `light-mode.jpg`, `dock.jpg`), 3 Menu bar & panels (`menubar-settings.jpg`, `control-center.jpg`, `notifications.jpg`), 1 Tiling (`tiling.jpg`), 3 Apps (`launchpad.jpg`, `launchpad-info.jpg`, `launchpad-delete.jpg`), 2 Firefox Glass (`firefox-glass.jpg`, `firefox-urlbar.jpg`).
- **10 bento features:** live glass menu bar (→ `menubar-settings-hold`); tiling & windows (→ `tiling`); Control Center tile editor (→ `control-center-edit`); Launchpad app management (→ `launchpad`); notification center (→ `notifications`); Firefox Glass (→ `firefox`); MacShell login screen (illustration); glass theme (illustration: glass capsule + window buttons); new text, translated (illustration: language chips); one installer, four package managers (illustration: package manager chips).
- **5 installer presets:** Standard, Minimal, Theme only, Own forks, Dry run. **15 flags** in the table.
- The MacShell login visual and the glass-theme visual in the bento are **illustrations**, not screenshots. Do not caption them as screenshots. The glass-theme illustration must not mock the stock Appearance page (no Light/Dark/Auto cards, no accent-colour dots).
- Videos are silent. The text panel beside the player is their text alternative — keep all three points for every clip.
- No media exists yet for the MacShell login screen, the SDDM Liquid Glass theme, or the installer/guard. Do not invent screenshots for them.

## 6. Common edits

### Add or change a demo clip

1. Put the MP4 and a matching poster in `media/` (or reuse the existing names).
2. Add or edit the entry in `CLIPS` in `script.js` (`title`, `kind`, `duration`, `format`, `shape`, `file`, `poster`, `summary`, `points`). `points` strings may contain our own trusted HTML (`<strong>`, `<code>`).
3. Add or edit the matching `<button role="tab" class="clip" id="clip-<id>" data-clip="<id>" aria-controls="demo-panel">` in `index.html`. Only the selected tab has `tabindex="0"`; the rest have `-1`.
4. If the clip count changes, update the playlist heading ("All 7 clips"), the hero button ("Watch the 7 demos"), the stats band (`<strong>7</strong>`), the demos heading ("Seven real recordings. One desktop."), the demos lead ("Two 1080×1080 product demos and five feature clips"), and this file. Keep the square/wide counts correct.
5. If a bento card should link to the new clip, set `data-demo-target="<id>"` on its "Watch the demo" link.
6. Run `node --check script.js` and confirm every CLIPS key has a tab and every `data-demo-target` exists.

### Add or change a screenshot

1. Put the JPEG in `img/`.
2. Add one `<figure class="shot-card" data-category="<theme|panels|tiling|apps|browser>">` in the gallery. The inner button needs `data-lightbox` and `data-src`, `data-title`, `data-caption`, `data-alt`; the `aria-label` starts with "Open larger screenshot:". Give the inner `<img>` `alt=""` because the button has the full label.
3. Update the filter counts in the toolbar, the default status text ("Showing 13 of 13 screenshots"), the section lead ("Thirteen…"), and this file. The first card in the DOM is the featured tile. The lightbox reads the cards directly, so no JS list needs editing.
4. Stock Cutefish pages may go only in the `theme` category, captioned as "Glass theme on …" stock pages.

### Add a bento feature card

Use one `<article class="feature-card span-4 has-media">` (or `span-5` / `span-7`) with `.card-media` + `.card-body`. The title row uses `.icon-chip` + `<h3>`. Add 2–3 `.tag-row` items and one `.card-link` if there is a related demo or anchor. For an illustrated card, use `.has-art` + `.card-art` (see `.login-art`, `.theme-art`, `.lang-art`, `.pkg-art`). At 1020px and below every card becomes one of two columns; at 700px and below every card is full width. Keep the total at 10 cards = the ten additions.

### Change a colour, size, or motion value

Edit the token in `:root` in `style.css`. Do not scatter raw hex values through components. If a token changes, update `design-system/cuterfish/MASTER.md` too.

### Edit install presets or commands

Edit `PRESETS` in `script.js` and the fallback `<pre>` in `index.html` for the default preset. Presets use `data-preset` keys; the copy button reads the active preset's `command`. Keep the 15-row flags table in sync with `./install.sh --help` in the repository.

## 7. Behaviour and accessibility contract

Keep these working when you edit:

- **Skip link** is the first focusable element. Do not remove `:focus-visible` outlines.
- **Mobile menu:** button `aria-expanded`/`aria-controls`; Escape closes it and returns focus to the button; outside click closes it; links close it; it resets above 900px.
- **Demo tabs:** `role="tablist"`, tabs with `role="tab"`, `aria-selected`, roving `tabindex`, `aria-controls="demo-panel"`; the panel gets `aria-labelledby`. Arrow keys (all four directions), Home and End switch clips. Switching pauses the old video, swaps poster/src, and always requires a click on the native play control. Never add `autoplay`.
- **Video fallback:** the stage has a blurred poster background so square clips sit cleanly in a 16:10 frame. Under 700px, square clips use a 1:1 stage.
- **Gallery filters:** buttons use `aria-pressed`; hidden cards use the `hidden` attribute; `[data-gallery-status]` is an `aria-live="polite"` count. The lightbox cycles only through currently visible cards.
- **Lightbox:** native `<dialog>` with `showModal()`; title/description are wired with `aria-labelledby`/`aria-describedby`; close button gets focus on open; Tab stays in the dialog; Escape closes; ArrowLeft/ArrowRight move between images; backdrop click closes; focus returns to the opener (or the nearest visible thumbnail if the opener was filtered out); body scroll locks while open.
- **Copy buttons:** `[data-copy]` holds the quick-install command; `[data-copy-installer]` copies the active preset. The button label changes to "Copied" for 2 s, and `[data-copy-status]` is a polite live region. Keep the textarea fallback for non-secure contexts.
- **Motion:** `prefers-reduced-motion: reduce` disables entrance animation, smooth scrolling, hover translation, and image zoom. Do not add looping or attention-seeking motion.
- **Text/focus:** sticky header offset comes from `scroll-padding-top`; inline `code` must be allowed to wrap in prose; `target="_blank"` links need `rel="noopener"`; decorative inline SVGs need `aria-hidden="true"`.
- **Contrast:** body text is at least 4.5:1 on its surface; muted `#96a8c2` is for secondary text only; primary buttons use dark `#041326` on a light blue gradient. Check any new colour pair before shipping.

## 8. Preview and checks

From this folder run:

```shell
python3 -m http.server 3000
```

Open `http://localhost:3000/`. There is no build or test suite. Before you hand off a change:

1. Run `node --check script.js`.
2. Check the page at 375, 768, 1024 and 1440px wide.
3. Test: mobile menu (open, Escape, link), all 7 clip tabs (click + arrow keys), "Watch the demo" links from the bento cards, each of the 6 gallery filters, lightbox (open, prev/next, arrows, Escape, backdrop, focus return), both copy buttons and every install preset, and both `<details>` panels.
4. Confirm no horizontal page scroll at 320px or 375px, and that the flags panel shows stacked cards on a phone and a table on desktop.
5. Check `prefers-reduced-motion` (browser dev tools) and keyboard focus rings.
6. Confirm there are no console errors and no missing media (Network tab). The page must request only the 7 current media files; none of `menubar-hold.*` or `menubar-settings.mp4/.jpg`.
7. Confirm the text does not claim stock Cutefish features as Cuterfish additions (search for "23 languages", "Every Cutefish language", "Skia + PDFium", "Appearance settings" feature copy).

If the UI changes again, re-run the skill's searches for the changed area (for example `python3 scripts/search.py "keyboard focus modal dialog" --domain ux`) and update `design-system/cuterfish/MASTER.md` if the system changes.

## 9. What not to do

- Do not present stock Cutefish 1.0 pages or features as Cuterfish additions: Appearance page, Dock & Desktop page, the 23-language count, Launchpad basics, Control Center basics, smart-hide dock, Cutefish icons, or Skia/PDFium as a feature.
- Do not use `appearance.jpg`, `dock.jpg`, `light-mode.jpg` or `settings.mp4` as proof of a standalone Cuterfish feature; they only show the glass theme.
- Do not bring back seven full-height stacked video articles or long uncollapsed bullet lists on the landing page. The bento gives the overview; `Full feature notes` holds the detail; the theater holds the clips.
- Do not hide real content behind hover only, autoplay media, or emoji icons.
- Do not add a framework, analytics, a backend, or a build step for a static content edit.
- Do not rename or recompress the existing screenshots/videos without a clear reason and a full re-check.
- Do not change the product claims without checking the repository README and installer first.
- Do not push or publish unless the user asks.
