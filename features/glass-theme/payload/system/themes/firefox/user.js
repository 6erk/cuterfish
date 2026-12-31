// Cutefish Enhancements: Firefox tuning and theme (managed block).
// These preferences are conservative. Remove this block and restart Firefox
// to return to the old behaviour. Profile data and the Firefox account stay.

// --- Cutefish theme -------------------------------------------------------
user_pref("toolkit.legacyUserProfileCustomizations.stylesheets", true);
// Keep tabs in Firefox's own top bar (no extra system titlebar). userChrome.css
// draws the existing window buttons in place as Cutefish monochrome circles.
user_pref("browser.tabs.drawInTitlebar", true);
user_pref("browser.tabs.inTitlebar", 1);
user_pref("browser.compactmode.show", true);
// Follow the Cutefish light/dark setting live through the system theme
// (XDG desktop portal color-scheme). Do not pin 0/1 or ui.systemUsesDarkTheme
// here: that stops Firefox from switching with the desktop while it runs.
user_pref("browser.theme.toolbar-theme", 2);
user_pref("browser.theme.content-theme", 2);
user_pref("layout.css.prefers-color-scheme.content-override", 2);
user_pref("widget.non-native-theme.enabled", true);
user_pref("ui.useStandinsForNativeColors", true);

// --- Memory and startup on a low-RAM laptop -------------------------------
// Fewer content processes than the default 8 keeps idle RAM low while still
// giving pages, extensions and the UI their own processes.
user_pref("dom.ipc.processCount", 4);
user_pref("dom.ipc.processCount.extension", 1);
user_pref("dom.ipc.processCount.file", 1);
user_pref("dom.ipc.processPrelaunch.enabled", false);
// Unload background tabs when the system reports memory pressure.
user_pref("browser.tabs.unloadOnLowMemory", true);
// Keep the memory cache bounded and the session file written less often.
user_pref("browser.cache.memory.capacity", 131072);
user_pref("browser.cache.disk.capacity", 204800);
user_pref("browser.sessionstore.interval", 30000);
// Restore background tabs only when they are selected.
user_pref("browser.sessionstore.restore_on_demand", true);
user_pref("browser.sessionstore.restore_pinned_tabs_on_demand", true);
// Smooth touchpad scrolling with kinetic physics.
user_pref("general.smoothScroll.msdPhysics.enabled", true);
