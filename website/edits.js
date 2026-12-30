/*
 * Cuterfish website edits.
 *
 * This file is loaded by index.html and applies your changes for every
 * visitor. The easiest way to make it: open the site with ?edit, change text
 * or clear "Show" for tiles you want to remove, then click "Download edits.js"
 * and replace this file with the download.
 *
 * The format is plain JavaScript too:
 *
 *   window.CUTERFISH_EDITS = {
 *     "text": {
 *       "card:feature-drop:desc": "New short description for the Drop card.",
 *       "card:feature-drop:title": "New title",
 *       "card:feature-drop:points": "First detail line\nSecond detail line"
 *     },
 *     "hide": ["card:feature-tiling", "qol:qol-4", "section:recordings"],
 *     "unhide": []
 *   };
 *
 * Text keys: "card:<article id>:title", ":desc" (short description of a
 * feature card) and ":points" (its detail lines, one per line). The same
 * ":title" and ":desc" keys work for "qol:<item id>" and "repo:<n>".
 * Hide keys: "card:feature-tiling" (a feature tile), "qol:qol-4" (a quality-of-life
 * tile), "section:recordings" (a whole section), "rec:drop/notification-drag-drop.mp4"
 * (a recording in the "In motion" gallery).
 * "unhide" brings back an item that this file hides.
 */
window.CUTERFISH_EDITS = window.CUTERFISH_EDITS || {};
