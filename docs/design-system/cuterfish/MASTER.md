# Cuterfish site design system

This is the visual source of truth for the Cuterfish website. The implementation lives in `style.css` `:root`; keep this file and the tokens in sync when either changes.

## Scope rule

The site shows **only the ten things Cuterfish adds to Cutefish 1.0** (glass theme; live glass menu bar; tiling and windows; Control Center tile editor; notification center; Launchpad app management; Firefox Glass; MacShell login screen and Login Manager; translations for the new text; installer and update guard). Stock Cutefish 1.0 features are never presented as Cuterfish features. The stock Appearance and Dock & Desktop pages appear only inside the **Glass theme** screenshots and the "Glass theme in Settings" clip, clearly captioned as stock pages. Read `AGENTS.md` section 0 for the full rule.

## Origin

Built with the **UI/UX Pro Max** skill (https://github.com/nextlevelbuilder/ui-ux-pro-max-skill). Searches run:

- `python3 scripts/search.py "glassmorphism desktop operating system dark glass creative" --design-system -p "Cuterfish" --variance 5 --motion 4 --density 4`
- `python3 scripts/search.py "product showcase feature tabs" --domain landing`
- `python3 scripts/search.py "keyboard focus modal dialog" --domain ux`
- `python3 scripts/search.py "prefers reduced motion animation" --domain ux`
- `python3 scripts/search.py "touch target size tap feedback" --domain ux`
- `python3 scripts/search.py "responsive video gallery modal accessibility" --stack html-tailwind`

The skill returned **Liquid Glass** style, **Feature-Rich Showcase**, **Bento Grid Showcase**, **Product Demo + Features**, Inter typography, visible focus, accessible modals, reduced motion, and 44px touch targets. Its first default palette was warm gold; that was rejected because Cuterfish's own brand is blue glass. The site keeps the skill's structure and accessibility rules and uses the product palette below.

## Direction

**Calm, dark, optical glass.** Deep navy canvas, one blue accent, a teal secondary, soft blue-white text, generous spacing, and rounded glass surfaces. Media does the showing off; copy stays short on the main page and complete in the collapsible notes.

- No purple/pink gradients on the site itself.
- No emoji as icons. All icons are inline SVG, 1.8 stroke, round caps/joins; GitHub is the only filled brand glyph.
- Glass blur is reserved for the header, floating labels, playlist, lightbox controls, overlays, and the illustrated `.theme-window` card. Cards use translucent fills, not heavy blur.
- No continuous motion. One entrance rise for the hero and short hover/focus transitions only.
- Dark mode only. The product's light and dark modes appear only inside glass-theme screenshots; adding a light site theme is a redesign, not a token flip.

## Color tokens

| Token | Value | Role |
| --- | --- | --- |
| `--bg` | `#070b12` | Page background |
| `--bg-deep` | `#04080f` | Video stage base and overlays |
| `--surface` | `rgba(13,23,39,.66)` | Glass panels |
| `--surface-strong` | `rgba(14,25,43,.92)` | Mobile nav, dense overlays |
| `--card` | `rgba(255,255,255,.045)` | Feature and screenshot cards |
| `--card-hover` | `rgba(255,255,255,.068)` | Card hover fill |
| `--line` | `rgba(158,194,244,.14)` | Default border |
| `--line-strong` | `rgba(158,194,244,.28)` | Hover/active border |
| `--text` | `#f5f8ff` | Headings and primary text |
| `--text-soft` | `#c8d5e8` | Body copy on dark |
| `--muted` | `#96a8c2` | Secondary copy, metadata, captions |
| `--accent` | `#63b3ff` | Links, kickers, active states |
| `--accent-strong` | `#3d8fff` | Gradient end / illustration fills |
| `--accent-soft` | `rgba(99,179,255,.13)` | Icon chips, badges, selected tabs |
| `--accent-line` | `rgba(99,179,255,.34)` | Accent borders |
| `--teal` | `#5fe0d0` | Secondary highlight, terminal prompt |
| `--teal-soft` | `rgba(95,224,208,.12)` | Teal illustration glow |
| `--focus` | `#a9d8ff` | Keyboard focus ring |
| `--success` | `#7ee2b8` | Copy-confirmed state |

Primary buttons use a light-blue gradient (`#7cc1ff` → `#4d9fff`) with dark text `#041326`, so text contrast is high. There are no swatch tokens; the old Appearance-picker mock and its `--swatch-*` / `.mode*` / `.dot-*` classes were removed when the site became additions-only.

Contrast checks (approximate sRGB contrast against the relevant background):

- `#f5f8ff` on `#070b12`: very high, well above 4.5:1.
- `#c8d5e8` on `#070b12`: high, above 4.5:1.
- `#96a8c2` on `#070b12`: above 4.5:1 for normal text.
- `#041326` on `#4d9fff` / `#7cc1ff`: high, above 4.5:1.
- `#c3ddfb` on the hero eyebrow fill: above 4.5:1.

Recheck when changing any value; do not put muted text on a light-blue fill.

## Typography

- **UI and headings:** Inter, weights 400, 500, 600, 700, 800. Fallback: system sans.
- **Code and terminal:** JetBrains Mono, weights 400, 500. Fallback: system mono.
- **Hero h1:** `clamp(46px, 8.6vw, 84px)`, weight 800, line-height `.98`, tracking `-.052em`; "extended." uses a blue-to-teal text gradient with a solid-colour fallback.
- **Section h2:** `clamp(31px, 4.2vw, 50px)`, weight 700, line-height `1.06`, tracking `-.042em`.
- **Card h3:** `clamp(19px, 1.75vw, 23px)`, weight 600, line-height `1.2`, tracking `-.025em`.
- **Demo title:** `clamp(24px, 2.6vw, 32px)`, weight 600.
- **Lead:** `clamp(16.5px, 1.5vw, 18.5px)`, line-height `1.66`.
- **Body:** 14–15.5px, line-height `1.66`; no body copy below 12px except metadata at 11–12px.
- **Kicker:** 12px, weight 700, uppercase, tracking `.14em`, with a 22px rule before it.
- Headings use `text-wrap: balance`; leads use `text-wrap: pretty`.

## Spacing, shape, depth

- Wrap: `max-width: 1180px`, inline gutter `clamp(20px, 5vw, 32px)`.
- Header: 72px tall, sticky, glass, 1px bottom border only after 8px scroll.
- Section rhythm: `clamp(68px, 8.5vw, 112px)` vertical padding; section heads `clamp(34px, 4.4vw, 54px)` bottom margin.
- Bento gap: 18px. Gallery gap: 16px. Feature card body padding: `clamp(20px, 2.1vw, 26px)`.
- Radii: 10–12px controls, 14–18px small panels, 22–24px cards/terminal/playlist, 30px CTA panel, 999px pills and primary buttons.
- Card fill: `linear-gradient(180deg, rgba(255,255,255,.056), rgba(255,255,255,.026))` with a 1px `--line` border. Hover lifts by 2px, brightens fill, strengthens border and deepens shadow.
- Shadows: large soft black shadows under media and elevated cards; blue-glow accent under the hero frame and primary buttons.

## Components

- **Buttons:** 46px tall (44px minimum on touch/small screens), pill-shaped, weight 600, 14.5px. Primary = light-blue gradient + dark text. Secondary = translucent white fill + border. Hover lifts 1px; active returns to 0.
- **Icon chips:** 38px rounded-square, blue tinted fill and border, 19px stroke icon.
- **Tag rows:** wrap; 12px text; pill chips; never rely on truncation. They may wrap onto more lines.
- **Bento:** 12-column grid, 10 cards. `span-7` + `span-5` on row 1, three `span-4` on row 2, `span-7` + `span-5` on row 3, three `span-4` on row 4. Media cards use 16:10 crops; `.focus-right` zooms 140% toward the top-right so panel screenshots read at small card widths. Art cards use 16:10 illustrations: `.login-art` (MacShell login mock), `.theme-art` (glass window mock with a `.theme-capsule` header pill and three `.wc` monochrome window buttons over a `.theme-surface` of glass rows/pills — do not mock the stock Appearance page), `.lang-art` (language chips), `.pkg-art` (package manager chips + `cuterfish-guard`).
- **Full feature notes:** one collapsed `<details>` panel below the bento with two-column article notes on desktop, one column under 800px. Ten numbered articles, one per addition.
- **Demo theater:** desktop grid `stage / playlist` and `info / playlist`, playlist sticky at `header + 20px`. Under 900px it becomes stage → horizontal snap playlist → info. Stage is 16:10 with a blurred poster backdrop; square clips become 1:1 under 700px. Tabs have thumbnail 64×44, title, and meta; selected tab gets blue fill, blue border, and an inset 3px accent bar. Seven clips: `menubar-settings-hold` and `control-center-edit` are 1080×1080; `notifications`, `launchpad`, `tiling`, `settings`, `firefox` are 1920×1280.
- **Gallery:** 4 columns > 1120px, 3 columns ≤ 1120px, 2 columns ≤ 820px, 1 column ≤ 500px. Image buttons keep 3:2 aspect ratio. The first card is featured (2×2 at 4 columns, horizontal 2-column with the last card at 3 columns, full-width at 2 columns), so 13 screenshots fill every row. Captions are always visible (2-line clamp); the full caption appears in the lightbox. Filter chips show counts and use `aria-pressed`: All 13, Glass theme 4, Menu bar & panels 3, Tiling 1, Apps 3, Firefox Glass 2. Categories: `theme`, `panels`, `tiling`, `apps`, `browser`.
- **Lightbox:** native `<dialog>`, dark blurred backdrop, 20px rounded figure, caption bar with count, 44px circular close/prev/next controls. Image is capped at `min(72vh, 720px)` height and preserves ratio.
- **Terminal card:** dark panel, 3 muted traffic-light dots, mono path, copy button, wrapping mono command with teal `$` prompts, 40–44px preset pills above, note and flag link below. Under 560px the preset row scrolls horizontally.
- **Flags panel:** collapsed bordered `<details>`; summary has a terminal icon chip, title, helper line, "15 flags" and a rotating chevron. On larger screens the table lives in `.table-wrap` (`min-width: 680px`, horizontal scroll if needed). At ≤ 640px the header row is visually hidden and each `tr` becomes a bordered card with the flag above its description. On phones the summary helper line and the "15 flags" text are hidden so the title stays on one line.

## Responsive rules

| Width | Changes |
| --- | --- |
| ≤ 1120px | Hide floating hero labels; gallery 3 columns |
| ≤ 1020px | Bento becomes 2 equal columns |
| ≤ 960px | Hero single column; install single column |
| ≤ 900px | Mobile nav menu; theater becomes stage → playlist → info; playlist scrolls horizontally with no visible scrollbar |
| ≤ 820px | Gallery 2 columns |
| ≤ 800px | Feature notes single column |
| ≤ 700px | Bento single column; stats 2×2; square demo stage 1:1 |
| ≤ 640px | Flags table rows stack into cards |
| ≤ 600px | Tighter details summaries and padding; flags helper line hidden |
| ≤ 560px | Hide header CTA; touch controls at least 44px; preset and filter rows scroll sideways; lightbox tighter |
| ≤ 520px | Hero actions stack; quick install stacks; CTA buttons stretch |
| ≤ 500px | Gallery 1 column; filters compact |

At 900px and below, `.primary-nav` is an absolutely positioned glass panel under the header. JS toggles `.nav-open` on `#site-header` and updates `aria-expanded`.

## Interaction and accessibility rules

- Focus ring: `2px solid var(--focus)` with 3px offset on every interactive control. Never remove it.
- Touch targets: at least 44px on small/touch layouts (filters, copy, icon link, preset pills, clip tabs, lightbox controls, closing buttons).
- Mobile menu: Escape closes and focuses toggle; outside click closes; nav link click closes; resets above 900px.
- Tabs: roving tabindex, `aria-selected`, `aria-controls`, panel `aria-labelledby`; Arrow keys, Home, End. Orientation is set by JS (`vertical` above 900px, `horizontal` at 900px and below).
- Video: native controls, `playsinline`, `preload="metadata"`, click-to-play only, never autoplay. Pause and reload when switching clips.
- Dialog: native modal focus trap, labelled title/description, Escape, backdrop close, Left/Right arrows, focus restore, scroll lock.
- Motion: `prefers-reduced-motion: reduce` collapses animation/transition durations, disables smooth scroll, and removes hover transforms/zooms.
- Text layout: chips, tag rows, demo points, notes, tables and code must wrap or scroll inside their own container; no page-level horizontal scroll at 320–375px.
- Status messages: copy feedback lives in a polite live region; gallery filter count also uses `aria-live="polite"`.

## Anti-patterns for this site

- No stock Cutefish 1.0 features presented as Cuterfish additions (Appearance/Dock pages, 23-language count, Launchpad basics, Control Center basics, smart-hide dock, Cutefish icons, Skia/PDFium as a feature).
- No stock pages as feature cards; `appearance.jpg`, `dock.jpg`, `light-mode.jpg` and `settings.mp4` are glass-theme evidence only.
- No stacked full-text feature cards like a changelog.
- No seven vertical video blocks; keep the theater selector.
- No 13 uncaptioned image tiles; keep titles, captions and lightbox.
- No gradient text except the single hero accent phrase.
- No emoji icons, icon-only controls without accessible names, or hover-only essential content.
- No autoplay, parallax, looping animation, or animated carousels.
- No hard-coded hex values in components; add or reuse a token.
- No claim changes without checking the product README/install script and the ten-additions rule.
