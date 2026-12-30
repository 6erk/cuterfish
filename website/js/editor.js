/*
 * Cuterfish website editor.
 *
 * Open the site with ?edit (index.html?edit) or press Ctrl+Shift+E.
 *
 * - Change the title, short description and detail lines of any card.
 * - Clear "Show" to remove a tile, section or recording; tick it again to get it back.
 * - "Download edits.js" (or "Copy edits.js") saves your changes as website/edits.js.
 *   index.html loads edits.js, so the changes apply for every visitor.
 * - Changes also stay in this browser (localStorage) and show at once.
 * - "Reset all" removes the changes made in this browser (edits.js is used again).
 */
(function () {
  "use strict";
  var KEY = "cuterfish-site-edits-v1";
  var FILE = window.CUTERFISH_EDITS || {};
  var RECORDS = window.CUTERFISH_RECORDINGS || [];
  var edits = null;
  var button = null;

  function clone(o) { return JSON.parse(JSON.stringify(o || {})); }

  function load() {
    try { edits = JSON.parse(localStorage.getItem(KEY)) || {}; } catch (e) { edits = {}; }
    if (!edits.text) edits.text = {};
    if (!edits.hide) edits.hide = [];
    if (!edits.unhide) edits.unhide = [];
  }
  function save() { try { localStorage.setItem(KEY, JSON.stringify(edits)); } catch (e) {} }

  // Hidden if the browser says hide, or if edits.js hides it and the browser did not unhide it.
  function isHidden(id) {
    if (edits.hide.indexOf(id) >= 0) return true;
    if (edits.unhide.indexOf(id) >= 0) return false;
    return (FILE.hide || []).indexOf(id) >= 0;
  }
  function textValue(id) {
    if (id in edits.text) return edits.text[id];
    if (FILE.text && id in FILE.text) return FILE.text[id];
    return undefined;
  }

  function esc(s) { return String(s).replace(/[&<>"]/g, function (c) { return { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c]; }); }
  function toText(h) { var d = document.createElement("div"); d.innerHTML = h || ""; return d.textContent.replace(/\s+/g, " ").trim(); }

  // Everything on the page the editor can change, in page order.
  function items() {
    var out = [];
    function add(el, group, id, titleEl, els) {
      if (!titleEl && !els.length) return;
      var fields = [];
      if (titleEl) fields.push({ id: id + ":title", label: "Title", value: toText(titleEl.innerHTML), dom: titleEl, apply: function (v) { titleEl.textContent = v; } });
      els.forEach(function (e) {
        if (!e.el) return;
        fields.push({
          id: id + ":" + e.key, label: e.label, value: toText(e.el.innerHTML), dom: e.el, multiline: e.lines > 1,
          lines: e.lines,
          apply: e.li
            ? function (v) { e.el.innerHTML = ""; v.split("\n").forEach(function (line, i) { var li = document.createElement("li"); li.textContent = line.trim(); if (!line.trim()) return; if (e.keepIcon && i === 0 && e.el.getAttribute("data-icon")) li.setAttribute("data-icon", e.el.getAttribute("data-icon")); e.el.appendChild(li); }); }
            : function (v) { e.el.innerHTML = esc(v); }
        });
      });
      out.push({ id: id, el: el, group: group, name: toText(titleEl ? titleEl.innerHTML : "") || id, fields: fields });
    }
    Array.prototype.forEach.call(document.querySelectorAll(".feature-card"), function (el) {
      var ul = el.querySelector(".feature-points");
      add(el, "Feature cards", el.id, el.querySelector("h4"), [
        { key: "desc", el: el.querySelector(".feature-desc"), label: "Short description", lines: 3 },
        ul ? { key: "points", el: ul, label: "Detail lines (one per line)", lines: ul.children.length || 2 } : null
      ].filter(Boolean));
    });
    Array.prototype.forEach.call(document.querySelectorAll(".qol-item"), function (el, i) {
      add(el, "Quality of life", el.id || "qol-" + (i + 1), el.querySelector("h3"), [
        { key: "desc", el: el.querySelector("p"), label: "Text", lines: 3 }
      ]);
    });
    Array.prototype.forEach.call(document.querySelectorAll(".repo-card"), function (el, i) {
      add(el, "Repository links", el.id || "repo-" + (i + 1), el.querySelector("h3, strong"), [
        { key: "desc", el: el.querySelector("p"), label: "Text", lines: 2 }
      ]);
    });
    return out;
  }

  function sections() {
    return Array.prototype.map.call(document.querySelectorAll("body > header, body > footer, body > section, body > main > section, main > section"), function (el) {
      var h = el.querySelector("h1, h2, h3");
      var key = el.id || el.className.split(" ")[0] || "unnamed";
      return { id: "section:" + key, el: el, name: key + (h ? " — " + toText(h.innerHTML) : "") };
    });
  }
  // The "In motion" gallery recordings. A hidden one is skipped by main.js.
  function recordings() {
    return RECORDS.map(function (r) {
      var src = typeof r === "string" ? r : r.src;
      var rec = typeof r === "string" ? { src: r } : r;
      return {
        id: "rec:" + src, name: rec.tab || src,
        fields: [
          { id: "rec:" + src + ":tab", orig: toText(rec.tab || ""), label: "Tab name", value: toText(rec.tab || ""), apply: function (v) { rec.tab = v; } },
          { id: "rec:" + src + ":caption", orig: toText(rec.caption || ""), label: "Caption", value: toText(rec.caption || ""), multiline: true, apply: function (v) { rec.caption = v; } }
        ]
      };
    });
  }

  function applyText() {
    items().concat(recordings()).forEach(function (it) {
      it.fields.forEach(function (f) {
        var v = textValue(f.id);
        // Remember the text the page had before the editor touched it; along with a
        // changed value it is what editsFile() writes to edits.js.
        if (!("moved" in f)) {
          var dom = f.dom ? toText(f.dom.innerHTML) : null;
          f.moved = dom !== null && dom !== f.value;
          if (!f.moved) f.orig = f.value;
        }
        if (v === undefined) return;
        if (f.moved) { if (v === f.value) return; } else if (v === f.orig) return;
        try { f.apply(v); } catch (e) {}
      });
    });
    // Hidden recordings are skipped by main.js when it builds the gallery.
    RECORDS.forEach(function (r) {
      var rec = typeof r === "string" ? null : r;
      if (rec) rec.hidden = isHidden("rec:" + rec.src);
    });
  }

  function applyHidden() {
    // Undo old hiding first so the page matches the current lists.
    Array.prototype.forEach.call(document.querySelectorAll("[data-cf-hidden]"), function (el) {
      if (!isHidden(el.getAttribute("data-cf-hidden"))) { el.removeAttribute("data-cf-hidden"); el.style.display = ""; }
    });
    items().forEach(function (it) { if (isHidden(it.id)) { it.el.setAttribute("data-cf-hidden", it.id); it.el.style.display = "none"; } });
    sections().forEach(function (s) { if (isHidden(s.id)) { s.el.setAttribute("data-cf-hidden", s.id); s.el.style.display = "none"; } });
  }
  function applyRecordingVisibility() {
    // Undo first, then mark what the gallery should skip.
    RECORDS.forEach(function (r) { if (r && typeof r === "object") r.hidden = false; });
    RECORDS.forEach(function (r) {
      if (r && typeof r === "object" && isHidden("rec:" + r.src)) r.hidden = true;
    });
  }

  function applyAll() {
    applyHidden();
    applyText();
    applyRecordingVisibility();
    if (window.CUTERFISH_REFRESH_GALLERY) window.CUTERFISH_REFRESH_GALLERY();
    var n = Object.keys(edits.text).length + edits.hide.length + edits.unhide.length;
    if (button) button.textContent = "✎ Edit site" + (n ? " (" + n + ")" : "");
  }

  function editsFile() {
    var o = { text: {}, hide: [], unhide: [] };
    // Current value of every edited field, compared with the page as shipped.
    items().concat(recordings()).forEach(function (it) {
      it.fields.forEach(function (f) {
        var v = textValue(f.id);
        if (v !== undefined) o.text[f.id] = v;
      });
    });
    (FILE.hide || []).forEach(function (id) { if (!isHidden(id)) o.unhide.push(id); });
    edits.hide.forEach(function (id) { if (o.hide.indexOf(id) < 0) o.hide.push(id); });
    // Keep order stable so the file is easy to read and diff.
    var sorted = {};
    Object.keys(o.text).sort().forEach(function (k) { sorted[k] = o.text[k]; });
    o.text = sorted;
    return "/* Cuterfish website edits. Made with the website editor (Ctrl+Shift+E). */\n\nwindow.CUTERFISH_EDITS = " +
      JSON.stringify(o, null, 2) + ";\n";
  }

  /* ---------- Editor panel ---------- */

  function openEditor() {
    var old = document.querySelector(".cf-editor");
    if (old) { old.remove(); return; }
    var panel = document.createElement("div");
    panel.className = "cf-editor";
    panel.innerHTML =
      '<div class="cf-editor-box" role="dialog" aria-label="Website editor">' +
        '<div class="cf-editor-head"><strong>Edit website</strong><button type="button" data-close aria-label="Close editor">×</button></div>' +
        '<p class="cf-editor-help">Change any text in a box. Clear the <b>Show</b> box to remove a tile, a section or a recording. Changes show here at once and stay in this browser. ' +
        'Click <b>Download edits.js</b> and put the file in <code>website/edits.js</code> to keep the changes for every visitor.</p>' +
        '<div class="cf-editor-body"></div>' +
        '<div class="cf-editor-foot"><button type="button" data-download>Download edits.js</button><button type="button" data-export>Copy edits.js</button><button type="button" data-reset>Reset browser edits</button></div>' +
      '</div>';
    document.body.appendChild(panel);
    var body = panel.querySelector(".cf-editor-body");

    function addGroup(title) {
      var h = document.createElement("h4"); h.textContent = title; body.appendChild(h);
    }
    function addRow(id, name, fields) {
      var row = document.createElement("fieldset");
      row.className = "cf-row"; row.dataset.id = id;
      var leg = document.createElement("legend");
      var lab = document.createElement("label");
      var cb = document.createElement("input"); cb.type = "checkbox";
      lab.appendChild(cb); lab.appendChild(document.createTextNode(" Show " + name));
      leg.appendChild(lab); row.appendChild(leg);
      cb.checked = !isHidden(id);
      cb.addEventListener("change", function () {
        edits.hide = edits.hide.filter(function (x) { return x !== id; });
        edits.unhide = edits.unhide.filter(function (x) { return x !== id; });
        if (cb.checked) { if ((FILE.hide || []).indexOf(id) >= 0) edits.unhide.push(id); }
        else edits.hide.push(id);
        save(); applyAll();
      });
      (fields || []).forEach(function (f) {
        var label = document.createElement("label"); label.className = "cf-field";
        var span = document.createElement("span"); span.textContent = f.label; label.appendChild(span);
        var inp = f.multiline ? document.createElement("textarea") : document.createElement("input");
        if (!f.multiline) inp.type = "text";
        var cur = textValue(f.id);
        // f.value is the page text as shipped in index.html; f.orig as it was before the editor.
        if (!("orig" in f)) f.orig = f.value;
        inp.value = cur !== undefined ? cur : (f.moved ? f.value : f.orig);
        if (f.multiline) inp.rows = Math.max(2, String(inp.value).split("\n").length);
        inp.addEventListener("input", function () {
          // Going back to the text the page had before the editor clears the edit.
          // Otherwise keep it: edits.js needs the real value even if it equals the
          // shipped text (the page may already show an older edits.js value).
          if (inp.value === f.orig && !f.moved) delete edits.text[f.id]; else edits.text[f.id] = inp.value;
          save(); applyAll();
        });
        label.appendChild(inp); row.appendChild(label);
      });
      body.appendChild(row);
    }

    var last = null;
    items().forEach(function (it) {
      // Fresh element for each group so the heading order stays right.
      if (it.group !== last) { addGroup(it.group); last = it.group; }
      addRow(it.id, it.name, it.fields);
    });
    addGroup("Page sections");
    sections().forEach(function (s) { addRow(s.id, s.name, []); });
    addGroup("Recordings in the “In motion” gallery");
    recordings().forEach(function (r) { addRow(r.id, r.name, r.fields); });

    panel.querySelector("[data-download]").addEventListener("click", function () {
      var a = document.createElement("a");
      a.href = URL.createObjectURL(new Blob([editsFile()], { type: "text/javascript" }));
      a.download = "edits.js"; document.body.appendChild(a); a.click(); a.remove();
    });
    panel.querySelector("[data-export]").addEventListener("click", function () {
      var btn = this; var text = editsFile();
      function done() { btn.textContent = "Copied"; setTimeout(function () { btn.textContent = "Copy edits.js"; }, 1500); }
      if (navigator.clipboard) navigator.clipboard.writeText(text).then(done, function () {});
      else {
        var t = document.createElement("textarea"); t.value = text; document.body.appendChild(t); t.select();
        try { document.execCommand("copy"); done(); } catch (e) {} t.remove();
      }
    });
    panel.querySelector("[data-reset]").addEventListener("click", function () {
      if (!confirm("Remove the edits made in this browser? edits.js (if any) is used again.")) return;
      try { localStorage.removeItem(KEY); } catch (e) {}
      location.reload();
    });
    panel.querySelector("[data-close]").addEventListener("click", function () { panel.remove(); });
    panel.addEventListener("click", function (e) { if (e.target === panel) panel.remove(); });
  }

  // Keep the panel in step when a text edit changes a card title.
  function refreshEditorNames() {
    var panel = document.querySelector(".cf-editor"); if (!panel) return;
    items().forEach(function (it) {
      var row = panel.querySelector('.cf-row[data-id="' + it.id + '"] legend label');
      if (row) row.lastChild.nodeValue = " Show " + it.name;
    });
  }

  function addButton() {
    button = document.createElement("button");
    button.type = "button"; button.className = "cf-edit-btn"; button.textContent = "✎ Edit site";
    button.title = "Edit website text and tiles (Ctrl+Shift+E)";
    button.addEventListener("click", openEditor);
    document.body.appendChild(button);
  }

  document.addEventListener("keydown", function (e) {
    if (e.ctrlKey && e.shiftKey && (e.key === "E" || e.key === "e")) { e.preventDefault(); openEditor(); }
  });
  document.addEventListener("input", function () { applyAll(); refreshEditorNames(); });

  function start() {
    load(); addButton(); applyAll();
    // main.js fills the carousels on DOMContentLoaded; redo the text after it.
    window.setTimeout(applyAll, 0);
    if (/[?&]edit\b/.test(location.search)) openEditor();
  }
  if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", start); else start();
})();
