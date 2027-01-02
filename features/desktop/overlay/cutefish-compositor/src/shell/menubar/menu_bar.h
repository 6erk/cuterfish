// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_MENUBAR_MENU_BAR_H_
#define CUTEFISH_SHELL_MENUBAR_MENU_BAR_H_

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/dbus.h"
#include "base/signal.h"
#include "base/thread_pool.h"
#include "shell/menubar/app_menu_registrar.h"
#include "shell/menubar/battery.h"
#include "shell/menubar/brightness.h"
#include "shell/menubar/gtk_settings.h"
#include "shell/menubar/mpris.h"
#include "shell/menubar/power_actions.h"
#include "shell/menubar/status_notifier_watcher.h"
#include "shell/menubar/system_tray_model.h"
#include "wm/tiling_layout.h"

namespace cutefish::powerprofiles {
class PowerProfiles;
} // namespace cutefish::powerprofiles

namespace cutefish::shell {

class TaskManager;

// Exports org.cutefish.MenuBar at /MenuBar.
class MenuBar
{
public:
    // MenuBar/ShowWiFi, ShowBattery, ShowSound, ShowBluetooth, ShowCaffeine,
    // ShowScreenshot and ShowTiling in shell.conf; all but Bluetooth are shown
    // by default.
    enum class Control {
        WiFi,
        Battery,
        Sound,
        Bluetooth,
        Caffeine,
        Screenshot,
        Tiling,
    };

    // Floating keeps the bar inset with round corners; Docked spans the screen.
    enum class Style {
        Floating = 0,
        Docked,
    };

    // What the profile picture at the start of the bar shows: the account's
    // own picture, the Linux distro's logo or the Cutefish logo. MenuBar/Avatar
    // in shell.conf; the account picture by default.
    enum class Avatar {
        Profile = 0,
        Distro,
        Cutefish,
    };
    static const char *avatarName(Avatar avatar);
    static std::optional<Avatar> avatarFromName(const std::string &name);

    static constexpr int kDefaultHeight = 32;
    static constexpr int kMinHeight = 24;
    static constexpr int kMaxHeight = 48;
    static constexpr int kLargestMagnifiedIconSize = 32;

    // `tasks` may be null.
    MenuBar(base::dbus::Connection *sessionBus, base::dbus::Connection *systemBus, TaskManager *tasks,
            std::string settingsPath);
    ~MenuBar();

    MenuBar(const MenuBar &) = delete;
    MenuBar &operator=(const MenuBar &) = delete;

    // False when one of the names is taken.
    bool registerServices();

    SystemTrayModel &systemTray() { return m_tray; }
    AppMenuRegistrar &appMenuRegistrar() { return m_registrar; }
    MprisManager &mpris() { return m_mpris; }
    Battery &battery() { return *m_battery; }
    Brightness &brightness() { return m_brightness; }
    powerprofiles::PowerProfiles &powerProfiles() { return *m_powerProfiles; }
    PowerActions &powerActions() { return m_powerActions; }

    // The clock follows the primary language in the session's region, not
    // LC_TIME: the region the system was installed with would otherwise pick
    // its words.
    const std::string &timeLocale() const { return m_timeLocale; }
    const std::string &timeFormat() const { return m_timeFormat; }
    bool twentyFourTime() const { return m_twentyFourTime; }

    base::Signal<> timeFormatChanged;

    bool isControlShown(Control control) const;
    void setControlShown(Control control, bool shown);
    static std::optional<Control> controlFromName(const std::string &name);

    base::Signal<> controlsChanged;

    // MenuBar/ShowBackground in shell.conf, off by default: a blurred fill
    // behind the whole bar.
    bool isBackgroundShown() const { return m_backgroundShown; }
    void setBackgroundShown(bool shown);

    base::Signal<> backgroundChanged;

    // MenuBar/GlassBackground in shell.conf, on by default: off removes the
    // glass from the menu bar and restores the stock Cutefish bar (full width,
    // no fill of its own, no tint, no blur and no floating gap; the Show menu
    // bar background switch and the item plates work as in stock Cutefish).
    // The rest of the desktop stays as it is.
    bool isGlassBackgroundShown() const { return m_glassBackgroundShown; }
    void setGlassBackgroundShown(bool shown);

    base::Signal<> glassBackgroundChanged;

    // Look settings, shared with Settings > Menu Bar: bar height, the largest
    // size items grow to under the pointer (0 is off), the glass tint, the
    // floating or docked style and the Control Center's own Caffeine and
    // Screenshot tiles.
    int height() const { return m_height; }
    void setHeight(int height);
    int magnifiedIconSize() const { return m_magnifiedIconSize; }
    bool magnification() const { return m_magnifiedIconSize > 0; }
    void setMagnifiedIconSize(int size);
    double glassTint() const { return m_glassTint; }
    void setGlassTint(double tint);
    Style style() const { return m_style; }
    void setStyle(Style style);
    // MenuBar/ShowCaffeineTile and ShowScreenshotTile in shell.conf, both on
    // by default: the Control Center's own tile for each, while the bar's
    // icons stay as they are.
    bool showCaffeineTile() const { return m_caffeineTileShown; }
    bool showScreenshotTile() const { return m_screenshotTileShown; }
    bool tileShown(const std::string &name) const;
    void setTileShown(const std::string &name, bool shown);
    // The bar's icon follows a change made elsewhere, as from the Control
    // Center's tile.
    void refreshCaffeine();

    base::Signal<> lookChanged;
    base::Signal<> tilesChanged;

    // Tiling/Mode in shell.conf: the tiling layout preset (grid, columns,
    // rows or main-stack). The window manager applies the loaded value.
    wm::TilingMode tilingMode() const { return m_tilingMode; }
    void setTilingMode(wm::TilingMode mode);
    base::Signal<> tilingModeChanged;

    // MenuBar/Order in shell.conf: the left-to-right order of the bar's own
    // icons (volume, bluetooth, network, battery, control, caffeine,
    // screenshot, clock), as the bar lays them out.
    static std::vector<std::string> defaultBarOrder();
    const std::vector<std::string> &barOrder() const { return m_barOrder; }
    void setBarOrder(const std::vector<std::string> &order);

    base::Signal<> barOrderChanged;

    Avatar avatar() const { return m_avatar; }
    void setAvatar(Avatar avatar);
    base::Signal<> avatarChanged;

private:
    static constexpr int kControlCount = 7;

    void reloadLanguage();
    void updateTimeFormat();

    base::dbus::Connection *m_bus;
    std::string m_settingsPath;
    StatusNotifierWatcher m_watcher;
    SystemTrayModel m_tray;
    AppMenuRegistrar m_registrar;
    GtkSettings m_gtkSettings;
    MprisManager m_mpris;
    std::unique_ptr<Battery> m_battery;
    Brightness m_brightness;
    std::unique_ptr<powerprofiles::PowerProfiles> m_powerProfiles;
    PowerActions m_powerActions;
    std::unique_ptr<base::dbus::Object> m_object;
    base::dbus::Match m_languageChanged;
    base::Job m_language;
    base::Job m_controlsLoad;
    std::array<bool, kControlCount> m_controlShown {true, true, true, false, true, true, true};
    std::array<bool, kControlCount> m_controlSet {};
    bool m_backgroundShown = false;
    bool m_backgroundSet = false;
    bool m_glassBackgroundShown = true;
    bool m_glassBackgroundSet = false;
    int m_height = kDefaultHeight;
    int m_magnifiedIconSize = 0;
    double m_glassTint = 0.5;
    Style m_style = Style::Floating;
    bool m_heightSet = false;
    bool m_magnifiedIconSizeSet = false;
    bool m_glassTintSet = false;
    bool m_styleSet = false;
    std::vector<std::string> m_barOrder = defaultBarOrder();
    bool m_barOrderSet = false;
    Avatar m_avatar = Avatar::Profile;
    bool m_avatarSet = false;
    bool m_caffeineTileShown = true;
    bool m_screenshotTileShown = true;
    bool m_caffeineTileSet = false;
    bool m_screenshotTileSet = false;
    wm::TilingMode m_tilingMode = wm::TilingMode::Grid;
    bool m_tilingModeSet = false;
    bool m_twentyFourTime = false;
    std::string m_timeLocale;
    std::string m_timeFormat;
};

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_MENUBAR_MENU_BAR_H_
