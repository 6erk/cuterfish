/* Cuterfish website — small, dependency-free interactions. */
(function () {
  "use strict";

  var SHOTS = window.CUTERFISH_SCREENSHOTS || {};
  var RECORDINGS = Array.isArray(window.CUTERFISH_RECORDINGS) ? window.CUTERFISH_RECORDINGS : [];
  var VIDEO_RE = /\.(mp4|webm|ogv|ogg|mov)(\?.*)?$/i;
  var ICON = {
    prev: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M15 18l-6-6 6-6"/></svg>',
    next: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M9 6l6 6-6 6"/></svg>',
    close: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" aria-hidden="true"><path d="M6 6l12 12M18 6L6 18"/></svg>',
    play: '<svg viewBox="0 0 24 24" fill="currentColor" aria-hidden="true"><path d="M8 5.5v13a1 1 0 0 0 1.5.86l11-6.5a1 1 0 0 0 0-1.72l-11-6.5A1 1 0 0 0 8 5.5Z"/></svg>',
    picture: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><rect x="3" y="4" width="18" height="16" rx="3"/><circle cx="8.5" cy="9.5" r="1.6"/><path d="M21 15.5l-5-4.5-5.5 5.5-3-2.5L3 18"/></svg>'
  };

  var carousels = [];

  /* ---------- Sticky navigation ---------- */

  var nav = document.querySelector(".nav");
  var navToggle = document.querySelector(".nav-toggle");
  if (nav) {
    var onScroll = function () {
      nav.classList.toggle("scrolled", window.scrollY > 4);
    };
    window.addEventListener("scroll", onScroll, { passive: true });
    onScroll();
  }
  if (nav && navToggle) {
    navToggle.addEventListener("click", function () {
      var open = nav.classList.toggle("nav-open");
      navToggle.setAttribute("aria-expanded", open ? "true" : "false");
    });
    nav.addEventListener("click", function (event) {
      if (event.target.closest("a") && nav.classList.contains("nav-open")) {
        nav.classList.remove("nav-open");
        navToggle.setAttribute("aria-expanded", "false");
      }
    });
    document.addEventListener("keydown", function (event) {
      if (event.key === "Escape" && nav.classList.contains("nav-open")) {
        nav.classList.remove("nav-open");
        navToggle.setAttribute("aria-expanded", "false");
        navToggle.focus();
      }
    });
  }

  /* ---------- Copy buttons ---------- */

  function copyText(text) {
    if (navigator.clipboard && window.isSecureContext) {
      return navigator.clipboard.writeText(text);
    }
    return new Promise(function (resolve, reject) {
      var area = document.createElement("textarea");
      area.value = text;
      area.setAttribute("readonly", "");
      area.style.position = "fixed";
      area.style.opacity = "0";
      document.body.appendChild(area);
      area.select();
      try {
        document.execCommand("copy") ? resolve() : reject(new Error("copy failed"));
      } catch (error) {
        reject(error);
      } finally {
        document.body.removeChild(area);
      }
    });
  }

  Array.prototype.forEach.call(document.querySelectorAll("[data-copy]"), function (button) {
    var label = button.querySelector(".copy-label");
    var original = label ? label.textContent : "";
    var timer = 0;
    button.addEventListener("click", function () {
      var source = document.querySelector(button.getAttribute("data-copy"));
      var text = source ? source.textContent.trim() : button.getAttribute("data-copy");
      copyText(text).then(function () {
        button.classList.add("copied");
        if (label) label.textContent = "Copied";
        window.clearTimeout(timer);
        timer = window.setTimeout(function () {
          button.classList.remove("copied");
          if (label) label.textContent = original;
        }, 1800);
      }).catch(function () {
        if (label) label.textContent = "Select & copy";
        window.setTimeout(function () {
          if (label) label.textContent = original;
        }, 1800);
      });
    });
  });

  /* ---------- Hero showcase video ---------- */

  var heroVideo = document.querySelector(".hero-main video");
  var heroToggle = document.querySelector(".hero-toggle");
  if (heroVideo && heroToggle) {
    var reducedMotion = typeof window.matchMedia === "function" &&
      window.matchMedia("(prefers-reduced-motion: reduce)").matches;
    var syncHeroToggle = function () {
      var playing = !heroVideo.paused && !heroVideo.ended;
      heroToggle.textContent = playing ? "Pause" : "Play";
      heroToggle.setAttribute("aria-label", playing ? "Pause tiling showcase video" : "Play tiling showcase video");
    };
    heroToggle.hidden = false;
    heroVideo.addEventListener("play", syncHeroToggle);
    heroVideo.addEventListener("pause", syncHeroToggle);
    heroToggle.addEventListener("click", function () {
      if (heroVideo.paused) {
        var attempt = heroVideo.play();
        if (attempt && typeof attempt.catch === "function") attempt.catch(function () {});
      } else {
        heroVideo.pause();
      }
    });
    if (reducedMotion) {
      heroVideo.autoplay = false;
      heroVideo.removeAttribute("autoplay");
      heroVideo.pause();
    }
    syncHeroToggle();
  }

  /* ---------- Lightbox ---------- */

  var lightbox = null;

  function ensureLightbox() {
    if (lightbox) return lightbox;
    lightbox = document.createElement("div");
    lightbox.className = "lightbox";
    lightbox.setAttribute("role", "dialog");
    lightbox.setAttribute("aria-modal", "true");
    lightbox.setAttribute("aria-label", "Media viewer");
    lightbox.hidden = true;
    lightbox.innerHTML =
      '<button class="lightbox-close" type="button" aria-label="Close viewer">' + ICON.close + "</button>" +
      '<button class="lightbox-nav prev" type="button" aria-label="Previous item">' + ICON.prev + "</button>" +
      '<div class="lightbox-stage"><img alt="" hidden><video playsinline controls hidden></video></div>' +
      '<div class="lightbox-caption"></div>' +
      '<button class="lightbox-nav next" type="button" aria-label="Next item">' + ICON.next + "</button>";
    document.body.appendChild(lightbox);

    var state = { items: [], index: 0, opener: null };

    var stage = lightbox.querySelector(".lightbox-stage");
    var img = lightbox.querySelector("img");
    var video = lightbox.querySelector("video");
    var caption = lightbox.querySelector(".lightbox-caption");
    var prev = lightbox.querySelector(".lightbox-nav.prev");
    var next = lightbox.querySelector(".lightbox-nav.next");
    var close = lightbox.querySelector(".lightbox-close");

    function stopVideo() {
      if (!video.hidden) {
        video.pause();
        video.removeAttribute("src");
        video.removeAttribute("poster");
        video.load();
      }
    }

    function render() {
      var item = state.items[state.index];
      if (!item) return;
      stopVideo();
      if (item.type === "video") {
        img.hidden = true;
        img.removeAttribute("src");
        img.alt = "";
        video.hidden = false;
        video.poster = item.poster || "";
        video.src = item.src;
        video.muted = false;
        var attempt = video.play();
        if (attempt && typeof attempt.catch === "function") attempt.catch(function () {});
      } else {
        video.hidden = true;
        img.hidden = false;
        img.src = item.src;
        img.alt = item.alt || "";
      }
      caption.textContent = item.caption || "";
      caption.hidden = !item.caption;
      var many = state.items.length > 1;
      prev.hidden = !many;
      next.hidden = !many;
      lightbox.setAttribute("aria-label", (item.title || "Media") + " — " +
        (item.type === "video" ? "recording" : "image") + " " +
        (state.index + 1) + " of " + state.items.length);
    }

    function closeBox() {
      lightbox.hidden = true;
      stopVideo();
      img.removeAttribute("src");
      document.documentElement.style.overflow = "";
      if (state.opener && typeof state.opener.focus === "function") state.opener.focus();
      carousels.forEach(function (carousel) { carousel.refresh(); });
    }

    function step(delta) {
      if (!state.items.length) return;
      state.index = (state.index + delta + state.items.length) % state.items.length;
      render();
    }

    prev.addEventListener("click", function () { step(-1); });
    next.addEventListener("click", function () { step(1); });
    close.addEventListener("click", closeBox);
    lightbox.addEventListener("click", function (event) {
      if (event.target === lightbox || event.target === stage) closeBox();
    });
    video.addEventListener("ended", function () {
      if (state.items.length > 1) step(1);
    });
    document.addEventListener("keydown", function (event) {
      if (lightbox.hidden) return;
      if (event.key === "Escape") { event.preventDefault(); closeBox(); }
      else if (event.key === "ArrowLeft") { event.preventDefault(); step(-1); }
      else if (event.key === "ArrowRight") { event.preventDefault(); step(1); }
      else if (event.key === "Tab") {
        var focusable = [close, prev, next].filter(function (el) { return !el.hidden; });
        if (!focusable.length) return;
        var first = focusable[0];
        var last = focusable[focusable.length - 1];
        if (event.shiftKey && document.activeElement === first) { event.preventDefault(); last.focus(); }
        else if (!event.shiftKey && document.activeElement === last) { event.preventDefault(); first.focus(); }
      }
    });

    lightbox.open = function (items, index, opener) {
      state.items = items;
      state.index = index;
      state.opener = opener || null;
      lightbox.hidden = false;
      document.documentElement.style.overflow = "hidden";
      carousels.forEach(function (carousel) { carousel.pause(); });
      render();
      close.focus();
    };
    return lightbox;
  }

  /* ---------- Carousels ---------- */

  function isVideo(src) {
    return VIDEO_RE.test(src || "");
  }

  function normalize(entry) {
    if (typeof entry === "string") return { src: entry };
    if (entry && typeof entry.src === "string") {
      return {
        src: entry.src,
        poster: entry.poster || "",
        caption: entry.caption || ""
      };
    }
    return null;
  }

  function initCarousel(carousel) {
    var slug = carousel.getAttribute("data-slug");
    var card = carousel.closest(".feature-card");
    var titleNode = card ? card.querySelector("h4") : null;
    var title = titleNode ? titleNode.textContent.trim() : "Cuterfish";
    var raw = Array.isArray(SHOTS[slug]) ? SHOTS[slug] : [];
    var entries = raw.map(normalize).filter(Boolean).map(function (entry, i) {
      var video = isVideo(entry.src);
      return {
        src: "screenshots/" + entry.src,
        poster: entry.poster ? "screenshots/" + entry.poster : "",
        caption: entry.caption || "",
        type: video ? "video" : "image",
        alt: title + " — " + (video ? "recording " : "screenshot ") + (i + 1),
        title: title,
        broken: false
      };
    });

    var stage = carousel.querySelector(".carousel-stage");
    if (!stage) return;
    stage.innerHTML = "";

    if (!entries.length) {
      showPlaceholder(carousel, stage, slug);
      return;
    }

    var slides = [];

    entries.forEach(function (entry, i) {
      var figure = document.createElement("figure");
      figure.className = "carousel-slide" + (entry.type === "video" ? " is-video" : "");
      var media;
      if (entry.type === "video") {
        media = document.createElement("video");
        media.muted = true;
        media.defaultMuted = true;
        media.loop = true;
        media.playsInline = true;
        media.setAttribute("playsinline", "");
        media.setAttribute("muted", "");
        media.preload = "metadata";
        media.src = entry.src;
        media.addEventListener("canplay", syncPlayback);
        if (entry.poster) media.poster = entry.poster;
        media.tabIndex = -1;
        media.setAttribute("aria-label", entry.alt);
        entry.video = media;
        var badge = document.createElement("span");
        badge.className = "carousel-badge";
        badge.innerHTML = ICON.play + "<span>Recording</span>";
        figure.appendChild(badge);
      } else {
        media = document.createElement("img");
        media.src = entry.src;
        media.alt = entry.alt;
        media.loading = i === 0 ? "eager" : "lazy";
        media.decoding = "async";
        media.draggable = false;
        entry.img = media;
      }
      figure.appendChild(media);
      stage.appendChild(figure);
      entry.figure = figure;
      entry.media = media;
      slides.push(media);
    });

    var prev = document.createElement("button");
    prev.type = "button";
    prev.className = "carousel-btn prev";
    prev.setAttribute("aria-label", "Previous item");
    prev.innerHTML = ICON.prev;
    var next = document.createElement("button");
    next.type = "button";
    next.className = "carousel-btn next";
    next.setAttribute("aria-label", "Next item");
    next.innerHTML = ICON.next;
    var count = document.createElement("span");
    count.className = "carousel-count";
    count.setAttribute("aria-live", "polite");
    var dots = document.createElement("div");
    dots.className = "carousel-dots";
    dots.setAttribute("role", "tablist");
    dots.setAttribute("aria-label", title + " media");
    var caption = document.createElement("figcaption");
    caption.className = "carousel-caption";
    caption.hidden = true;

    stage.appendChild(prev);
    stage.appendChild(next);
    stage.appendChild(count);
    stage.appendChild(dots);
    carousel.appendChild(caption);

    var current = 0;
    var inView = true;
    var paused = false;

    function valid() {
      return entries.filter(function (entry) { return !entry.broken; });
    }

    function pause() {
      paused = true;
      syncPlayback();
    }

    function refresh() {
      paused = false;
      syncPlayback();
    }

    function syncPlayback() {
      var items = valid();
      var active = items[current];
      entries.forEach(function (entry) {
        if (!entry.video) return;
        if (entry === active && inView && !paused && !document.hidden) {
          entry.video.muted = true;
          entry.video.defaultMuted = true;
          var attempt = entry.video.play();
          if (attempt && typeof attempt.catch === "function") attempt.catch(function () {});
        } else if (!entry.video.paused) {
          entry.video.pause();
        }
      });
    }

    function render() {
      var items = valid();
      if (!items.length) {
        showPlaceholder(carousel, stage, slug, "Screenshots not found — add them to screenshots/" + slug + "/ and update screenshots/manifest.js.");
        return;
      }
      if (current >= items.length) current = 0;
      entries.forEach(function (entry) {
        entry.figure.classList.remove("is-active");
        entry.figure.hidden = entry.broken;
        if (entry.video) entry.video.pause();
      });
      var active = items[current];
      active.figure.hidden = false;
      // Force a reflow so the fade-in transition plays when stepping.
      void active.figure.offsetWidth;
      active.figure.classList.add("is-active");
      count.textContent = (current + 1) + " / " + items.length;
      caption.textContent = active.caption || "";
      caption.hidden = !active.caption;
      Array.prototype.forEach.call(dots.children, function (dot, i) {
        var on = i === current;
        dot.classList.toggle("is-active", on);
        dot.setAttribute("aria-selected", on ? "true" : "false");
        dot.tabIndex = on ? 0 : -1;
      });
      carousel.setAttribute("data-count", String(items.length));
      syncPlayback();
    }

    function buildDots() {
      dots.innerHTML = "";
      var items = valid();
      items.forEach(function (item, i) {
        var dot = document.createElement("button");
        dot.type = "button";
        dot.className = "carousel-dot" + (item.type === "video" ? " is-video" : "");
        dot.setAttribute("role", "tab");
        dot.setAttribute("aria-label", (item.type === "video" ? "Recording " : "Screenshot ") + (i + 1) + " of " + items.length);
        dot.addEventListener("click", function () {
          current = i;
          render();
        });
        dots.appendChild(dot);
      });
    }

    function step(delta) {
      var items = valid();
      if (items.length < 2) return;
      current = (current + delta + items.length) % items.length;
      render();
    }

    function markBroken(entry) {
      if (entry.broken) return;
      entry.broken = true;
      var items = valid();
      if (!items.length) {
        showPlaceholder(carousel, stage, slug, "Screenshots not found — add " + (entries.length === 1 ? "this file" : "these files") + " to screenshots/" + slug + "/ and update screenshots/manifest.js.");
        return;
      }
      var before = current;
      current = Math.min(entries.indexOf(entry), items.length - 1);
      buildDots();
      if (before <= current) current = Math.min(current, items.length - 1);
      render();
    }

    entries.forEach(function (entry) {
      entry.media.addEventListener("error", function () { markBroken(entry); });
      if (entry.type === "video") {
        // Some browsers report the error on the source element only.
        entry.media.addEventListener("stalled", function () {
          if (entry.media.readyState === 0 && entry.media.networkState === 3) markBroken(entry);
        });
      }
      entry.figure.addEventListener("click", function (event) {
        if (event.target.closest(".carousel-btn")) return;
        var items = valid();
        var at = items.indexOf(entry);
        if (at < 0) return;
        ensureLightbox().open(items.map(function (item) {
          return {
            src: item.src,
            poster: item.poster,
            type: item.type,
            alt: item.alt,
            caption: item.caption,
            title: item.title
          };
        }), at, entry.figure);
      });
    });

    prev.addEventListener("click", function (event) { event.stopPropagation(); step(-1); });
    next.addEventListener("click", function (event) { event.stopPropagation(); step(1); });

    carousel.tabIndex = 0;
    carousel.setAttribute("role", "group");
    carousel.setAttribute("aria-roledescription", "carousel");
    carousel.setAttribute("aria-label", title + " media");
    carousel.addEventListener("keydown", function (event) {
      if (event.key === "ArrowLeft") { event.preventDefault(); step(-1); }
      else if (event.key === "ArrowRight") { event.preventDefault(); step(1); }
      else if (event.key === "Home") { event.preventDefault(); current = 0; render(); }
      else if (event.key === "End") { event.preventDefault(); current = valid().length - 1; render(); }
    });

    if (typeof IntersectionObserver === "function") {
      var observer = new IntersectionObserver(function (records) {
        records.forEach(function (record) {
          inView = record.isIntersecting;
          syncPlayback();
        });
      }, { threshold: 0.2 });
      observer.observe(stage);
    }
    document.addEventListener("visibilitychange", syncPlayback);

    /* Touch swipe */
    var touchX = 0;
    var touchY = 0;
    var touching = false;
    stage.addEventListener("touchstart", function (event) {
      if (event.touches.length !== 1) return;
      touching = true;
      touchX = event.touches[0].clientX;
      touchY = event.touches[0].clientY;
    }, { passive: true });
    stage.addEventListener("touchend", function (event) {
      if (!touching) return;
      touching = false;
      var touch = event.changedTouches[0];
      var dx = touch.clientX - touchX;
      var dy = touch.clientY - touchY;
      if (Math.abs(dx) > 42 && Math.abs(dx) > Math.abs(dy) * 1.4) {
        step(dx < 0 ? 1 : -1);
      }
    }, { passive: true });

    carousels.push({ pause: pause, refresh: refresh });

    buildDots();
    render();
  }

  function showPlaceholder(carousel, stage, slug, message) {
    Array.prototype.forEach.call(carousel.querySelectorAll(".carousel-btn, .carousel-dots, .carousel-count, .carousel-slide, .carousel-caption, .carousel-placeholder, .carousel-badge"), function (node) {
      node.remove();
    });
    Array.prototype.forEach.call(stage.querySelectorAll(".carousel-btn, .carousel-dots, .carousel-count, .carousel-slide, .carousel-placeholder"), function (node) {
      node.remove();
    });
    var box = document.createElement("div");
    box.className = "carousel-placeholder";
    var title = carousel.closest(".feature-card");
    var name = title ? title.querySelector("h4").textContent.trim() : slug;
    box.innerHTML =
      ICON.picture +
      "<div><strong>" + escapeHtml(message ? "Media coming soon" : "Add " + name + " media") + "</strong>" +
      escapeHtml(message || "Add screenshots or a short recording for this feature.") +
      "<br><code>website/screenshots/" + escapeHtml(slug) + "/</code></div>";
    stage.appendChild(box);
    carousel.setAttribute("data-count", "0");
  }

  function escapeHtml(value) {
    return String(value).replace(/[&<>"']/g, function (ch) {
      return ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[ch];
    });
  }

  /* ---------- Website edits (website/edits.js) ---------- */

  // Applies window.CUTERFISH_EDITS: card/qol text, hidden tiles and recording captions.
  // Keys may use the short form ("feature-dock", "feature-dock:desc", "qol-9:title",
  // "rec:menu-bar/x.mp4:caption") or the prefixed form ("card:feature-dock:desc",
  // "qol:qol-9", "section:recordings").
  (function applyEdits() {
    var edits = window.CUTERFISH_EDITS;
    if (!edits || typeof edits !== "object") return;

    var text = {};
    Object.keys(edits.text || {}).forEach(function (key) {
      var norm = String(key).replace(/^(card|qol|section|repo):/, "");
      var value = edits.text[key];
      if (value === undefined || value === null) return;
      text[norm] = String(value);
    });
    function textFor(id, field) {
      var key = id + ":" + field;
      return Object.prototype.hasOwnProperty.call(text, key) ? text[key] : undefined;
    }

    var hidden = {};
    (edits.hide || []).forEach(function (key) {
      hidden[String(key).replace(/^(card|qol|section|repo):/, "")] = true;
    });
    (edits.unhide || []).forEach(function (key) {
      delete hidden[String(key).replace(/^(card|qol|section|repo):/, "")];
    });
    function isHidden(id) {
      return hidden[id] === true;
    }

    function hideElement(el) {
      el.hidden = true;
      el.style.display = "none";
    }

    function setPoints(list, value) {
      list.innerHTML = "";
      String(value).split("\n").forEach(function (line) {
        if (!line.trim()) return;
        var li = document.createElement("li");
        li.textContent = line.trim();
        list.appendChild(li);
      });
    }

    Array.prototype.forEach.call(document.querySelectorAll(".feature-card"), function (card) {
      var id = card.id;
      if (!id) return;
      var title = textFor(id, "title");
      if (title !== undefined) {
        var titleEl = card.querySelector(".feature-top h4") || card.querySelector("h4");
        if (titleEl) titleEl.textContent = title;
      }
      var desc = textFor(id, "desc");
      if (desc !== undefined) {
        var descEl = card.querySelector(".feature-desc");
        if (descEl) descEl.textContent = desc;
      }
      var points = textFor(id, "points");
      if (points !== undefined) {
        var pointsEl = card.querySelector(".feature-points");
        if (pointsEl) setPoints(pointsEl, points);
      }
      if (isHidden(id)) hideElement(card);
    });

    Array.prototype.forEach.call(document.querySelectorAll(".qol-item"), function (item, i) {
      var id = item.id || ("qol-" + (i + 1));
      var title = textFor(id, "title");
      if (title !== undefined) {
        var h = item.querySelector("h3");
        if (h) h.textContent = title;
      }
      var desc = textFor(id, "desc");
      if (desc !== undefined) {
        var p = item.querySelector("p");
        if (p) p.textContent = desc;
      }
      if (isHidden(id)) hideElement(item);
    });

    Object.keys(SHOTS).forEach(function (slug) {
      var entries = SHOTS[slug];
      if (!Array.isArray(entries)) return;
      entries.forEach(function (entry) {
        if (!entry || typeof entry !== "object" || typeof entry.src !== "string") return;
        var caption = textFor("rec:" + entry.src, "caption");
        if (caption !== undefined) entry.caption = caption;
        var tab = textFor("rec:" + entry.src, "tab");
        if (tab !== undefined) entry.tab = tab;
        if (isHidden("rec:" + entry.src)) entry.hidden = true;
      });
    });
    RECORDINGS.forEach(function (rec) {
      if (!rec || typeof rec.src !== "string") return;
      var caption = textFor("rec:" + rec.src, "caption");
      if (caption !== undefined) rec.caption = caption;
      var tab = textFor("rec:" + rec.src, "tab");
      if (tab !== undefined) rec.tab = tab;
      if (isHidden("rec:" + rec.src)) rec.hidden = true;
    });
  })();

  Array.prototype.forEach.call(document.querySelectorAll(".carousel"), initCarousel);

  /* ---------- "In motion" recording gallery ---------- */

  var motion = document.querySelector(".motion");
  if (motion) {
    var tabs = motion.querySelector(".motion-tabs");
    var motionStage = motion.querySelector(".motion-stage");
    var motionVideo = motion.querySelector(".motion-video");
    var motionCaption = motion.querySelector(".motion-caption");
    var motionCount = motion.querySelector(".motion-count");
    var motionList = [];
    var motionCurrent = 0;
    var motionVisible = true;

    function playMotion() {
      if (!motionVideo) return;
      var lightboxOpen = lightbox && !lightbox.hidden;
      if (motionVisible && !document.hidden && !lightboxOpen) {
        motionVideo.muted = true;
        motionVideo.defaultMuted = true;
        var attempt = motionVideo.play();
        if (attempt && typeof attempt.catch === "function") attempt.catch(function () {});
      }
    }

    if (motionVideo) motionVideo.addEventListener("canplay", playMotion);

    function selectMotion(index, autoplay) {
      if (!tabs || !motionVideo || !motionList.length) return;
      motionCurrent = ((index % motionList.length) + motionList.length) % motionList.length;
      var item = motionList[motionCurrent];
      Array.prototype.forEach.call(tabs.children, function (tab, i) {
        var on = i === motionCurrent;
        tab.classList.toggle("is-active", on);
        tab.setAttribute("aria-selected", on ? "true" : "false");
        tab.tabIndex = on ? 0 : -1;
      });
      motionVideo.pause();
      motionVideo.poster = item.poster ? "screenshots/" + item.poster : "";
      motionVideo.src = "screenshots/" + item.src;
      motionVideo.load();
      if (motionCaption) {
        motionCaption.textContent = item.caption || "";
        motionCaption.hidden = !item.caption;
      }
      if (motionCount) motionCount.textContent = (motionCurrent + 1) + " / " + motionList.length;
      if (autoplay && motionVisible && !document.hidden) playMotion();
    }

    // Build the tabs from the recordings that edits.js does not hide.
    function renderMotion() {
      if (!tabs) return;
      var keep = motionList[motionCurrent] ? motionList[motionCurrent].src : null;
      tabs.innerHTML = "";
      motionList = RECORDINGS.filter(function (item) { return !item.hidden; });
      if (!motionList.length) {
        motion.hidden = true;
        if (motionVideo) motionVideo.pause();
        return;
      }
      motion.hidden = false;
      motionList.forEach(function (item, i) {
        var tab = document.createElement("button");
        tab.type = "button";
        tab.className = "motion-tab";
        tab.setAttribute("role", "tab");
        tab.setAttribute("aria-selected", "false");
        tab.textContent = item.tab || ("Recording " + (i + 1));
        tab.addEventListener("click", function () { selectMotion(i, true); });
        tabs.appendChild(tab);
      });
      var index = 0;
      motionList.forEach(function (item, i) { if (item.src === keep) index = i; });
      selectMotion(index, true);
    }
    window.CUTERFISH_REFRESH_GALLERY = renderMotion;
    renderMotion();

    var motionPrev = motion.querySelector(".motion-btn.prev");
    var motionNext = motion.querySelector(".motion-btn.next");
    if (motionPrev) motionPrev.addEventListener("click", function () { selectMotion(motionCurrent - 1, true); });
    if (motionNext) motionNext.addEventListener("click", function () { selectMotion(motionCurrent + 1, true); });

    var openMotion = motion.querySelector(".motion-open");
    if (openMotion) {
      openMotion.addEventListener("click", function () {
        var item = motionList[motionCurrent];
        if (!item) return;
        ensureLightbox().open(motionList.map(function (rec) {
          return {
            src: "screenshots/" + rec.src,
            poster: rec.poster ? "screenshots/" + rec.poster : "",
            type: "video",
            caption: rec.caption || "",
            title: rec.tab || "Recording"
          };
        }), motionCurrent, openMotion);
      });
    }

    if (typeof IntersectionObserver === "function" && motionStage) {
      var motionObserver = new IntersectionObserver(function (records) {
        records.forEach(function (record) {
          motionVisible = record.isIntersecting;
          if (!motionVisible && motionVideo) motionVideo.pause();
          else playMotion();
        });
      }, { threshold: 0.25 });
      motionObserver.observe(motionStage);
    }

    document.addEventListener("visibilitychange", function () {
      if (!motionVideo) return;
      if (document.hidden) motionVideo.pause();
      else playMotion();
    });
  }

  /* ---------- Footer year ---------- */

  Array.prototype.forEach.call(document.querySelectorAll("[data-year]"), function (node) {
    node.textContent = String(new Date().getFullYear());
  });
})();
