/* Cuterfish site behaviour — plain JavaScript, no dependencies.
   Content data lives at the top so the next agent can update clips and presets in one place. */

(() => {
  'use strict';

  const CLIPS = {
    'menubar-settings-hold': {
      title: 'Menu Bar settings & hold to move',
      kind: 'Product demo',
      duration: '35 s',
      format: '1080 × 1080',
      shape: 'square',
      file: 'media/menubar-settings-hold.mp4',
      poster: 'media/menubar-settings-hold.jpg',
      summary: 'Everything in <strong>Settings › Menu Bar</strong> changes the running bar at once. Turn the glass off for the stock Cutefish bar, or hold an icon and drag it to change the order.',
      points: [
        '<strong>Live settings:</strong> Style Floating shows a floating glass pill, Style Docked shows the full-width glass bar, and Glass background off makes the bar 100% transparent — the stock Cutefish bar. Turn Glass background on and the glass bar returns.',
        '<strong>Profile picture:</strong> switch between the profile photo, the Distro Logo and the Cutefish Logo in the menu.',
        '<strong>Hold and move:</strong> hold a bar icon still, drag it along the bar, then drop it. The new order is saved at once to <code>MenuBar/Order</code>. In the clip, an icon moves and then moves back.'
      ]
    },
    'control-center-edit': {
      title: 'Control Center tile editor',
      kind: 'Product demo',
      duration: '24 s',
      format: '1080 × 1080',
      shape: 'square',
      file: 'media/control-center-edit.mp4',
      poster: 'media/control-center-edit.jpg',
      summary: 'Right-click the Control Center icon and open <strong>Edit Controls</strong> to change the tile layout.',
      points: [
        '<strong>Open the editor:</strong> right-click the Control Center icon and choose <strong>Edit Controls</strong>. Every control shows a round grip.',
        '<strong>Click a grip to change the size:</strong> click the Wi-Fi grip to turn its card into a symbol-only tile, then click the Bluetooth grip for a second symbol tile. The grid reflows to make room.',
        '<strong>Hold to drag, then Done:</strong> hold a tile and drag it with the pointer; drop it and the grid makes room. Done saves the layout in <code>shell.conf</code>. Close the panel and open it again: the new order and the symbol tiles are kept.'
      ]
    },
    notifications: {
      title: 'Notification center',
      kind: 'Feature clip',
      duration: '21 s',
      format: '1920 × 1280',
      shape: 'wide',
      file: 'media/notifications.mp4',
      poster: 'media/notifications.jpg',
      summary: 'The clock opens a <strong>glass panel</strong> with a month calendar and the notification list.',
      points: [
        '<strong>Glass panel:</strong> the menu bar clock opens a glass panel with a month calendar and the notification list.',
        '<strong>Do Not Disturb:</strong> with it off, new notifications pop up as banners in the top-right corner and collect in the list; with it on, banners stay away.',
        '<strong>Clear all:</strong> the trash button in the panel clears the whole notification list with one click.'
      ]
    },
    launchpad: {
      title: 'Launchpad app management',
      kind: 'Feature clip',
      duration: '31 s',
      format: '1920 × 1280',
      shape: 'wide',
      file: 'media/launchpad.mp4',
      poster: 'media/launchpad.jpg',
      summary: 'Launchpad now manages apps: right-click an app for its actions, open its info card, or remove several apps at once.',
      points: [
        '<strong>Right-click an app:</strong> New Window, New Private Window, Open Containing Folder, Pin to Dock, Run as Administrator, Move App to… and Delete App.',
        '<strong>Info card:</strong> package, type, source, version, install date, size and desktop-file location. The glass card follows light and dark mode.',
        '<strong>Bulk delete:</strong> choose Delete Multiple, tick apps and confirm “Delete 2 apps?”. Removal runs through <code>/usr/local/bin/cutefish-uninstall-app</code>, which removes the desktop file and the package with the system package manager, refuses critical system packages and is guarded by a narrow <code>sudoers</code> rule.'
      ]
    },
    tiling: {
      title: 'Tiling & windows',
      kind: 'Feature clip',
      duration: '24 s',
      format: '1920 × 1280',
      shape: 'wide',
      file: 'media/tiling.mp4',
      poster: 'media/tiling.jpg',
      summary: 'Arrange windows side by side with the keyboard, or let tiling mode place new windows for you.',
      points: [
        '<strong>Snap:</strong> Command+Ctrl+← sends the active window to the left half and Command+Ctrl+→ to the right half (Command is the Meta/Super key).',
        '<strong>Tiling mode:</strong> the Tiling icon in the menu bar switches it on and off. New windows tile themselves: with three windows, two share the top half and the newest spans the lower half.',
        '<strong>Utility windows</strong> such as Calculator stay floating above the tiled windows instead of taking a slot.'
      ]
    },
    settings: {
      title: 'Glass theme in Settings',
      kind: 'Feature clip',
      duration: '36 s',
      format: '1920 × 1280',
      shape: 'wide',
      file: 'media/settings.mp4',
      poster: 'media/settings.jpg',
      summary: 'The stock Cutefish <strong>Appearance</strong> and <strong>Dock &amp; Desktop</strong> pages render in the Cuterfish glass theme. Cuterfish does not add controls to these pages; the glass look is the addition.',
      points: [
        '<strong>Stock pages:</strong> Appearance (Light, Dark, Automatic and accent colours) and Dock &amp; Desktop (position, display mode, size, magnification, hot corners) are part of Cutefish 1.0, not Cuterfish additions.',
        '<strong>Cuterfish glass theme:</strong> both pages use the glass look — translucent window and controls, continuous corners and monochrome circular window buttons.',
        '<strong>Light &amp; dark:</strong> the Cuterfish services switch the Cutefish and GTK themes together, so the glass look and apps match in both modes.'
      ]
    },
    firefox: {
      title: 'Firefox Glass',
      kind: 'Feature clip',
      duration: '20 s',
      format: '1920 × 1280',
      shape: 'wide',
      file: 'media/firefox.mp4',
      poster: 'media/firefox.jpg',
      summary: 'The Safari-style Firefox layout that Cuterfish adds.',
      points: [
        '<strong>Equal-width tabs:</strong> every tab keeps the same length, whether there are three, five or more. The active tab sits in a glass pill.',
        '<strong>Clean URL bar:</strong> clicking the glass URL pill expands it into a rounded address bar with a focus ring; suggestions open below as a separate glass card. The reload button steps aside while the bar is focused or open, then returns.',
        '<strong>System accent colour:</strong> the focus ring and selected suggestion use the Cutefish accent instead of Firefox purple. Capsule tabs, +, tab overview and glass window buttons follow light and dark mode; <code>apply-firefox.sh</code> applies the layout to every Firefox profile.'
      ]
    }
  };

  const PRESETS = {
    default: {
      command: 'git clone https://github.com/6erk/cuterfish.git\ncd cuterfish\n./install.sh',
      note: 'Default. Full desktop, all Cutefish apps, theme and MacShell login screen.'
    },
    minimal: {
      command: 'git clone https://github.com/6erk/cuterfish.git\ncd cuterfish\n./install.sh --minimal --jobs 4 --yes',
      note: 'Core desktop only, 4 compile jobs, no questions. Skips the extra apps.'
    },
    theme: {
      command: 'git clone https://github.com/6erk/cuterfish.git\ncd cuterfish\n./install.sh --skip-desktop --skip-deps',
      note: 'Theme and MacShell login only, on a machine that already runs Cutefish 1.0. No package installs.'
    },
    forks: {
      command: 'git clone https://github.com/6erk/cuterfish.git\ncd cuterfish\n./install.sh --repo-base https://github.com/your-account',
      note: 'Clone the Cutefish repositories from your own forks instead of cutefishos. Every repository comes from URL/<repo>.git.'
    },
    dry: {
      command: 'git clone https://github.com/6erk/cuterfish.git\ncd cuterfish\n./install.sh --dry-run',
      note: 'Print the detected system, package manager and plan. Needs no sudo and changes nothing.'
    }
  };

  const prefersReducedMotion = window.matchMedia('(prefers-reduced-motion: reduce)');

  function escapeHtml(value) {
    return value.replace(/[&<>"']/g, (character) => ({
      '&': '&amp;',
      '<': '&lt;',
      '>': '&gt;',
      '"': '&quot;',
      "'": '&#39;'
    }[character]));
  }

  /* ---------- Header: mobile menu and scroll state ---------- */

  function initNav() {
    const header = document.getElementById('site-header');
    const toggle = header ? header.querySelector('.menu-toggle') : null;
    const nav = document.getElementById('primary-nav');
    if (!header || !toggle || !nav) return;

    const setOpen = (open) => {
      header.classList.toggle('nav-open', open);
      toggle.setAttribute('aria-expanded', String(open));
      toggle.setAttribute('aria-label', open ? 'Close menu' : 'Open menu');
    };

    toggle.addEventListener('click', () => {
      setOpen(!header.classList.contains('nav-open'));
    });

    nav.addEventListener('click', (event) => {
      if (event.target.closest('a')) setOpen(false);
    });

    document.addEventListener('keydown', (event) => {
      if (event.key === 'Escape' && header.classList.contains('nav-open')) {
        setOpen(false);
        toggle.focus();
      }
    });

    document.addEventListener('click', (event) => {
      if (header.classList.contains('nav-open') && !header.contains(event.target)) {
        setOpen(false);
      }
    });

    window.addEventListener('resize', () => {
      if (window.innerWidth > 900 && header.classList.contains('nav-open')) setOpen(false);
    }, { passive: true });

    const onScroll = () => header.classList.toggle('is-scrolled', window.scrollY > 8);
    onScroll();
    window.addEventListener('scroll', onScroll, { passive: true });
  }

  /* ---------- Scroll spy for the primary navigation ---------- */

  function initScrollSpy() {
    const links = Array.from(document.querySelectorAll('.primary-nav a[href^="#"]'));
    if (!links.length || !('IntersectionObserver' in window)) return;

    const sections = new Map();
    links.forEach((link) => {
      const section = document.querySelector(link.getAttribute('href'));
      if (section) sections.set(section, link);
    });
    if (!sections.size) return;

    const ratios = new Map();
    const setActive = () => {
      let bestSection = null;
      let bestRatio = 0;
      ratios.forEach((ratio, section) => {
        if (ratio > bestRatio) {
          bestRatio = ratio;
          bestSection = section;
        }
      });
      links.forEach((link) => {
        const active = bestSection !== null && sections.get(bestSection) === link;
        link.classList.toggle('is-active', active);
        if (active) link.setAttribute('aria-current', 'location');
        else link.removeAttribute('aria-current');
      });
    };

    const observer = new IntersectionObserver((entries) => {
      entries.forEach((entry) => {
        ratios.set(entry.target, entry.isIntersecting ? entry.intersectionRatio : 0);
      });
      setActive();
    }, {
      rootMargin: '-38% 0px -52% 0px',
      threshold: [0, 0.001, 0.01, 0.05, 0.1, 0.25, 0.5, 1]
    });

    sections.forEach((_, section) => {
      ratios.set(section, 0);
      observer.observe(section);
    });
  }

  /* ---------- Clipboard helpers ---------- */

  const copyStatus = document.querySelector('[data-copy-status]');

  async function writeClipboard(text) {
    if (navigator.clipboard && window.isSecureContext) {
      try {
        await navigator.clipboard.writeText(text);
        return true;
      } catch (error) {
        /* Fall through to the legacy path (for example when permission is denied). */
      }
    }
    try {
      const area = document.createElement('textarea');
      area.value = text;
      area.setAttribute('readonly', '');
      area.style.position = 'fixed';
      area.style.top = '0';
      area.style.left = '-9999px';
      document.body.appendChild(area);
      area.select();
      area.setSelectionRange(0, text.length);
      const copied = document.execCommand('copy');
      area.remove();
      return copied;
    } catch (error) {
      return false;
    }
  }

  function announceCopy(button, copied) {
    const label = button.querySelector('.copy-label');
    if (label && !button.dataset.originalLabel) button.dataset.originalLabel = label.textContent;
    if (label) label.textContent = copied ? 'Copied' : 'Try again';
    button.classList.toggle('is-copied', copied);
    if (copyStatus) {
      copyStatus.textContent = '';
      window.setTimeout(() => {
        copyStatus.textContent = copied
          ? 'Copied to clipboard.'
          : 'Copy failed. Select the command and copy it manually.';
      }, 30);
    }
    window.clearTimeout(button.copyResetTimer);
    button.copyResetTimer = window.setTimeout(() => {
      if (label) label.textContent = button.dataset.originalLabel || 'Copy';
      button.classList.remove('is-copied');
    }, 2000);
  }

  function bindCopyButton(button, getText) {
    if (!button) return;
    button.addEventListener('click', async () => {
      const copied = await writeClipboard(getText());
      announceCopy(button, copied);
    });
  }

  function initQuickCopy() {
    document.querySelectorAll('[data-copy]').forEach((button) => {
      bindCopyButton(button, () => button.getAttribute('data-copy') || '');
    });
  }

  /* ---------- Demo theater ---------- */

  function initDemos() {
    const theater = document.querySelector('[data-theater]');
    if (!theater) return;

    const video = document.getElementById('demo-video');
    const panel = document.getElementById('demo-panel');
    const stage = theater.querySelector('.demo-stage');
    const clipList = theater.querySelector('.clip-list');
    const tabs = Array.from(theater.querySelectorAll('[data-clip]'));
    const kindEl = theater.querySelector('[data-demo-kind]');
    const durationEl = theater.querySelector('[data-demo-duration]');
    const formatEl = theater.querySelector('[data-demo-format]');
    const titleEl = theater.querySelector('[data-demo-title]');
    const summaryEl = theater.querySelector('[data-demo-summary]');
    const pointsEl = theater.querySelector('[data-demo-points]');
    if (!video || !panel || !stage || !tabs.length || !titleEl || !summaryEl || !pointsEl) return;

    let currentClip = (tabs.find((tab) => tab.getAttribute('aria-selected') === 'true') || tabs[0]).dataset.clip;

    const syncOrientation = () => {
      if (!clipList) return;
      clipList.setAttribute('aria-orientation', window.matchMedia('(max-width: 900px)').matches ? 'horizontal' : 'vertical');
    };
    syncOrientation();
    window.addEventListener('resize', syncOrientation, { passive: true });

    const selectClip = (clipId, options = {}) => {
      const clip = CLIPS[clipId];
      const tab = tabs.find((item) => item.dataset.clip === clipId);
      if (!clip || !tab) return;

      currentClip = clipId;
      theater.dataset.shape = clip.shape;
      stage.style.setProperty('--poster', `url("${clip.poster}")`);

      tabs.forEach((item) => {
        const selected = item === tab;
        item.setAttribute('aria-selected', String(selected));
        item.tabIndex = selected ? 0 : -1;
      });

      if (kindEl) kindEl.textContent = clip.kind;
      if (durationEl) durationEl.textContent = clip.duration;
      if (formatEl) formatEl.textContent = clip.format;
      titleEl.textContent = clip.title;
      summaryEl.innerHTML = clip.summary;
      pointsEl.innerHTML = clip.points.map((point) => `<li>${point}</li>`).join('');
      panel.setAttribute('aria-labelledby', tab.id);

      video.pause();
      video.poster = clip.poster;
      video.setAttribute('aria-label', `${clip.title} — ${clip.kind.toLowerCase()}`);
      video.querySelectorAll('source').forEach((source) => source.remove());
      video.src = clip.file;
      video.load();

      if (options.focus) {
        tab.focus({ preventScroll: true });
        if (window.matchMedia('(max-width: 900px)').matches) {
          tab.scrollIntoView({
            block: 'nearest',
            inline: 'nearest',
            behavior: prefersReducedMotion.matches ? 'auto' : 'smooth'
          });
        }
      }
    };

    tabs.forEach((tab) => {
      tab.addEventListener('click', () => {
        if (tab.dataset.clip !== currentClip) selectClip(tab.dataset.clip);
      });
    });

    if (clipList) {
      clipList.addEventListener('keydown', (event) => {
        const tab = event.target.closest('[data-clip]');
        if (!tab) return;
        const index = tabs.indexOf(tab);
        let nextIndex = null;

        switch (event.key) {
          case 'ArrowDown':
          case 'ArrowRight':
            nextIndex = (index + 1) % tabs.length;
            break;
          case 'ArrowUp':
          case 'ArrowLeft':
            nextIndex = (index - 1 + tabs.length) % tabs.length;
            break;
          case 'Home':
            nextIndex = 0;
            break;
          case 'End':
            nextIndex = tabs.length - 1;
            break;
          default:
            return;
        }

        event.preventDefault();
        selectClip(tabs[nextIndex].dataset.clip, { focus: true });
      });
    }

    document.querySelectorAll('[data-demo-target]').forEach((link) => {
      link.addEventListener('click', () => {
        const target = link.dataset.demoTarget;
        if (target && CLIPS[target] && target !== currentClip) selectClip(target);
      });
    });
  }

  /* ---------- Install presets ---------- */

  function initInstaller() {
    const buttons = Array.from(document.querySelectorAll('.preset-btn'));
    const codeEl = document.querySelector('#installer-code code');
    const noteEl = document.querySelector('[data-preset-note]');
    const copyButton = document.querySelector('[data-copy-installer]');
    if (!buttons.length || !codeEl) return;

    let currentPreset = 'default';

    const renderPreset = (key) => {
      const preset = PRESETS[key];
      if (!preset) return;
      currentPreset = key;
      buttons.forEach((button) => {
        button.setAttribute('aria-pressed', String(button.dataset.preset === key));
      });
      codeEl.innerHTML = preset.command
        .split('\n')
        .map((line) => `<span class="prompt" aria-hidden="true">$</span> ${escapeHtml(line)}`)
        .join('\n');
      if (noteEl) noteEl.textContent = preset.note;
    };

    buttons.forEach((button) => {
      button.addEventListener('click', () => {
        if (button.dataset.preset !== currentPreset) renderPreset(button.dataset.preset);
      });
    });

    bindCopyButton(copyButton, () => PRESETS[currentPreset].command);
  }

  /* ---------- Screenshot gallery, filters, and lightbox ---------- */

  function initGallery() {
    const gallery = document.querySelector('[data-gallery]');
    const dialog = document.getElementById('lightbox');
    if (!gallery) return;

    const cards = Array.from(gallery.querySelectorAll('.shot-card'));
    const filterButtons = Array.from(document.querySelectorAll('[data-filter]'));
    const statusEl = document.querySelector('[data-gallery-status]');

    const applyFilter = (filter) => {
      let shown = 0;
      cards.forEach((card) => {
        const visible = filter === 'all' || card.dataset.category === filter;
        card.hidden = !visible;
        if (visible) shown += 1;
      });
      filterButtons.forEach((button) => {
        button.setAttribute('aria-pressed', String(button.dataset.filter === filter));
      });
      if (statusEl) statusEl.textContent = `Showing ${shown} of ${cards.length} screenshots`;
    };

    filterButtons.forEach((button) => {
      button.addEventListener('click', () => applyFilter(button.dataset.filter || 'all'));
    });

    if (!dialog || typeof dialog.showModal !== 'function') return;

    const imageEl = document.getElementById('lightbox-image');
    const titleEl = document.getElementById('lightbox-title');
    const descEl = document.getElementById('lightbox-desc');
    const countEl = dialog.querySelector('[data-lb-count]');
    const closeButton = dialog.querySelector('[data-lb-close]');
    const prevButton = dialog.querySelector('[data-lb-prev]');
    const nextButton = dialog.querySelector('[data-lb-next]');
    if (!imageEl || !titleEl || !descEl || !closeButton) return;

    let currentIndex = 0;
    let lastOpener = null;

    const visibleButtons = () => cards
      .filter((card) => !card.hidden)
      .map((card) => card.querySelector('[data-lightbox]'))
      .filter(Boolean);

    const renderLightbox = (index) => {
      const buttons = visibleButtons();
      if (!buttons.length) return;
      currentIndex = (index + buttons.length) % buttons.length;
      const button = buttons[currentIndex];
      imageEl.src = button.dataset.src || '';
      imageEl.alt = button.dataset.alt || '';
      titleEl.textContent = button.dataset.title || 'Screenshot';
      descEl.textContent = button.dataset.caption || '';
      if (countEl) countEl.textContent = `${currentIndex + 1} / ${buttons.length}`;
    };

    const closeLightbox = () => {
      if (dialog.open) dialog.close();
    };

    gallery.addEventListener('click', (event) => {
      const button = event.target.closest('[data-lightbox]');
      if (!button) return;
      lastOpener = button;
      const index = visibleButtons().indexOf(button);
      renderLightbox(index < 0 ? 0 : index);
      dialog.showModal();
      document.body.classList.add('lightbox-open');
      closeButton.focus();
    });

    closeButton.addEventListener('click', closeLightbox);

    if (prevButton) {
      prevButton.addEventListener('click', () => renderLightbox(currentIndex - 1));
    }
    if (nextButton) {
      nextButton.addEventListener('click', () => renderLightbox(currentIndex + 1));
    }

    dialog.addEventListener('keydown', (event) => {
      if (event.key === 'ArrowLeft') {
        event.preventDefault();
        renderLightbox(currentIndex - 1);
      } else if (event.key === 'ArrowRight') {
        event.preventDefault();
        renderLightbox(currentIndex + 1);
      }
    });

    dialog.addEventListener('click', (event) => {
      if (event.target === dialog) closeLightbox();
    });

    dialog.addEventListener('close', () => {
      document.body.classList.remove('lightbox-open');
      const fallback = visibleButtons()[Math.min(currentIndex, visibleButtons().length - 1)];
      if (lastOpener && document.contains(lastOpener) && !lastOpener.closest('[hidden]')) {
        lastOpener.focus();
      } else if (fallback) {
        fallback.focus();
      }
      lastOpener = null;
    });
  }

  function init() {
    initNav();
    initScrollSpy();
    initQuickCopy();
    initDemos();
    initInstaller();
    initGallery();
  }

  if (document.readyState === 'loading') {
    document.addEventListener('DOMContentLoaded', init);
  } else {
    init();
  }
})();
