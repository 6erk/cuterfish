#ifndef GTKSETTINGS_H
#define GTKSETTINGS_H

#include <string>

struct GtkSettings
{
    std::string fontFamily;
    double fontPointSize = 9;
    // fontconfig's values, as written by writeFontConfig().
    bool fontAntialias = true;
    std::string fontHintStyle = "hintfull";
    std::string fontRgba = "rgb";
    bool darkMode = false;
    // Index of the accent colour in the appearance settings.
    int accentColor = 0;
    std::string iconTheme;
    std::string cursorTheme;
    int cursorSize = 24;
    bool animations = true;
};

// Mirrors the system appearance into GTK's config: settings.ini for Xwayland clients, the
// GSettings keyfile for Wayland clients, the generated Cutefish GTK palette for GTK 3 and
// GTK 4 apps, and the Kvantum/KDE colours of Qt apps.
void writeGtkSettings(const GtkSettings &settings);

// Puts the Cutefish stylesheet import at the top of the user's gtk.css for GTK 3 and 4, keeping
// the rest of the file. It is re-added at every login, even after the user removed it.
void ensureGtkCssImports();

#endif // GTKSETTINGS_H
