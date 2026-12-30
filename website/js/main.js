/* Cuterfish website — small, dependency-free interactions. */
(function () {
  "use strict";

  var SHOTS = window.CUTERFISH_SCREENSHOTS || {};

  var ICON = {
    prev: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M15 18l-6-6 6-6"/></svg>',
    next: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M9 6l6 6-6 6"/></svg>',
    close: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" aria-hidden="true"><path d="M6 6l12 12M18 6L6 18"/></svg>',
    picture: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><rect x="3" y="4" width="18" height="16" rx="3"/><circle cx="8.5" cy="9.5" r="1.6"/><path d="M21 15.5l-5-4.5-5.5 5.5-3-2.5L3 18"/></svg>'
  };

  /* ---------- Mobile navigation ---------- */

  var nav = document.querySelector(".nav");
  var navToggle = document.querySelector(".nav-toggle");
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

  /* ---------- Lightbox ---------- */

  var lightbox = null;

  function ensureLightbox() {
    if (lightbox) return lightbox;
    lightbox = document.createElement("div");
    lightbox.className = "lightbox";
    lightbox.setAttribute("role", "dialog");
    lightbox.setAttribute("aria-modal", "true");
    lightbox.setAttribute("aria-label", "Screenshot viewer");
    lightbox.hidden = true;
    lightbox.innerHTML =
      '<button class="lightbox-close" type="button" aria-label="Close viewer">' + ICON.close + "</button>" +
      '<button class="lightbox-nav prev" type="button" aria-label="Previous screenshot">' + ICON.prev + "</button>" +
      '<img alt="">' +
      '<div class="lightbox-caption"></div>' +
      '<button class="lightbox-nav next" type="button" aria-label="Next screenshot">' + ICON.next + "</button>";
    document.body.appendChild(lightbox);

    var state = { items: [], index: 0, opener: null };

    var img = lightbox.querySelector("img");
    var caption = lightbox.querySelector(".lightbox-caption");
    var prev = lightbox.querySelector(".lightbox-nav.prev");
    var next = lightbox.querySelector(".lightbox-nav.next");
    var close = lightbox.querySelector(".lightbox-close");

    function render() {
      var item = state.items[state.index];
      if (!item) return;
      img.src = item.src;
      img.alt = item.alt || "";
      caption.textContent = item.caption || "";
      caption.hidden = !item.caption;
      var many = state.items.length > 1;
      prev.hidden = !many;
      next.hidden = !many;
      lightbox.setAttribute("aria-label", (item.title || "Screenshot") + " — image " +
        (state.index + 1) + " of " + state.items.length);
    }

    function closeBox() {
      lightbox.hidden = true;
      img.src = "";
      document.documentElement.style.overflow = "";
      if (state.opener && typeof state.opener.focus === "function") state.opener.focus();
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
      if (event.target === lightbox) closeBox();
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
      render();
      close.focus();
    };
    return lightbox;
  }

  /* ---------- Carousels ---------- */

  function normalize(entry) {
    if (typeof entry === "string") return { src: entry };
    if (entry && typeof entry.src === "string") return { src: entry.src, caption: entry.caption || "" };
    return null;
  }

  function initCarousel(carousel) {
    var slug = carousel.getAttribute("data-slug");
    var card = carousel.closest(".feature-card");
    var titleNode = card ? card.querySelector("h4") : null;
    var title = titleNode ? titleNode.textContent.trim() : "Cuterfish";
    var raw = Array.isArray(SHOTS[slug]) ? SHOTS[slug] : [];
    var entries = raw.map(normalize).filter(Boolean).map(function (entry, i) {
      return {
        src: "screenshots/" + entry.src,
        caption: entry.caption || "",
        alt: title + " — screenshot " + (i + 1),
        title: title,
        broken: false
      };
    });

    var stage = carousel.querySelector(".carousel-stage");
    if (!stage) return;
    stage.innerHTML = "";

    if (!entries.length) {
      showPlaceholder(carousel, slug);
      return;
    }

    var slides = entries.map(function (entry, i) {
      var figure = document.createElement("figure");
      figure.className = "carousel-slide";
      var img = document.createElement("img");
      img.src = entry.src;
      img.alt = entry.alt;
      img.loading = i === 0 ? "eager" : "lazy";
      img.decoding = "async";
      img.draggable = false;
      figure.appendChild(img);
      stage.appendChild(figure);
      entry.figure = figure;
      entry.img = img;
      return figure;
    });

    var prev = document.createElement("button");
    prev.type = "button";
    prev.className = "carousel-btn prev";
    prev.setAttribute("aria-label", "Previous screenshot");
    prev.innerHTML = ICON.prev;
    var next = document.createElement("button");
    next.type = "button";
    next.className = "carousel-btn next";
    next.setAttribute("aria-label", "Next screenshot");
    next.innerHTML = ICON.next;
    var count = document.createElement("span");
    count.className = "carousel-count";
    count.setAttribute("aria-live", "polite");
    var dots = document.createElement("div");
    dots.className = "carousel-dots";
    dots.setAttribute("role", "tablist");
    dots.setAttribute("aria-label", title + " screenshots");
    carousel.appendChild(prev);
    carousel.appendChild(next);
    carousel.appendChild(count);
    carousel.appendChild(dots);

    var current = 0;

    function valid() {
      return entries.filter(function (entry) { return !entry.broken; });
    }

    function render() {
      var items = valid();
      if (!items.length) {
        showPlaceholder(carousel, slug, "Screenshots not found — add them to screenshots/" + slug + "/ and update screenshots/manifest.js.");
        return;
      }
      if (current >= items.length) current = 0;
      entries.forEach(function (entry) {
        entry.figure.classList.remove("is-active");
        entry.figure.hidden = entry.broken;
      });
      var active = items[current];
      active.figure.hidden = false;
      active.figure.classList.add("is-active");
      count.textContent = (current + 1) + " / " + items.length;
      Array.prototype.forEach.call(dots.children, function (dot, i) {
        var on = i === current;
        dot.classList.toggle("is-active", on);
        dot.setAttribute("aria-selected", on ? "true" : "false");
        dot.tabIndex = on ? 0 : -1;
      });
      carousel.setAttribute("data-count", String(items.length));
    }

    function buildDots() {
      dots.innerHTML = "";
      var items = valid();
      items.forEach(function (item, i) {
        var dot = document.createElement("button");
        dot.type = "button";
        dot.className = "carousel-dot";
        dot.setAttribute("role", "tab");
        dot.setAttribute("aria-label", "Screenshot " + (i + 1) + " of " + items.length);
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

    entries.forEach(function (entry, index) {
      entry.img.addEventListener("error", function () {
        if (entry.broken) return;
        entry.broken = true;
        var items = valid();
        if (!items.length) {
          showPlaceholder(carousel, slug, "Screenshots not found — add " + (entries.length === 1 ? "this image" : "these images") + " to screenshots/" + slug + "/ and update screenshots/manifest.js.");
          return;
        }
        var before = current;
        current = Math.min(index, items.length - 1);
        buildDots();
        if (before <= current) current = Math.min(current, items.length - 1);
        render();
      });
      entry.img.addEventListener("click", function () {
        var items = valid();
        var at = items.indexOf(entry);
        if (at < 0) return;
        ensureLightbox().open(items.map(function (item) {
          return { src: item.src, alt: item.alt, caption: item.caption, title: item.title };
        }), at, entry.img);
      });
    });

    prev.addEventListener("click", function () { step(-1); });
    next.addEventListener("click", function () { step(1); });

    carousel.tabIndex = 0;
    carousel.setAttribute("role", "group");
    carousel.setAttribute("aria-roledescription", "carousel");
    carousel.setAttribute("aria-label", title + " screenshots");
    carousel.addEventListener("keydown", function (event) {
      if (event.key === "ArrowLeft") { event.preventDefault(); step(-1); }
      else if (event.key === "ArrowRight") { event.preventDefault(); step(1); }
      else if (event.key === "Home") { event.preventDefault(); current = 0; render(); }
      else if (event.key === "End") { event.preventDefault(); current = valid().length - 1; render(); }
    });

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

    buildDots();
    render();
  }

  function showPlaceholder(carousel, slug, message) {
    Array.prototype.forEach.call(carousel.querySelectorAll(".carousel-btn, .carousel-dots, .carousel-count, .carousel-slide"), function (node) {
      node.remove();
    });
    var old = carousel.querySelector(".carousel-placeholder");
    if (old) old.remove();
    var box = document.createElement("div");
    box.className = "carousel-placeholder";
    var title = carousel.closest(".feature-card");
    var name = title ? title.querySelector("h4").textContent.trim() : slug;
    box.innerHTML =
      ICON.picture +
      "<div><strong>" + escapeHtml(message ? "Screenshots coming soon" : "Add " + name + " screenshots") + "</strong>" +
      escapeHtml(message || "Drop images into the site folder below, then list them in the manifest.") +
      "<br><code>website/screenshots/" + escapeHtml(slug) + "/</code></div>";
    carousel.appendChild(box);
    carousel.setAttribute("data-count", "0");
  }

  function escapeHtml(value) {
    return String(value).replace(/[&<>"']/g, function (ch) {
      return ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[ch];
    });
  }

  Array.prototype.forEach.call(document.querySelectorAll(".carousel"), initCarousel);

  /* ---------- Footer year ---------- */

  Array.prototype.forEach.call(document.querySelectorAll("[data-year]"), function (node) {
    node.textContent = String(new Date().getFullYear());
  });
})();
