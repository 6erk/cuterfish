#include "gtksettings.h"

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include "base/file.h"
#include "base/paths.h"
#include "base/settings.h"
#include "base/strings.h"
#include "base/url.h"
#include "common/gsettings_keyfile.h"
#include "log.h"

using namespace cutefish::base;
using namespace cutefish::base::strings;
namespace gsettings = cutefish::core::gsettings;
namespace fs = std::filesystem;

namespace {

// The Cutefish palette (cutefish-toolkit src/ui/theme.cpp): the light and the
// dark surface, text and accent colours every Cutefish app draws with.
struct Palette
{
    const char *bg;
    const char *fg;
    const char *base;
    const char *baseFg;
    const char *alt;
    const char *disabled;
    const char *border;
    const char *headerBg;
    const char *headerFg;
    const char *headerBackdrop;
    const char *headerBorder;
    const char *headerShade;
    const char *sidebarBg;
    const char *sidebarFg;
    const char *sidebarBackdrop;
    const char *sidebarBorder;
    const char *cardBg;
    const char *cardFg;
    const char *cardShade;
    const char *dialogBg;
    const char *dialogFg;
    const char *popoverBg;
    const char *popoverFg;
    const char *popoverShade;
    const char *thumbBg;
    const char *thumbFg;
    const char *shade;
    const char *scrollOutline;
    const char *tooltipBg;
    const char *tooltipFg;
    // GTK 3 helpers for the shared Cutefish stylesheet.
    const char *headerTintTop;
    const char *headerTintBottom;
    const char *plateRim1;
    const char *plateRim2;
    const char *plateRim3;
    const char *plateSheen;
    const char *plateLift;
    const char *plateLine;
    const char *plateGlyph;
    const char *plateGlyphBackdrop;
    const char *plateShadow;
};

const Palette kLight {
    "#f5f6fa",                 // bg
    "#323238",                 // fg
    "#ffffff",                 // base
    "#323238",                 // baseFg
    "#f2f4f5",                 // alt
    "#64646e",                 // disabled
    "rgba(50,50,56,0.13)",     // border
    "#f0f2f7",                 // headerBg
    "#323238",                 // headerFg
    "#f5f6fa",                 // headerBackdrop
    "rgba(50,50,56,0.10)",     // headerBorder
    "rgba(50,50,56,0.08)",     // headerShade
    "#eceef4",                 // sidebarBg
    "#323238",                 // sidebarFg
    "#f1f3f8",                 // sidebarBackdrop
    "rgba(50,50,56,0.08)",     // sidebarBorder
    "#ffffff",                 // cardBg
    "#323238",                 // cardFg
    "rgba(50,50,56,0.10)",     // cardShade
    "#ffffff",                 // dialogBg
    "#323238",                 // dialogFg
    "#ffffff",                 // popoverBg
    "#323238",                 // popoverFg
    "rgba(50,50,56,0.12)",     // popoverShade
    "#e8ebf1",                 // thumbBg
    "#323238",                 // thumbFg
    "rgba(50,50,56,0.10)",     // shade
    "rgba(50,50,56,0.28)",     // scrollOutline
    "#2c2c2d",                 // tooltipBg
    "#ffffff",                 // tooltipFg
    "rgba(50,50,56,0.045)",    // headerTintTop
    "rgba(50,50,56,0.10)",     // headerTintBottom
    "rgba(255,255,255,1)",     // plateRim1
    "rgba(255,255,255,0.5)",   // plateRim2
    "rgba(255,255,255,0.25)",  // plateRim3
    "rgba(255,255,255,0.20)",  // plateSheen
    "rgba(255,255,255,0.32)",  // plateLift
    "rgba(0,0,0,0.30)",        // plateLine
    "rgba(12,12,12,1)",        // plateGlyph
    "rgba(12,12,12,0.72)",     // plateGlyphBackdrop
    "rgba(0,0,0,0.04)",        // plateShadow
};

const Palette kDark {
    "#1c1c1d",                 // bg
    "#ffffff",                 // fg
    "#2c2c2d",                 // base
    "#ffffff",                 // baseFg
    "#3c3c3d",                 // alt
    "#888888",                 // disabled
    "rgba(255,255,255,0.12)",  // border
    "#1c1c1d",                 // headerBg
    "#ffffff",                 // headerFg
    "#1c1c1d",                 // headerBackdrop
    "rgba(0,0,0,0.50)",        // headerBorder
    "rgba(0,0,0,0.45)",        // headerShade
    "#232324",                 // sidebarBg
    "#ffffff",                 // sidebarFg
    "#1e1e1f",                 // sidebarBackdrop
    "rgba(255,255,255,0.07)",  // sidebarBorder
    "#2c2c2d",                 // cardBg
    "#ffffff",                 // cardFg
    "rgba(0,0,0,0.35)",        // cardShade
    "#2c2c2d",                 // dialogBg
    "#ffffff",                 // dialogFg
    "#2c2c2d",                 // popoverBg
    "#ffffff",                 // popoverFg
    "rgba(0,0,0,0.35)",        // popoverShade
    "#3c3c3d",                 // thumbBg
    "#ffffff",                 // thumbFg
    "rgba(0,0,0,0.35)",        // shade
    "rgba(0,0,0,0.50)",        // scrollOutline
    "#3c3c3d",                 // tooltipBg
    "#ffffff",                 // tooltipFg
    "rgba(255,255,255,0.025)", // headerTintTop
    "rgba(255,255,255,0.05)",  // headerTintBottom
    "rgba(255,255,255,0.28)",  // plateRim1
    "rgba(255,255,255,0.14)",  // plateRim2
    "rgba(255,255,255,0.05)",  // plateRim3
    "rgba(255,255,255,0.05)",  // plateSheen
    "rgba(255,255,255,0.08)",  // plateLift
    "rgba(0,0,0,0.33)",        // plateLine
    "rgba(255,255,255,0.85)",  // plateGlyph
    "rgba(255,255,255,0.45)",  // plateGlyphBackdrop
    "rgba(0,0,0,0)",           // plateShadow
};

// The accents, in the order of the Appearance AccentColor setting
// (cutefish-toolkit src/ui/theme.h).
const char *const kAccents[] = {
    "#1a76ff", // blue
    "#ff5c6d", // red
    "#35bf56", // green
    "#8266ff", // purple
    "#ca64ac", // pink
    "#fea042", // orange
    "#4f596b", // grey
};

const char *accentHex(int index)
{
    return kAccents[std::clamp(index, 0, int(std::size(kAccents)) - 1)];
}

// The suffix of the installed Kvantum theme for each accent, in the same
// order as kAccents. The theme generator builds CutefishGlass[Dark] plus one
// copy per accent.
const char *const kAccentSuffixes[] = {"", "Red", "Green", "Purple", "Pink", "Orange", "Grey"};

std::string rgbList(const std::string &hex, double factor = 1.0)
{
    auto channel = [&](size_t at) {
        const int value = std::stoi(hex.substr(at, 2), nullptr, 16);
        return std::clamp(int(value * factor + 0.5), 0, 255);
    };
    return number(channel(1)) + "," + number(channel(3)) + "," + number(channel(5));
}

bool writeIfChanged(const std::string &path, const std::string &text)
{
    if (const auto previous = file::read(path); previous && *previous == text)
        return true;
    std::error_code error;
    fs::create_directories(fs::path(path).parent_path(), error);
    if (!file::writeAtomically(path, text)) {
        CF_WARNING(services::log()) << "Cannot write" << path;
        return false;
    }
    return true;
}

std::string paletteCss(const GtkSettings &gtk)
{
    const Palette &p = gtk.darkMode ? kDark : kLight;
    const std::string accent = accentHex(gtk.accentColor);
    std::string css;
    css += "/* Cutefish palette for GTK 3, GTK 4 and libadwaita apps.\n"
           "   Generated by cutefish-services from the Appearance settings.\n"
           "   Do not edit: it is rewritten when dark mode or the accent changes. */\n\n";

    // GTK 3's named colours.
    css += std::string("@define-color theme_bg_color ") + p.bg + ";\n";
    css += std::string("@define-color theme_fg_color ") + p.fg + ";\n";
    css += std::string("@define-color theme_base_color ") + p.base + ";\n";
    css += std::string("@define-color theme_text_color ") + p.baseFg + ";\n";
    css += std::string("@define-color theme_selected_bg_color ") + accent + ";\n";
    css += "@define-color theme_selected_fg_color #ffffff;\n";
    css += std::string("@define-color insensitive_bg_color ") + p.alt + ";\n";
    css += std::string("@define-color insensitive_fg_color ") + p.disabled + ";\n";
    css += std::string("@define-color insensitive_base_color ") + p.base + ";\n";
    css += std::string("@define-color borders ") + p.border + ";\n";
    css += std::string("@define-color theme_unfocused_bg_color ") + p.bg + ";\n";
    css += std::string("@define-color theme_unfocused_fg_color ") + p.fg + ";\n";
    css += std::string("@define-color theme_unfocused_base_color ") + p.base + ";\n";
    css += std::string("@define-color theme_unfocused_text_color ") + p.baseFg + ";\n";
    css += std::string("@define-color theme_unfocused_selected_bg_color ") + accent + ";\n";
    css += "@define-color theme_unfocused_selected_fg_color #ffffff;\n";
    css += std::string("@define-color unfocused_insensitive_color ") + p.disabled + ";\n";
    css += std::string("@define-color unfocused_borders ") + p.border + ";\n";
    css += std::string("@define-color wm_bg ") + p.headerBg + ";\n";
    css += std::string("@define-color wm_fg ") + p.headerFg + ";\n";
    css += std::string("@define-color wm_title ") + p.headerFg + ";\n";
    css += std::string("@define-color wm_unfocused_title ") + p.disabled + ";\n";

    // Extra colours shared by the Cutefish GTK 3 and GTK 4 stylesheets.
    css += std::string("@define-color cf_header_bg ") + p.headerBg + ";\n";
    css += std::string("@define-color cf_header_fg ") + p.headerFg + ";\n";
    css += std::string("@define-color cf_header_tint_top ") + p.headerTintTop + ";\n";
    css += std::string("@define-color cf_header_tint_bottom ") + p.headerTintBottom + ";\n";
    css += std::string("@define-color cf_header_border ") + p.headerBorder + ";\n";
    css += std::string("@define-color cf_sidebar_bg ") + p.sidebarBg + ";\n";
    css += std::string("@define-color cf_sidebar_fg ") + p.sidebarFg + ";\n";
    css += std::string("@define-color cf_card_bg ") + p.cardBg + ";\n";
    css += std::string("@define-color cf_card_fg ") + p.cardFg + ";\n";
    css += std::string("@define-color cf_border ") + p.border + ";\n";
    css += std::string("@define-color cf_disabled_fg ") + p.disabled + ";\n";
    css += std::string("@define-color cf_tooltip_bg ") + p.tooltipBg + ";\n";
    css += std::string("@define-color cf_tooltip_fg ") + p.tooltipFg + ";\n";
    css += std::string("@define-color cf_plate_rim1 ") + p.plateRim1 + ";\n";
    css += std::string("@define-color cf_plate_rim2 ") + p.plateRim2 + ";\n";
    css += std::string("@define-color cf_plate_rim3 ") + p.plateRim3 + ";\n";
    css += std::string("@define-color cf_plate_sheen ") + p.plateSheen + ";\n";
    css += std::string("@define-color cf_plate_lift ") + p.plateLift + ";\n";
    css += std::string("@define-color cf_plate_line ") + p.plateLine + ";\n";
    css += std::string("@define-color cf_plate_glyph ") + p.plateGlyph + ";\n";
    css += std::string("@define-color cf_plate_glyph_backdrop ") + p.plateGlyphBackdrop + ";\n";
    css += std::string("@define-color cf_plate_shadow ") + p.plateShadow + ";\n";

    // GTK 4 / libadwaita's named colours.
    css += "\n";
    css += "@define-color accent_bg_color " + accent + ";\n";
    css += "@define-color accent_fg_color #ffffff;\n";
    css += "@define-color accent_color " + accent + ";\n";
    css += "@define-color destructive_bg_color #ff5c6d;\n";
    css += "@define-color destructive_fg_color #ffffff;\n";
    css += "@define-color destructive_color #ff5c6d;\n";
    css += "@define-color success_bg_color #35bf56;\n";
    css += "@define-color success_fg_color #ffffff;\n";
    css += "@define-color success_color #35bf56;\n";
    css += "@define-color warning_bg_color #fea042;\n";
    css += "@define-color warning_fg_color #2a1a00;\n";
    css += "@define-color warning_color #fea042;\n";
    css += "@define-color error_bg_color #ff5c6d;\n";
    css += "@define-color error_fg_color #ffffff;\n";
    css += "@define-color error_color #ff5c6d;\n";
    css += std::string("@define-color window_bg_color ") + p.bg + ";\n";
    css += std::string("@define-color window_fg_color ") + p.fg + ";\n";
    css += std::string("@define-color view_bg_color ") + p.base + ";\n";
    css += std::string("@define-color view_fg_color ") + p.baseFg + ";\n";
    css += std::string("@define-color headerbar_bg_color ") + p.headerBg + ";\n";
    css += std::string("@define-color headerbar_fg_color ") + p.headerFg + ";\n";
    css += std::string("@define-color headerbar_border_color ") + p.headerBorder + ";\n";
    css += std::string("@define-color headerbar_backdrop_color ") + p.headerBackdrop + ";\n";
    css += std::string("@define-color headerbar_shade_color ") + p.headerShade + ";\n";
    css += std::string("@define-color headerbar_darker_shade_color ") + p.headerShade + ";\n";
    css += std::string("@define-color sidebar_bg_color ") + p.sidebarBg + ";\n";
    css += std::string("@define-color sidebar_fg_color ") + p.sidebarFg + ";\n";
    css += std::string("@define-color sidebar_backdrop_color ") + p.sidebarBackdrop + ";\n";
    css += std::string("@define-color sidebar_shade_color ") + p.headerShade + ";\n";
    css += std::string("@define-color sidebar_border_color ") + p.sidebarBorder + ";\n";
    css += std::string("@define-color secondary_sidebar_bg_color ") + p.bg + ";\n";
    css += std::string("@define-color secondary_sidebar_fg_color ") + p.fg + ";\n";
    css += std::string("@define-color secondary_sidebar_backdrop_color ") + p.headerBackdrop + ";\n";
    css += std::string("@define-color secondary_sidebar_shade_color ") + p.headerShade + ";\n";
    css += std::string("@define-color secondary_sidebar_border_color ") + p.sidebarBorder + ";\n";
    css += std::string("@define-color card_bg_color ") + p.cardBg + ";\n";
    css += std::string("@define-color card_fg_color ") + p.cardFg + ";\n";
    css += std::string("@define-color card_shade_color ") + p.cardShade + ";\n";
    css += std::string("@define-color dialog_bg_color ") + p.dialogBg + ";\n";
    css += std::string("@define-color dialog_fg_color ") + p.dialogFg + ";\n";
    css += std::string("@define-color popover_bg_color ") + p.popoverBg + ";\n";
    css += std::string("@define-color popover_fg_color ") + p.popoverFg + ";\n";
    css += std::string("@define-color popover_shade_color ") + p.popoverShade + ";\n";
    css += std::string("@define-color thumbnail_bg_color ") + p.thumbBg + ";\n";
    css += std::string("@define-color thumbnail_fg_color ") + p.thumbFg + ";\n";
    css += std::string("@define-color shade_color ") + p.shade + ";\n";
    css += std::string("@define-color scrollbar_outline_color ") + p.scrollOutline + ";\n";
    return css;
}

// Writes the Kvantum theme choice into the plain [General] section that
// Kvantum itself reads. Qt's Settings class calls the general section
// [%General], so writing "General/theme" there left Kvantum on its old theme
// after dark mode or the accent changed. The old [%General] theme line is
// removed as well.
bool writeKvantumTheme(const std::string &path, const std::string &theme)
{
    std::string text;
    if (const auto previous = file::read(path))
        text = *previous;
    struct Section {
        std::string header;
        std::vector<std::string> lines;
    };
    std::vector<Section> sections;
    for (const std::string &line : split(text, '\n')) {
        const std::string_view t = trimmed(line);
        if (t.size() >= 2 && t.front() == '[' && t.back() == ']')
            sections.push_back({std::string(t), {}});
        else if (!sections.empty())
            sections.back().lines.push_back(line);
        else if (!t.empty())
            sections.push_back({"", {line}});
    }
    std::vector<std::string> generalLines;
    for (const Section &section : sections) {
        if (section.header != "[General]")
            continue;
        for (const std::string &line : section.lines) {
            if (!startsWith(trimmed(line), "theme=") && !trimmed(line).empty())
                generalLines.push_back(line);
        }
    }
    std::string out = "[General]\ntheme=" + theme + "\n";
    for (const std::string &line : generalLines)
        out += line + "\n";
    for (const Section &section : sections) {
        if (section.header == "[General]")
            continue;
        std::vector<std::string> lines;
        for (const std::string &line : section.lines) {
            // Kvantum reads the theme from [General]; a theme key under
            // [%General] is only an old wrong copy.
            if (section.header == "[%General]" && startsWith(trimmed(line), "theme="))
                continue;
            lines.push_back(line);
        }
        while (!lines.empty() && trimmed(lines.back()).empty())
            lines.pop_back();
        if (lines.empty())
            continue;
        if (!section.header.empty()) {
            out += '\n';
            out += section.header + '\n';
        }
        for (const std::string &line : lines)
            out += line + '\n';
    }
    std::error_code error;
    fs::create_directories(fs::path(path).parent_path(), error);
    return file::writeAtomically(path, out);
}

// Kvantum and KDE read their own files; keep them in step with the appearance
// settings so Dolphin and other Qt apps follow dark mode and the accent colour.
void writeQtColors(const GtkSettings &gtk)
{
    const std::string config = paths::configHome();

    // Kvantum theme: CutefishGlassDark/CutefishGlass with the accent's theme
    // variant, falling back to the plain theme when an accent copy is missing.
    std::string kvTheme = std::string(gtk.darkMode ? "CutefishGlassDark" : "CutefishGlass")
            + kAccentSuffixes[std::clamp(gtk.accentColor, 0, int(std::size(kAccentSuffixes)) - 1)];
    auto kvInstalled = [](const std::string &name) {
        return fs::exists("/usr/share/Kvantum/" + name + "/" + name + ".kvconfig");
    };
    if (!kvInstalled(kvTheme)) {
        const std::string plain = gtk.darkMode ? "CutefishGlassDark" : "CutefishGlass";
        if (kvInstalled(plain))
            kvTheme = plain;
        else if (kvInstalled("CutefishGlass"))
            kvTheme = "CutefishGlass";
        else
            return;
    }
    if (!writeKvantumTheme(config + "/Kvantum/kvantum.kvconfig", kvTheme))
        CF_WARNING(services::log()) << "Cannot write the Kvantum theme choice";

    const std::string accent = accentHex(gtk.accentColor);
    const std::string selection = rgbList(accent);
    Settings kde(config + "/kdeglobals");
    kde.setValue("KDE/widgetStyle", "kvantum");
    kde.setValue("KDE/ColorScheme", gtk.darkMode ? "CutefishGlassDark" : "CutefishGlass");
    if (!gtk.iconTheme.empty())
        kde.setValue("Icons/Theme", gtk.iconTheme);

    if (gtk.darkMode) {
        kde.setValue("Colors:Window/BackgroundNormal", "28,28,29");
        kde.setValue("Colors:Window/ForegroundNormal", "255,255,255");
        kde.setValue("Colors:Window/BackgroundInactive", "24,24,25");
        kde.setValue("Colors:Window/ForegroundInactive", "160,160,165");
        kde.setValue("Colors:Window/BackgroundAlternate", "60,60,61");
        kde.setValue("Colors:Button/BackgroundNormal", "44,44,45");
        kde.setValue("Colors:Button/ForegroundNormal", "255,255,255");
        kde.setValue("Colors:Button/BackgroundInactive", "36,36,37");
        kde.setValue("Colors:Button/ForegroundInactive", "160,160,165");
        kde.setValue("Colors:Tooltip/BackgroundNormal", "44,44,45");
        kde.setValue("Colors:Tooltip/ForegroundNormal", "255,255,255");
        kde.setValue("WM/activeBackground", "28,28,29");
        kde.setValue("WM/activeForeground", "255,255,255");
        kde.setValue("WM/inactiveBackground", "24,24,25");
        kde.setValue("WM/inactiveForeground", "160,160,165");
    } else {
        kde.setValue("Colors:Window/BackgroundNormal", "245,246,250");
        kde.setValue("Colors:Window/ForegroundNormal", "50,50,56");
        kde.setValue("Colors:Window/BackgroundInactive", "240,242,247");
        kde.setValue("Colors:Window/ForegroundInactive", "100,100,110");
        kde.setValue("Colors:Window/BackgroundAlternate", "242,244,245");
        kde.setValue("Colors:Button/BackgroundNormal", "255,255,255");
        kde.setValue("Colors:Button/ForegroundNormal", "50,50,56");
        kde.setValue("Colors:Button/BackgroundInactive", "240,242,247");
        kde.setValue("Colors:Button/ForegroundInactive", "100,100,110");
        kde.setValue("Colors:Tooltip/BackgroundNormal", "44,44,45");
        kde.setValue("Colors:Tooltip/ForegroundNormal", "255,255,255");
        kde.setValue("WM/activeBackground", "245,246,250");
        kde.setValue("WM/activeForeground", "50,50,56");
        kde.setValue("WM/inactiveBackground", "242,244,245");
        kde.setValue("WM/inactiveForeground", "100,100,110");
    }
    kde.setValue("Colors:Selection/BackgroundNormal", selection);
    kde.setValue("Colors:Selection/ForegroundNormal", "255,255,255");
    kde.setValue("Colors:Selection/BackgroundInactive", rgbList(accent, 0.82));
    kde.setValue("Colors:Selection/ForegroundInactive", "255,255,255");
    kde.sync();
}

std::string gtk3SettingsIniPath()
{
    return paths::configHome() + "/gtk-3.0/settings.ini";
}

} // namespace

static void ensureGtkCssImport(const std::string &gtkDir);
static void stampUserGtkCss(const GtkSettings &gtk);

void writeGtkSettings(const GtkSettings &gtk)
{
    const std::string fontName = gtk.fontFamily + ' ' + number(gtk.fontPointSize, 'g', -1);
    // Cutefish's own GTK 3 theme wrappers: Cutefish-Light and Cutefish-Dark
    // load the built-in Adwaita with the Cutefish colours and shapes (themes/
    // Cutefish-Light, themes/Cutefish-Dark). GTK 3 resolves "Adwaita" itself to
    // its built-in light theme; the Cutefish-Dark wrapper is the dark mode.
    const std::string gtkTheme = gtk.darkMode ? "Cutefish-Dark" : "Cutefish-Light";
    const bool subpixel = gtk.fontAntialias && gtk.fontRgba != "none";

    // Only GTK clients on Xwayland still read this, for every key the compositor's XSETTINGS
    // leaves out. On Wayland the keyfile below overrides every key the schema covers.
    {
        Settings settings(gtk3SettingsIniPath());
        for (const std::string &key : settings.childKeys())
            settings.remove(key);
        for (const std::string &group : settings.childGroups())
            settings.remove(group);
        settings.setValue("Settings/gtk-font-name", fontName);
        settings.setValue("Settings/gtk-xft-antialias", gtk.fontAntialias ? 1 : 0);
        settings.setValue("Settings/gtk-xft-hinting", gtk.fontHintStyle != "hintnone" ? 1 : 0);
        settings.setValue("Settings/gtk-xft-hintstyle", gtk.fontHintStyle);
        settings.setValue("Settings/gtk-xft-rgba", subpixel ? gtk.fontRgba : std::string("none"));
        settings.setValue("Settings/gtk-application-prefer-dark-theme", gtk.darkMode);
        settings.setValue("Settings/gtk-icon-theme-name", gtk.iconTheme);
        settings.setValue("Settings/gtk-cursor-theme-name", gtk.cursorTheme);
        settings.setValue("Settings/gtk-cursor-theme-size", gtk.cursorSize);
        settings.setValue("Settings/gtk-enable-animations", gtk.animations);
        settings.setValue("Settings/gtk-theme-name", gtkTheme);
        settings.setValue("Settings/gtk-decoration-layout", "close,minimize,maximize:");
        settings.sync();
    }
    // The settings writer quotes values that hold a comma; GTK's GKeyFile
    // keeps those quotes and then ignores the layout. Write it unquoted.
    if (const auto contents = file::read(gtk3SettingsIniPath())) {
        std::string text = *contents;
        const std::string quoted = "gtk-decoration-layout=\"close,minimize,maximize:\"";
        const std::string plain = "gtk-decoration-layout=close,minimize,maximize:";
        const size_t at = text.find(quoted);
        if (at != std::string::npos) {
            text.replace(at, quoted.size(), plain);
            file::writeAtomically(gtk3SettingsIniPath(), text);
        }
    }

    // GTK on Wayland ignores settings.ini for keys the schema covers and picks up keyfile
    // changes through GLib's file monitor.
    gsettings::writeGroup("org/gnome/desktop/interface", {
            {"font-name", fontName},
            {"font-antialiasing",
             std::string(!gtk.fontAntialias ? "none" : subpixel ? "rgba" : "grayscale")},
            // The schema's nicks are fontconfig's hintstyle constants without "hint".
            {"font-hinting", gtk.fontHintStyle.size() > 4 ? gtk.fontHintStyle.substr(4) : std::string()},
            {"font-rgba-order", subpixel ? gtk.fontRgba : std::string("rgb")},
            // "automatic" makes GTK 4 ignore the three keys above.
            {"font-rendering", std::string("manual")},
            {"gtk-theme", gtkTheme},
            {"color-scheme", std::string(gtk.darkMode ? "prefer-dark" : "default")},
            {"icon-theme", gtk.iconTheme},
            {"cursor-theme", gtk.cursorTheme},
            {"cursor-size", gtk.cursorSize},
            {"enable-animations", gtk.animations},
    });
    gsettings::writeGroup("org/gnome/desktop/wm/preferences", {
            {"button-layout", std::string("close,minimize,maximize:")},
    });

    // The generated palette shared by the GTK 3 and GTK 4 user stylesheets.
    writeIfChanged(paths::configHome() + "/cutefish/gtk-colors.css", paletteCss(gtk));
    // The user stylesheets import the palette, so make sure the imports are
    // there, then rewrite their appearance stamp: the changed file makes
    // running GTK 3 and GTK 4 apps reload the new palette at once.
    ensureGtkCssImports();
    stampUserGtkCss(gtk);
    writeQtColors(gtk);
}

static std::string userGtkCssPath(const std::string &gtkDir)
{
    std::string path = paths::configHome() + '/' + gtkDir + "/gtk.css";
    // Write through a symlinked gtk.css (dotfile managers) instead of replacing the link.
    std::error_code error;
    if (fs::is_symlink(path, error) && fs::exists(path, error)) {
        const fs::path target = fs::canonical(path, error);
        if (!error)
            path = target.string();
    }
    return path;
}

static void ensureGtkCssImport(const std::string &gtkDir)
{
    const std::string importLine =
            "@import url(\"" + url::fromLocalFile(CUTEFISH_GTK_CSS_DIR "/" + gtkDir + ".css") + "\");";
    const std::string palettePath = paths::configHome() + "/cutefish/gtk-colors.css";
    const std::string paletteLine = "@import url(\"" + url::fromLocalFile(palettePath) + "\");";

    // GTK warns about an import of a missing file; leave an empty palette
    // until the first writeGtkSettings() fills it.
    if (!fs::exists(palettePath)) {
        std::error_code error;
        fs::create_directories(fs::path(palettePath).parent_path(), error);
        file::writeAtomically(palettePath, "/* Cutefish palette: written by cutefish-services. */\n");
    }

    const std::string path = userGtkCssPath(gtkDir);
    std::vector<std::string> lines;
    if (const auto contents = file::read(path))
        lines = split(*contents, '\n');
    while (!lines.empty() && lines.back().empty())
        lines.pop_back();

    // GTK drops an @import that follows any rule, so ours have to lead the
    // file. Rewriting an unchanged file would reload every GTK client.
    if (lines.size() >= 2 && lines[0] == importLine && lines[1] == paletteLine)
        return;
    std::erase(lines, importLine);
    std::erase(lines, paletteLine);
    lines.insert(lines.begin(), paletteLine);
    lines.insert(lines.begin(), importLine);

    if (!file::writeAtomically(path, join(lines, "\n") + "\n"))
        CF_WARNING(services::log()) << "Cannot write" << path;
}

static void stampUserGtkCss(const GtkSettings &gtk)
{
    const std::string stamp = "/* Cutefish appearance: " + std::string(gtk.darkMode ? "dark" : "light")
            + ", accent " + number(gtk.accentColor) + " */";
    for (const char *gtkDir : {"gtk-3.0", "gtk-4.0"}) {
        const std::string path = userGtkCssPath(gtkDir);
        const auto contents = file::read(path);
        if (!contents)
            continue;
        auto lines = split(*contents, '\n');
        std::erase_if(lines, [](const std::string &line) { return line.rfind("/* Cutefish appearance:", 0) == 0; });
        while (!lines.empty() && lines.back().empty())
            lines.pop_back();
        lines.push_back(stamp);
        writeIfChanged(path, join(lines, "\n") + "\n");
    }
}

void ensureGtkCssImports()
{
    ensureGtkCssImport("gtk-3.0");
    ensureGtkCssImport("gtk-4.0");
}
