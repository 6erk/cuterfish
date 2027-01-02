// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/menubar/menu_bar.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iterator>

#include "base/locale.h"
#include "base/logging.h"
#include "base/settings.h"
#include "cutefish/powerprofiles/power_profiles.h"
#include "cutefish/upower/battery_status.h"
#include "shell/common/file_thread.h"
#include "shell/menubar/clock_format.h"

namespace cutefish::shell {

namespace dbus = base::dbus;

static const base::LogCategory cfMenuBar("cutefish.shell.menubar");

static const char *const kControlKeys[] = {"MenuBar/ShowWiFi", "MenuBar/ShowBattery", "MenuBar/ShowSound",
                                           "MenuBar/ShowBluetooth", "MenuBar/ShowCaffeine",
                                           "MenuBar/ShowScreenshot", "MenuBar/ShowTiling"};
static constexpr bool kControlDefaults[] = {true, true, true, false, true, true, true};
static const char *const kBackgroundKey = "MenuBar/ShowBackground";
static const char *const kGlassBackgroundKey = "MenuBar/GlassBackground";
static const char *const kHeightKey = "MenuBar/Height";
static const char *const kMagnifiedIconSizeKey = "MenuBar/MagnifiedIconSize";
static const char *const kGlassTintKey = "MenuBar/GlassTint";
static const char *const kStyleKey = "MenuBar/Style";
static const char *const kShowCaffeineTileKey = "MenuBar/ShowCaffeineTile";
static const char *const kShowScreenshotTileKey = "MenuBar/ShowScreenshotTile";
static const char *const kOrderKey = "MenuBar/Order";
static const char *const kAvatarKey = "MenuBar/Avatar";
static const char *const kTilingModeKey = "Tiling/Mode";

namespace {

struct LoadedSettings
{
    std::array<bool, std::size(kControlDefaults)> shown {};
    bool background = false;
    bool glassBackground = true;
    int height = MenuBar::kDefaultHeight;
    int magnifiedIconSize = 0;
    double glassTint = 0.5;
    int style = 0;
    bool showCaffeineTile = true;
    bool showScreenshotTile = true;
    std::vector<std::string> barOrder;
    MenuBar::Avatar avatar = MenuBar::Avatar::Profile;
    wm::TilingMode tilingMode = wm::TilingMode::Grid;
};

std::vector<std::string> normalizeBarOrder(const std::vector<std::string> &order)
{
    const std::vector<std::string> defaults = MenuBar::defaultBarOrder();
    std::vector<std::string> normalized;
    normalized.reserve(defaults.size());
    for (const std::string &id : order) {
        if (std::find(defaults.begin(), defaults.end(), id) == defaults.end())
            continue;
        if (std::find(normalized.begin(), normalized.end(), id) != normalized.end())
            continue;
        normalized.push_back(id);
    }
    for (const std::string &id : defaults) {
        if (std::find(normalized.begin(), normalized.end(), id) == normalized.end())
            normalized.push_back(id);
    }
    // The clock stays at the far end even when a new icon is added later.
    if (const auto clock = std::find(normalized.begin(), normalized.end(), "clock"); clock != normalized.end()) {
        normalized.erase(clock);
        normalized.push_back("clock");
    }
    return normalized;
}

} // namespace

MenuBar::MenuBar(dbus::Connection *sessionBus, dbus::Connection *systemBus, TaskManager *tasks,
                 std::string settingsPath)
    : m_bus(sessionBus)
    , m_settingsPath(std::move(settingsPath))
    , m_watcher(sessionBus)
    , m_tray(m_watcher, sessionBus, tasks)
    , m_registrar(sessionBus)
    , m_gtkSettings(sessionBus)
    , m_mpris(sessionBus)
    , m_battery(std::make_unique<Battery>(std::make_shared<upower::BatteryStatus>(sessionBus, systemBus),
                                          m_settingsPath))
    , m_brightness(sessionBus)
    , m_powerProfiles(std::make_unique<powerprofiles::PowerProfiles>(systemBus))
    , m_powerActions(sessionBus)
{
    m_battery->followService(sessionBus, [sessionBus, systemBus] {
        return std::make_shared<upower::BatteryStatus>(sessionBus, systemBus);
    });
    m_timeFormat = clock_format::pattern(m_timeLocale, m_twentyFourTime);

    if (m_bus) {
        dbus::MatchRule rule;
        rule.sender = "org.cutefish.Services";
        rule.path = "/org/cutefish/Services/Language";
        rule.interface = "org.cutefish.Services.Language";
        rule.member = "languageChanged";
        m_languageChanged = m_bus->subscribe(rule, [this](const dbus::Message &) { reloadLanguage(); });
    }
    reloadLanguage();

    m_controlsLoad = runOnFileThread(
            [path = m_settingsPath] {
                const base::Settings settings(path);
                LoadedSettings loaded;
                for (int i = 0; i < kControlCount; ++i)
                    loaded.shown[i] = settings.boolValue(kControlKeys[i], kControlDefaults[i]);
                loaded.background = settings.boolValue(kBackgroundKey, false);
                loaded.glassBackground = settings.boolValue(kGlassBackgroundKey, true);
                loaded.height = int(std::clamp<int64_t>(settings.intValue(kHeightKey, MenuBar::kDefaultHeight),
                                                        MenuBar::kMinHeight, MenuBar::kMaxHeight));
                loaded.magnifiedIconSize = int(std::clamp<int64_t>(
                        settings.intValue(kMagnifiedIconSizeKey, 0), 0, MenuBar::kLargestMagnifiedIconSize));
                loaded.glassTint = std::clamp(settings.doubleValue(kGlassTintKey, 0.5), 0.0, 1.0);
                loaded.style = settings.intValue(kStyleKey, 0) == 1 ? 1 : 0;
                loaded.showCaffeineTile = settings.boolValue(kShowCaffeineTileKey, true);
                loaded.showScreenshotTile = settings.boolValue(kShowScreenshotTileKey, true);
                loaded.barOrder = settings.stringListValue(kOrderKey);
                loaded.avatar = MenuBar::avatarFromName(settings.stringValue(kAvatarKey, "profile"))
                                        .value_or(MenuBar::Avatar::Profile);
                wm::TilingMode tilingMode = wm::TilingMode::Grid;
                if (wm::tilingModeFromKey(settings.stringValue(kTilingModeKey, "grid"), &tilingMode))
                    loaded.tilingMode = tilingMode;
                return loaded;
            },
            [this](LoadedSettings loaded) {
                bool changed = false;
                for (int i = 0; i < kControlCount; ++i) {
                    if (m_controlSet[i] || loaded.shown[i] == m_controlShown[i])
                        continue;
                    m_controlShown[i] = loaded.shown[i];
                    changed = true;
                }
                if (changed)
                    controlsChanged();
                if (!m_backgroundSet && loaded.background != m_backgroundShown) {
                    m_backgroundShown = loaded.background;
                    backgroundChanged();
                }
                if (!m_glassBackgroundSet && loaded.glassBackground != m_glassBackgroundShown) {
                    m_glassBackgroundShown = loaded.glassBackground;
                    glassBackgroundChanged();
                }
                bool look = false;
                if (!m_heightSet && loaded.height != m_height) {
                    m_height = loaded.height;
                    look = true;
                }
                if (!m_magnifiedIconSizeSet && loaded.magnifiedIconSize != m_magnifiedIconSize) {
                    m_magnifiedIconSize = loaded.magnifiedIconSize;
                    look = true;
                }
                if (!m_glassTintSet && std::abs(loaded.glassTint - m_glassTint) > 1e-9) {
                    m_glassTint = loaded.glassTint;
                    look = true;
                }
                if (!m_styleSet && loaded.style != int(m_style)) {
                    m_style = loaded.style == 1 ? Style::Docked : Style::Floating;
                    look = true;
                }
                if (look)
                    lookChanged();
                bool tiles = false;
                if (!m_caffeineTileSet && loaded.showCaffeineTile != m_caffeineTileShown) {
                    m_caffeineTileShown = loaded.showCaffeineTile;
                    tiles = true;
                }
                if (!m_screenshotTileSet && loaded.showScreenshotTile != m_screenshotTileShown) {
                    m_screenshotTileShown = loaded.showScreenshotTile;
                    tiles = true;
                }
                if (tiles)
                    tilesChanged();
                if (!m_barOrderSet && !loaded.barOrder.empty()) {
                    const std::vector<std::string> order = normalizeBarOrder(loaded.barOrder);
                    if (order != m_barOrder) {
                        m_barOrder = order;
                        barOrderChanged();
                    }
                }
                if (!m_avatarSet && loaded.avatar != m_avatar) {
                    m_avatar = loaded.avatar;
                    avatarChanged();
                }
                if (!m_tilingModeSet && loaded.tilingMode != m_tilingMode) {
                    m_tilingMode = loaded.tilingMode;
                    tilingModeChanged();
                }
            });
}

MenuBar::~MenuBar()
{
    if (m_object && m_bus)
        m_bus->releaseName("org.cutefish.MenuBar");
}

bool MenuBar::registerServices()
{
    if (!m_object) {
        if (!m_bus)
            return false;
        auto object = std::make_unique<dbus::Object>(m_bus, "/MenuBar", "org.cutefish.MenuBar");
        object->addMethod("setBatteryPercentage", [this](bool enabled) { m_battery->setShowPercentage(enabled); },
                          dbus::ArgumentNames{{"batteryPercentage"}, {}});
        object->addMethod(
                "setControlShown",
                [this](const std::string &name, bool shown) {
                    if (const std::optional<Control> control = controlFromName(name))
                        setControlShown(*control, shown);
                },
                dbus::ArgumentNames{{"control", "shown"}, {}});
        object->addMethod("setBackgroundShown", [this](bool shown) { setBackgroundShown(shown); },
                          dbus::ArgumentNames{{"shown"}, {}});
        object->addMethod("setGlassBackgroundShown", [this](bool shown) { setGlassBackgroundShown(shown); },
                          dbus::ArgumentNames{{"shown"}, {}});
        object->addMethod("setHeight", [this](int32_t height) { setHeight(int(height)); },
                          dbus::ArgumentNames{{"height"}, {}});
        object->addMethod("setMagnifiedIconSize", [this](int32_t size) { setMagnifiedIconSize(int(size)); },
                          dbus::ArgumentNames{{"size"}, {}});
        object->addMethod("setGlassTint", [this](double tint) { setGlassTint(tint); },
                          dbus::ArgumentNames{{"tint"}, {}});
        object->addMethod("setStyle", [this](int32_t style) { setStyle(style == 1 ? Style::Docked : Style::Floating); },
                          dbus::ArgumentNames{{"style"}, {}});
        object->addMethod(
                "setTileShown", [this](const std::string &name, bool shown) { setTileShown(name, shown); },
                dbus::ArgumentNames{{"tile", "shown"}, {}});
        object->addMethod("tileShown", [this](const std::string &name) { return tileShown(name); },
                          dbus::ArgumentNames{{"tile"}, {}});
        object->addMethod(
                "setAvatar",
                [this](const std::string &name) {
                    if (const std::optional<Avatar> avatar = avatarFromName(name))
                        setAvatar(*avatar);
                },
                dbus::ArgumentNames{{"avatar"}, {}});
        object->addMethod("avatar", [this]() -> std::string { return avatarName(m_avatar); });
        object->addMethod("refreshCaffeine", [this] { refreshCaffeine(); });
        object->addMethod("mediaPlayPause", [this] {
            if (auto *player = m_mpris.current())
                player->playPause();
        });
        object->addMethod("mediaPause", [this] {
            if (auto *player = m_mpris.current())
                player->pause();
        });
        object->addMethod("mediaPrevious", [this] {
            if (auto *player = m_mpris.current())
                player->previous();
        });
        object->addMethod("mediaNext", [this] {
            if (auto *player = m_mpris.current())
                player->next();
        });
        object->addMethod("mediaStop", [this] {
            if (auto *player = m_mpris.current())
                player->stop();
        });
        object->addMethod("requestLogout", [this] { m_powerActions.request(PowerActions::Logout); });
        object->addMethod("requestReboot", [this] { m_powerActions.request(PowerActions::Reboot); });
        object->addMethod("requestShutdown", [this] { m_powerActions.request(PowerActions::Shutdown); });
        if (!object->publish() || !m_bus->requestName("org.cutefish.MenuBar", dbus::Connection::DoNotQueue)) {
            CF_WARNING(cfMenuBar) << "Cannot own org.cutefish.MenuBar";
            return false;
        }
        m_object = std::move(object);
    }
    const bool watcher = m_watcher.registerService();
    const bool registrar = m_registrar.registerService();
    const bool gtkSettings = m_gtkSettings.registerService();
    return watcher && registrar && gtkSettings;
}

bool MenuBar::isControlShown(Control control) const
{
    return m_controlShown[int(control)];
}

void MenuBar::setControlShown(Control control, bool shown)
{
    const int index = int(control);
    m_controlSet[index] = true;
    if (shown == m_controlShown[index])
        return;
    m_controlShown[index] = shown;
    writeSettings(m_settingsPath, [key = kControlKeys[index], shown](base::Settings &settings) {
        settings.setValue(key, shown);
    });
    controlsChanged();
}

void MenuBar::setBackgroundShown(bool shown)
{
    m_backgroundSet = true;
    if (shown == m_backgroundShown)
        return;
    m_backgroundShown = shown;
    writeSettings(m_settingsPath, [shown](base::Settings &settings) { settings.setValue(kBackgroundKey, shown); });
    backgroundChanged();
}

void MenuBar::setGlassBackgroundShown(bool shown)
{
    m_glassBackgroundSet = true;
    if (shown == m_glassBackgroundShown)
        return;
    m_glassBackgroundShown = shown;
    writeSettings(m_settingsPath,
                  [shown](base::Settings &settings) { settings.setValue(kGlassBackgroundKey, shown); });
    glassBackgroundChanged();
}

void MenuBar::setHeight(int height)
{
    m_heightSet = true;
    height = std::clamp(height, kMinHeight, kMaxHeight);
    if (height == m_height)
        return;
    m_height = height;
    writeSettings(m_settingsPath, [height](base::Settings &settings) { settings.setValue(kHeightKey, int64_t(height)); });
    lookChanged();
}

void MenuBar::setMagnifiedIconSize(int size)
{
    m_magnifiedIconSizeSet = true;
    size = std::clamp(size, 0, kLargestMagnifiedIconSize);
    if (size == m_magnifiedIconSize)
        return;
    m_magnifiedIconSize = size;
    writeSettings(m_settingsPath, [size](base::Settings &settings) { settings.setValue(kMagnifiedIconSizeKey, int64_t(size)); });
    lookChanged();
}

void MenuBar::setGlassTint(double tint)
{
    m_glassTintSet = true;
    tint = std::isfinite(tint) ? std::clamp(tint, 0.0, 1.0) : 0.5;
    if (std::abs(tint - m_glassTint) < 1e-9)
        return;
    m_glassTint = tint;
    writeSettings(m_settingsPath, [tint](base::Settings &settings) { settings.setValue(kGlassTintKey, tint); });
    lookChanged();
}

void MenuBar::setStyle(Style style)
{
    m_styleSet = true;
    if (style == m_style)
        return;
    m_style = style;
    writeSettings(m_settingsPath, [style](base::Settings &settings) { settings.setValue(kStyleKey, int64_t(int(style))); });
    lookChanged();
}

bool MenuBar::tileShown(const std::string &name) const
{
    if (name == "caffeine")
        return m_caffeineTileShown;
    if (name == "screenshot")
        return m_screenshotTileShown;
    return false;
}

void MenuBar::setTileShown(const std::string &name, bool shown)
{
    bool *value = nullptr;
    bool *set = nullptr;
    const char *key = nullptr;
    if (name == "caffeine") {
        value = &m_caffeineTileShown;
        set = &m_caffeineTileSet;
        key = kShowCaffeineTileKey;
    } else if (name == "screenshot") {
        value = &m_screenshotTileShown;
        set = &m_screenshotTileSet;
        key = kShowScreenshotTileKey;
    } else {
        return;
    }
    *set = true;
    if (shown == *value)
        return;
    *value = shown;
    writeSettings(m_settingsPath, [key, shown](base::Settings &settings) { settings.setValue(key, shown); });
    tilesChanged();
}

std::vector<std::string> MenuBar::defaultBarOrder()
{
    return {"volume", "bluetooth", "network", "battery", "control", "caffeine", "tiling", "screenshot", "clock"};
}

void MenuBar::setBarOrder(const std::vector<std::string> &order)
{
    m_barOrderSet = true;
    const std::vector<std::string> normalized = normalizeBarOrder(order);
    if (normalized == m_barOrder)
        return;
    m_barOrder = normalized;
    writeSettings(m_settingsPath, [normalized](base::Settings &settings) {
        settings.setValue(kOrderKey, normalized);
    });
    barOrderChanged();
}

const char *MenuBar::avatarName(Avatar avatar)
{
    switch (avatar) {
    case Avatar::Profile:
        return "profile";
    case Avatar::Distro:
        return "distro";
    case Avatar::Cutefish:
        return "cutefish";
    }
    return "profile";
}

std::optional<MenuBar::Avatar> MenuBar::avatarFromName(const std::string &name)
{
    if (name == "profile")
        return Avatar::Profile;
    if (name == "distro")
        return Avatar::Distro;
    if (name == "cutefish")
        return Avatar::Cutefish;
    return std::nullopt;
}

void MenuBar::setAvatar(Avatar avatar)
{
    m_avatarSet = true;
    if (avatar == m_avatar)
        return;
    m_avatar = avatar;
    writeSettings(m_settingsPath, [avatar](base::Settings &settings) {
        settings.setValue(kAvatarKey, avatarName(avatar));
    });
    avatarChanged();
}

void MenuBar::setTilingMode(wm::TilingMode mode)
{
    m_tilingModeSet = true;
    if (mode == m_tilingMode)
        return;
    m_tilingMode = mode;
    writeSettings(m_settingsPath, [mode](base::Settings &settings) {
        settings.setValue(kTilingModeKey, wm::tilingModeKey(mode));
    });
    tilingModeChanged();
}

void MenuBar::refreshCaffeine()
{
    // The menu bar window refreshes its Caffeine icon with the rest of its look.
    lookChanged();
}

std::optional<MenuBar::Control> MenuBar::controlFromName(const std::string &name)
{
    if (name == "wifi")
        return Control::WiFi;
    if (name == "battery")
        return Control::Battery;
    if (name == "sound")
        return Control::Sound;
    if (name == "bluetooth")
        return Control::Bluetooth;
    if (name == "caffeine")
        return Control::Caffeine;
    if (name == "screenshot")
        return Control::Screenshot;
    if (name == "tiling")
        return Control::Tiling;
    return std::nullopt;
}

namespace {

struct ClockLocale
{
    std::string name;
    bool twentyFourHour = false;
};

} // namespace

void MenuBar::reloadLanguage()
{
    const std::string services = (std::filesystem::path(m_settingsPath).parent_path() / "services.conf").string();
    m_language = runOnFileThread(
            [services] {
                std::string language = base::Settings(services).stringValue("Language/language");
                if (language.empty())
                    language = base::Locale::systemLanguage();
                base::RegionalPreferences preferences = base::RegionalPreferences::read(services);
                if (preferences.region.empty())
                    preferences.region = base::Locale::systemRegion();
                const base::Locale locale = base::Locale::regional(language, preferences);
                return ClockLocale {locale.formatsId(), locale.usesTwentyFourHourTime()};
            },
            [this](ClockLocale clock) {
                if (clock.name == m_timeLocale && clock.twentyFourHour == m_twentyFourTime)
                    return;
                m_timeLocale = clock.name;
                m_twentyFourTime = clock.twentyFourHour;
                updateTimeFormat();
            });
}

void MenuBar::updateTimeFormat()
{
    m_timeFormat = clock_format::pattern(m_timeLocale, m_twentyFourTime);
    timeFormatChanged();
}

} // namespace cutefish::shell
