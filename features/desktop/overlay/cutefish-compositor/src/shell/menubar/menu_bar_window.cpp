// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/menubar/menu_bar_window.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <numbers>
#include <optional>
#include <utility>

#include <sys/epoll.h>
#include <sys/timerfd.h>
#include <unistd.h>

#include "base/dbus.h"
#include "base/i18n.h"
#include "base/locale.h"
#include "core/main_loop.h"
#include "cutefish/powerprofiles/power_profiles.h"
#include "shell/shell_window.h"
#include "shell/controlcenter/control_center.h"
#include "shell/menubar/clock_format.h"
#include "shell/dock/dock.h"
#include "shell/dock/dock_window.h"
#include "shell/menubar/device_usage.h"
#include "shell/menubar/menu_bar_backdrop.h"
#include "shell/shell_data.h"
#include "shell/menubar/status_icon.h"
#include "shell/menubar/status_items_view.h"
#include "shell/menubar/system_tray_view.h"
#include "shell/menubar/vpn_notifier.h"
#include "shell/wallpaper/wallpaper.h"
#include "ui/embedded_window.h"
#include "ui/frame_client.h"
#include "ui/cell_layout.h"
#include "ui/menu.h"
#include "ui/path.h"
#include "render/renderer.h"
#include "ui/theme.h"
#include "wm/status_items.h"
#include "wm/window.h"
#include "wm/window_manager.h"

using cutefish::i18n::tr;

namespace cutefish::shell {

using Panel = MenuBarPanels::Panel;

static constexpr double kMenuGap = 6;
static constexpr double kBackgroundAlpha = 0.6;
// The room the bar window lends below itself while an item is held, so the
// enlarged item and the liquid glass drop it floats in fit below the panel.
static constexpr int kDragLift = 48;
static constexpr double kDragScale = 1.18;
// How far the held item sinks towards the pointer line, the glass padding
// around it, and the fillet that bends the bar's lower glass edge into it.
static constexpr double kDragDrop = 6.0;
static constexpr double kDragPadX = 8.0;
static constexpr double kDragPadY = 4.0;
static constexpr double kDragFillet = 12.0;
// Exponential smoothing time of the parting items (milliseconds).
static constexpr double kDragTauMs = 70.0;
// The part of the pick-up over which the item grows out of its slot (ms).
static constexpr double kDragLiftMs = 130.0;

static bool isBarOrderItem(const std::string &id)
{
    const std::vector<std::string> defaults = MenuBar::defaultBarOrder();
    return std::find(defaults.begin(), defaults.end(), id) != defaults.end();
}

static double smoothStep(double t)
{
    t = std::clamp(t, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

// The liquid glass of the bar while an item is held: the bar itself with the
// drop it is pulled into. `drop` is the capsule around the held item (centre,
// half width and half height in window coordinates).
static ui::Path barDragGlassShape(double width, double barHeight, double barRadius, const ui::RectF &drop)
{
    ui::Path shape;
    shape.addRoundedRect({0, 0, width, barHeight}, barRadius, barRadius);
    if (drop.width <= 0 || drop.height <= 0)
        return shape;
    const double cx = drop.x + drop.width / 2.0;
    const double cy = drop.y + drop.height / 2.0;
    const double hw = drop.width / 2.0;
    const double hh = drop.height / 2.0;
    const double bottom = barHeight;
    // The capsule around the held item.
    shape.addRoundedRect(drop, hh, hh);

    // Half width of the capsule at height y, on its right side.
    const auto capsuleHalf = [&](double y) {
        const double dy = std::clamp(y - cy, -hh, hh);
        return (hw - hh) + std::sqrt(std::max(0.0, hh * hh - dy * dy));
    };
    const double top = cy - hh;
    const double dropBottom = cy + hh;
    if (top < bottom && dropBottom > bottom + 2.0) {
        // The drop reaches out of the bar: a concave fillet on each side bends
        // the bar's lower glass edge into the capsule.
        const double exit = capsuleHalf(bottom);
        const double yF = std::min(dropBottom - 1.0, bottom + kDragFillet * 1.2);
        if (yF > bottom + 1.5 && cx + exit + 1.0 < width && cx - exit - 1.0 > 0) {
            const double xF = capsuleHalf(yF);
            for (const int side : {-1, 1}) {
                const auto mx = [&](double dx) { return cx + side * dx; };
                // A and C sit on the bar's lower edge, F on the capsule's flank.
                const ui::PointF c {mx(exit), bottom};
                const ui::PointF a {mx(exit + kDragFillet), bottom};
                const ui::PointF f {mx(xF), yF};
                const ui::PointF c1 {a.x - side * kDragFillet * 0.5523, bottom};
                const double len = std::max(1.0, std::hypot(f.x - c.x, f.y - c.y));
                const ui::PointF c2 {f.x - (f.x - c.x) / len * kDragFillet * 0.5523,
                                     f.y - (f.y - c.y) / len * kDragFillet * 0.5523};
                if (side > 0) {
                    shape.moveTo(c);
                    shape.lineTo(a);
                    shape.cubicTo(c1, c2, f);
                    shape.lineTo(c);
                } else {
                    // Mirrored: the other way round to keep the winding.
                    shape.moveTo(c);
                    shape.lineTo(f);
                    shape.cubicTo(c2, c1, a);
                    shape.lineTo(c);
                }
                shape.close();
            }
        }
    } else if (top >= bottom && dropBottom > bottom + 4.0) {
        // The drop hangs below the bar: a stretched, concave neck joins them.
        const double topY = bottom - 2.0;
        const double botY = top + std::min(hh * 0.5, 12.0);
        const double span = botY - topY;
        if (span > 4.0) {
            const double wt = std::clamp(hw * 0.5, 15.0, 36.0);
            const double wb = std::min(wt, std::clamp(hw * 0.42, 13.0, 30.0));
            const double k = span * 0.5;
            shape.moveTo(cx - wt, topY);
            shape.lineTo(cx + wt, topY);
            shape.cubicTo(cx + wt, topY + k, cx + wb, botY - k, cx + wb, botY);
            shape.lineTo(cx - wb, botY);
            shape.cubicTo(cx - wb, botY - k, cx - wt, topY + k, cx - wt, topY);
            shape.close();
        }
    }
    return shape;
}

class MenuBarWindow::Root final : public ui::RowLayout
{
public:
    explicit Root(MenuBarWindow *bar)
        : m_bar(bar)
    {
        setName("menubar");
        setSpacing(0);
        setTracksHover(true);
    }

    bool acceptsPointer() const override { return true; }

protected:
    void pointerPress(const ui::PointerEvent &event) override
    {
        if (event.button == ui::MouseButton::Right) {
            m_bar->openBarMenu(mapToWindow(event.position));
            return;
        }
        m_bar->closePopups();
    }

    void hoverChanged() override
    {
        if (m_bar->m_lensEnabled && !isHovered())
            m_bar->pointerLeft();
    }

    void hoverMove(const ui::PointerEvent &event) override
    {
        if (m_bar->m_lensEnabled)
            m_bar->pointerMoved(mapToWindow(event.position).x);
    }

    void layout() override
    {
        ui::RowLayout::layout();
        m_bar->applyLensLayout();
        const bool opaque = render::opaqueBackdrop().has_value();
        if (ui::Theme::generation() != m_themeGeneration || opaque != m_bar->m_glassOpaque) {
            m_themeGeneration = ui::Theme::generation();
            core::mainLoop()->post([bar = m_bar, alive = std::weak_ptr<bool>(m_bar->m_alive)] {
                if (alive.lock())
                    bar->updateLook();
            });
        }
    }

    void childrenLaidOut() override
    {
        if (m_bar->m_statusItems)
            m_bar->m_statusItems->placeItems();
        m_bar->updatePlateBlur();
    }

private:
    MenuBarWindow *m_bar;
    uint64_t m_themeGeneration = 0;
};

class MenuSlot final : public ui::View
{
protected:
    void layout() override
    {
        for (const auto &child : children())
            child->setGeometry(localRect());
    }
};

// Advances the menu bar lens on the bar window's own frames, the same way the
// dock's magnifier runs: a short amount ramp and a critically damped focus
// spring, not an instant jump on hover.
class MenuBarWindow::MagnificationFrames final : public ui::FrameClient
{
public:
    explicit MagnificationFrames(MenuBarWindow *bar)
        : FrameClient(bar->window()->window())
        , m_bar(bar)
    {
    }

    void start()
    {
        if (!isTicking())
            startTicking();
    }

protected:
    void tick(uint64_t frameTimeNs) override
    {
        if (!m_bar->stepMagnification(double(frameTimeNs) / 1e6))
            stopTicking();
    }

private:
    MenuBarWindow *m_bar;
};

MenuBarWindow::MenuBarWindow(Shell *shell, std::unique_ptr<MenuBar> menuBar)
    : m_shell(shell)
    , m_menuBar(std::move(menuBar))
    , m_backdrop(std::make_unique<MenuBarBackdrop>())
{
    base::dbus::Connection *bus = m_shell->bus();
    m_barOrder = m_menuBar->barOrder();
    m_vpnNotifier = std::make_unique<VpnNotifier>(bus);
    m_vpnNotifier->openSettings = [shell] { shell->openSettings({"-m", "vpn"}); };
    m_window = std::make_unique<ShellWindow>(shell, wm::WindowRole::Panel);
    m_window->setFocusPolicy(wm::FocusPolicy::NoFocus);
    m_window->window()->setBackgroundColor(ui::Color {0, 0, 0, 0});
    auto root = std::make_unique<Root>(this);
    m_root = root.get();

    m_menuSlot = m_root->addChild<MenuSlot>();
    m_menuSlot->setName("app-menus");
    ui::LayoutHints fill;
    fill.fillWidth = true;
    fill.fillHeight = true;
    m_menuSlot->setLayoutHints(fill);
    m_menuSlot->setClipsChildren(true);

    m_recording = m_root->addChild<StopItem>(this);
    m_recording->setName("recording");
    m_recording->setVisible(false);
    m_recording->onClicked = [this](const ui::PointerEvent &) {
        closePopups();
        if (onStopRecording)
            onStopRecording();
    };
    m_agentControl = m_root->addChild<StopItem>(this);
    m_agentControl->setName("agent-control");
    m_agentControl->setVisible(false);
    m_agentControl->onClicked = [this](const ui::PointerEvent &) {
        closePopups();
        if (onStopAgentControl)
            onStopAgentControl();
    };

    m_statusItems = m_root->addChild<StatusItemsView>(
            this, shell->windowManager() ? shell->windowManager()->statusItems() : nullptr);
    m_statusItems->setName("status-items");
    m_statusItems->onWidthChanged = [this] { layoutRow(); };

    SystemTrayView::Host trayHost;
    trayHost.closePanels = [this] {
        closePanels();
        closeControlMenu();
    };
    trayHost.closeAppMenus = [this] {
        if (m_appMenus)
            m_appMenus->closeMenu();
    };
    trayHost.closePopups = [this] { closePopups(); };
    trayHost.availableGeometry = [this] { return availableGeometry(); };
    trayHost.origin = [this] {
        const base::Point origin = m_window->geometry().topLeft();
        return ui::PointF {double(origin.x()), double(origin.y())};
    };
    trayHost.shortcutText = [shell](const std::string &key, uint32_t modifiers) {
        return shell->shortcutText(key, modifiers, false);
    };
    m_tray = m_root->addChild<SystemTrayView>(this, &m_menuBar->systemTray(), std::move(trayHost));
    m_tray->setName("tray");
    m_tray->onCountChanged = [this] { layoutRow(); };

    const auto statusIcon = [this](const char *name, Panel panel, std::optional<MenuBar::Control> control) {
        StatusIcon *icon = m_root->addChild<StatusIcon>(this);
        icon->setName(name);
        icon->onClicked = [this, icon, panel, control](const ui::PointerEvent &event) {
            if (event.button == ui::MouseButton::Right && control)
                toggleControlMenu(icon, *control);
            else
                togglePanel(panel);
        };
        icon->onPreferredWidthChanged = [this] { layoutRow(); };
        return icon;
    };
    m_volume = statusIcon("volume", Panel::Volume, MenuBar::Control::Sound);
    m_bluetooth = statusIcon("bluetooth", Panel::Bluetooth, MenuBar::Control::Bluetooth);
    m_network = statusIcon("network", Panel::Network, MenuBar::Control::WiFi);
    m_battery = statusIcon("battery", Panel::Battery, MenuBar::Control::Battery);
    m_battery->setIconWidth(BarContext::kIconSize + 6);
    // The Control Center's icon opens its dropdown on a right click, and the
    // panel on a left click.
    m_control = m_root->addChild<StatusIcon>(this);
    m_control->setName("control");
    m_control->setIconName("control");
    m_control->onClicked = [this](const ui::PointerEvent &event) {
        if (event.button == ui::MouseButton::Right) {
            toggleControlCenterMenu(m_control);
            return;
        }
        togglePanel(Panel::ControlCenter);
    };
    m_control->onPreferredWidthChanged = [this] { layoutRow(); };

    // Caffeine holds off idle dimming and sleep; the camera opens Cutefish's
    // own screenshot tool.
    m_caffeine = m_root->addChild<StatusIcon>(this);
    m_caffeine->setName("caffeine");
    m_caffeine->setIconName("caffeine");
    m_caffeine->onClicked = [this](const ui::PointerEvent &event) {
        if (event.button == ui::MouseButton::Right) {
            toggleControlMenu(m_caffeine, MenuBar::Control::Caffeine);
            return;
        }
        closePopups();
        toggleCaffeine();
    };
    m_caffeine->onPreferredWidthChanged = [this] { layoutRow(); };
    m_screenshot = m_root->addChild<StatusIcon>(this);
    m_screenshot->setName("screenshot");
    m_screenshot->setIconName("screenshot");
    m_screenshot->onClicked = [this](const ui::PointerEvent &event) {
        if (event.button == ui::MouseButton::Right) {
            toggleControlMenu(m_screenshot, MenuBar::Control::Screenshot);
            return;
        }
        takeScreenshot();
    };
    m_screenshot->onPreferredWidthChanged = [this] { layoutRow(); };
    // Tiling switches the window manager's tiling mode, like the Control
    // Center's tile.
    m_tiling = m_root->addChild<StatusIcon>(this);
    m_tiling->setName("tiling");
    m_tiling->setIconName("tiling");
    m_tiling->onClicked = [this](const ui::PointerEvent &event) {
        if (event.button == ui::MouseButton::Right) {
            toggleControlMenu(m_tiling, MenuBar::Control::Tiling);
            return;
        }
        closePopups();
        toggleTiling();
    };
    m_tiling->onPreferredWidthChanged = [this] { layoutRow(); };

    m_clock = m_root->addChild<ClockItem>(this);
    m_clock->onClicked = [this](const ui::PointerEvent &) { togglePanel(Panel::NotificationCenter); };
    m_clock->onPreferredWidthChanged = [this] { layoutRow(); };

    // The bar's own icons: hold one still, then drag it along the bar to
    // change its order.
    const auto reorderable = [this](BarItem *item) {
        item->setDraggable(true);
        item->onDragStart = [this, item] {
            m_draggedBarItem = item;
            if (m_lensEnabled) {
                m_magnifier.leave();
                lensMoved();
            }
            beginBarDrag(item);
        };
        item->onDragMove = [this, item](ui::PointF position) {
            if (m_draggedBarItem == item) {
                m_dragPoint = item->mapToWindow(position);
                updateBarDrag();
                if (m_root)
                    m_root->requestLayout();
            }
        };
        item->onDragEnd = [this, item](ui::PointF position) {
            if (m_draggedBarItem != item)
                return;
            m_dragPoint = item->mapToWindow(position);
            finishBarDrag(item);
            endBarDrag(item);
        };
    };
    for (BarItem *item : {static_cast<BarItem *>(m_volume), static_cast<BarItem *>(m_bluetooth),
                          static_cast<BarItem *>(m_network), static_cast<BarItem *>(m_battery),
                          static_cast<BarItem *>(m_control), static_cast<BarItem *>(m_caffeine),
                          static_cast<BarItem *>(m_tiling), static_cast<BarItem *>(m_screenshot),
                          static_cast<BarItem *>(m_clock)})
        reorderable(item);

    m_window->setContentView(std::move(root));
    m_magnificationFrames = std::make_unique<MagnificationFrames>(this);

    m_clockFd = timerfd_create(CLOCK_REALTIME, TFD_CLOEXEC | TFD_NONBLOCK);
    if (m_clockFd >= 0) {
        m_clockWatch = core::mainLoop()->watch(m_clockFd, EPOLLIN, [this](uint32_t) {
            uint64_t expirations = 0;
            // Fails with ECANCELED when the system time was set.
            [[maybe_unused]] const ssize_t size = read(m_clockFd, &expirations, sizeof(expirations));
            updateClock();
        });
    }
    m_subscriptions.push_back(m_menuBar->timeFormatChanged.connect([this] { updateClock(); }));
    m_subscriptions.push_back(m_menuBar->barOrderChanged.connect([this] {
        m_barOrder = m_menuBar->barOrder();
        applyBarOrder();
        layoutRow();
    }));

    Battery &battery = m_menuBar->battery();
    m_subscriptions.push_back(battery.changed.connect([this] { updateBattery(); }));
    m_subscriptions.push_back(battery.showPercentageChanged.connect([this] { updateBattery(); }));
    m_subscriptions.push_back(m_menuBar->powerProfiles().activeProfileChanged.connect([this] { updateBattery(); }));
    if (wm::WindowManager *wm = m_shell->windowManager()) {
        m_subscriptions.push_back(wm->tilingEnabledChanged.connect([this] { updateTiling(); }));
        m_subscriptions.push_back(wm->tilingModeChanged.connect([this] { updateTiling(); }));
        // Apply a layout that the settings file loaded before this connection.
        if (wm->tilingMode() != m_menuBar->tilingMode())
            wm->setTilingMode(m_menuBar->tilingMode());
    }
    m_subscriptions.push_back(m_menuBar->tilingModeChanged.connect([this] {
        if (wm::WindowManager *wm = m_shell->windowManager(); wm && wm->tilingMode() != m_menuBar->tilingMode())
            wm->setTilingMode(m_menuBar->tilingMode());
        updateTiling();
    }));
    m_subscriptions.push_back(m_menuBar->controlsChanged.connect([this] {
        updateBattery();
        updateIndicators();
    }));

    m_subscriptions.push_back(m_menuBar->backgroundChanged.connect([this] {
        updateLook();
        updatePlateBlur();
    }));
    m_subscriptions.push_back(m_menuBar->glassBackgroundChanged.connect([this] {
        m_blurPlate = invalidPlate();
        updateGeometry();
        updateLook();
        layoutRow();
    }));
    m_subscriptions.push_back(m_backdrop->changed.connect([this] { updateLook(); }));
    if (bus)
        setDeviceUsage(DeviceUsage::create(&m_shell->tasks()));
    m_subscriptions.push_back(m_shell->outputsChanged.connect([this] { updateGeometry(); }));
    m_subscriptions.push_back(m_window->mappedChanged.connect([this] { updateLook(); }));

    m_subscriptions.push_back(m_menuBar->lookChanged.connect([this] {
        m_blurPlate = invalidPlate();
        updateGeometry();
        updateMagnification();
        updateLook();
        layoutRow();
    }));

    updateGeometry();
    updateMagnification();
    updateBattery();
    updateIndicators();
    updateLook();
    updateClock();
    m_window->show();
    if (wm::StatusItems *items = m_shell->windowManager() ? m_shell->windowManager()->statusItems() : nullptr) {
        items->setBar(m_window->surface(), m_window->shellSurface());
        m_subscriptions.push_back(items->committed.connect([this] { m_window->requestFrame(); }));
        updateStatusItemLimits();
        updateLook();
    }
}

MenuBarWindow::~MenuBarWindow()
{
    setLevelPopup(nullptr);
    if (m_controlMenu) {
        m_controlMenu->onClosed = nullptr;
        m_controlMenu->close();
    }
    m_subscriptions.clear();
    m_panelSubscriptions.clear();
    m_indicatorsChanged.reset();
    m_deviceUsageChanged.reset();
    m_backdrop->follow(nullptr);
    if (wm::StatusItems *items = m_shell->windowManager() ? m_shell->windowManager()->statusItems() : nullptr)
        items->setBar(nullptr, nullptr);
    m_magnificationFrames.reset();
    m_window.reset();
    if (m_clockWatch)
        core::mainLoop()->unwatch(m_clockWatch);
    if (m_clockFd >= 0)
        close(m_clockFd);
}

void MenuBarWindow::updateGeometry()
{
    const Shell::Output *output = m_shell->output({});
    if (!output)
        return;
    const int barHeight = m_menuBar->height();
    const bool floating = m_menuBar->isGlassBackgroundShown() && m_menuBar->style() == MenuBar::Style::Floating;
    const int margin = floating ? 8 : 0;
    const int top = floating ? 4 : 0;
    // While an item is held the window reaches below the bar, without taking
    // any more room from windows, so the lifted item can float free.
    const int lift = m_draggedBarItem ? kDragLift : 0;
    const int body = std::max(1, barHeight - top);
    m_window->setOutput(output->name);
    m_window->setGeometry(base::Rect(output->bounds.x() + margin, output->bounds.y() + top,
                                     output->bounds.width() - 2 * margin, body + lift));
    // The zone is the drawn bottom edge of the bar (without the lift): a
    // floating bar that sits lower moves the zone down with it, so the gap the
    // tiler keeps below the bar never gets smaller.
    m_window->setExclusiveZone(wm::ScreenEdge::Top, top + body);
    updateStatusItemLimits();
    updatePlateBlur();
}

void MenuBarWindow::updateStatusItemLimits()
{
    wm::StatusItems *items = m_shell->windowManager() ? m_shell->windowManager()->statusItems() : nullptr;
    if (!items || !m_window)
        return;
    const base::Rect geometry = m_window->geometry();
    const int height = m_menuBar->height();
    items->setBarOrigin(geometry.topLeft());
    items->setLimits(height, std::max(height, geometry.width() / 3));
}

void MenuBarWindow::setWallpaper(Wallpaper *wallpaper)
{
    if (m_wallpaper)
        m_wallpaper->setGradientSuppressed(false);
    m_wallpaper = wallpaper;
    if (m_wallpaper)
        m_wallpaper->setGradientSuppressed(m_menuBar->isBackgroundShown() || !m_menuBar->isGlassBackgroundShown());
    m_backdrop->follow(wallpaper);
}

void MenuBarWindow::setDockWindow(DockWindow *dockWindow)
{
    m_dockWindow = dockWindow;
    if (m_dockWindow)
        m_subscriptions.push_back(
                m_dockWindow->dock().settings().glassTintChanged.connect([this] { updateGlass(); }));
    m_subscriptions.push_back(m_shell->styleChanged.connect([this] { updateGlass(); }));
    updateLook();
}

bool MenuBarWindow::lightContents() const
{
    return m_lightContents;
}

bool MenuBarWindow::panelOpen() const
{
    for (MenuBarPanels *panels : m_panels) {
        for (Panel panel : {Panel::ControlCenter, Panel::Network, Panel::Bluetooth, Panel::Volume, Panel::Battery,
                            Panel::NotificationCenter}) {
            if (panels->hasPanel(panel) && panels->isOpen(panel))
                return true;
        }
    }
    return false;
}

void MenuBarWindow::updateLook()
{
    const bool dark = ui::Theme::current().darkMode;
    const bool opaque = render::opaqueBackdrop().has_value();
    bool light = m_backdrop->isValid() ? m_backdrop->useLightForeground() : dark;
    m_fill = {0, 0, 0, 0};
    const bool glass = m_menuBar->isGlassBackgroundShown();
    if (glass && m_dockWindow) {
        // The whole bar is drawn with the dock's glass material. Its contents
        // keep contrast with the wallpaper behind that glass.
        if (m_backdrop->isValid()) {
            const ui::Color mean = m_backdrop->meanColor();
            light = BarBackdrop::prefersWhite(BarBackdrop::relativeLuminance(mean.r, mean.g, mean.b));
        } else {
            light = dark;
        }
    } else if (opaque) {
        // Glass background off, or no dock glass behind the bar: the stock
        // Cutefish bar. Without a fill of its own it stays transparent over
        // the wallpaper; the background switch adds the stock blurred fill.
        m_fill = dark ? ui::Color::rgb(0x202020) : ui::Color::rgb(0xDADADA);
        light = dark;
    } else if (m_menuBar->isBackgroundShown()) {
        // The contents are judged against the fill, the wallpaper's mean
        // color, not against the texture the bare bar would show.
        const ui::Color mean = m_backdrop->isValid() ? m_backdrop->meanColor()
                : dark                                ? ui::Color::rgb(0x1E1E1E)
                                                      : ui::Color::rgb(0xF6F6F6);
        m_fill = mean.withAlpha(kBackgroundAlpha);
        light = BarBackdrop::prefersWhite(BarBackdrop::relativeLuminance(mean.r, mean.g, mean.b));
    }
    // With the glass background off the bar is the stock Cutefish bar: no
    // fill of its own and no top gradient over the wallpaper.
    if (m_wallpaper)
        m_wallpaper->setGradientSuppressed(m_menuBar->isBackgroundShown() || !glass || m_dockWindow);
    m_window->window()->setBackgroundColor(m_fill);
    m_lightContents = light;
    if (m_appMenus)
        m_appMenus->barChanged();
    m_tray->barChanged();
    m_statusItems->barChanged();
    if (wm::StatusItems *items = m_shell->windowManager() ? m_shell->windowManager()->statusItems() : nullptr) {
        items->setAppearance(light, textColor().argb());
    }
    for (StatusIcon *icon : {m_volume, m_bluetooth, m_network, m_battery, m_control, m_caffeine, m_tiling,
                             m_screenshot})
        icon->updateLook();
    m_clock->updateLook();
    m_recording->updateLook();
    m_agentControl->updateLook();
    updateCaffeine();
    updateTiling();
    updatePlateBlur();
}

void MenuBarWindow::updateGlass()
{
    m_blurPlate = invalidPlate();
    updatePlateBlur();
}

void MenuBarWindow::platePainted()
{
    updatePlateBlur();
}

static const BarItem *findPlate(const ui::View *view)
{
    if (!view->isVisible())
        return nullptr;
    if (const auto *item = dynamic_cast<const BarItem *>(view); item && item->isPlateShown())
        return item;
    for (const auto &child : view->children()) {
        if (const BarItem *item = findPlate(child.get()))
            return item;
    }
    return nullptr;
}

void MenuBarWindow::updatePlateBlur()
{
    if (!m_window || !m_root)
        return;
    if (!m_menuBar->isGlassBackgroundShown()) {
        // Glass background off: the stock Cutefish bar. No glass lens and no
        // drop under a held item. "Show menu bar background" still blurs the
        // whole bar, and a checked or open item still gets its stock plate.
        m_dragGlassDrop = {};
        if (m_menuBar->isBackgroundShown()) {
            const base::Size size = m_window->geometry().size();
            const ui::RectF bar {0, 0, double(size.width()), double(size.height())};
            if (bar == m_blurPlate)
                return;
            m_blurPlate = bar;
            m_window->setBackgroundBlur(base::Rect(0, 0, size.width(), size.height()), 0);
            return;
        }
        const BarItem *item = findPlate(m_root);
        ui::RectF plate = item ? item->plateRect() : ui::RectF();
        if (plate.width > 0 && plate.height > 0) {
            const ui::PointF origin = item->mapToWindow({plate.x, plate.y});
            const ui::PointF corner = item->mapToWindow({plate.x + plate.width, plate.y + plate.height});
            plate = {origin.x, origin.y, corner.x - origin.x, corner.y - origin.y};
        } else {
            plate = {};
        }
        if (plate == m_blurPlate)
            return;
        m_blurPlate = plate;
        if (plate.width <= 0) {
            m_window->setBackgroundBlur(base::Rect(), 0);
            return;
        }
        const double radius = ui::Theme::current().smallRadius;
        const int left = int(std::floor(plate.x));
        const int top = int(std::floor(plate.y));
        const base::Rect rect(left, top, int(std::ceil(plate.x + plate.width)) - left,
                              int(std::ceil(plate.y + plate.height)) - top);
        ui::Path shape;
        shape.addRoundedRect(plate, radius, radius);
        m_window->setBackgroundBlur(rect, int(std::lround(radius)), {}, shape);
        return;
    }
    if (m_draggedBarItem) {
        // The bar keeps its glass while an item is held: the glass shape bends
        // around the held item and the drop it floats in, so the blur stays
        // behind both as the drop moves along the bar.
        const base::Size size = m_window->geometry().size();
        if (size.isEmpty())
            return;
        const double barHeight = m_dragBarHeight > 0 ? m_dragBarHeight : double(size.height());
        const double barRadius = m_menuBar->style() == MenuBar::Style::Floating ? 12.0 : 0.0;
        const ui::RectF drop = m_dragDroplet;
        const bool dark = ui::Theme::current().darkMode;
        const bool opaque = render::opaqueBackdrop().has_value();
        if (drop.width > 0) {
            if (drop == m_dragGlassDrop && barRadius == m_dragGlassRadius && barHeight == m_dragGlassBar
                && dark == m_glassDark && opaque == m_glassOpaque)
                return;
        } else if (!m_dockWindow) {
            // Nothing laid out yet and no dock glass behind the bar: leave the
            // window as it is until the first drag layout.
            return;
        } else {
            // The rest glass already covers the bar alone.
            return;
        }
        m_dragGlassDrop = drop;
        m_dragGlassRadius = barRadius;
        m_dragGlassBar = barHeight;
        m_glassDark = dark;
        m_glassOpaque = opaque;
        m_blurPlate = {};
        render::GlassParams glass;
        if (m_dockWindow) {
            glass = m_dockWindow->glassForTint(m_menuBar->glassTint());
        } else {
            glass = dark ? popupGlass(0.17, 0.17, 0.19, 0.6) : popupGlass(1, 1, 1, 0.6);
            glass.rim = glassFixed(1.0);
        }
        const ui::Path shape = barDragGlassShape(double(size.width()), barHeight, barRadius, drop);
        m_window->setBackgroundBlur(base::Rect(0, 0, size.width(), int(std::lround(barHeight))),
                                    int(std::lround(barRadius)), glass, shape);
        return;
    }
    m_dragGlassDrop = {};
    if (m_dockWindow) {
        const base::Size size = m_window->geometry().size();
        const ui::RectF bar {0, 0, double(size.width()), double(size.height())};
        const bool dark = ui::Theme::current().darkMode;
        const bool opaque = render::opaqueBackdrop().has_value();
        const double radius = m_menuBar->style() == MenuBar::Style::Floating ? 12.0 : 0.0;
        if (bar == m_blurPlate && dark == m_glassDark && opaque == m_glassOpaque && radius == m_glassRadius)
            return;
        m_blurPlate = bar;
        m_glassDark = dark;
        m_glassOpaque = opaque;
        m_glassRadius = radius;
        m_window->setBackgroundBlur(base::Rect(0, 0, size.width(), size.height()), int(std::lround(radius)),
                                    m_dockWindow->glassForTint(m_menuBar->glassTint()));
        return;
    }
    if (m_menuBar->isBackgroundShown()) {
        const base::Size size = m_window->geometry().size();
        const ui::RectF bar {0, 0, double(size.width()), double(size.height())};
        if (bar == m_blurPlate)
            return;
        m_blurPlate = bar;
        m_window->setBackgroundBlur(base::Rect(0, 0, size.width(), size.height()), 0);
        return;
    }
    // A surface has one blur, so one plate shows at a time.
    const BarItem *item = findPlate(m_root);
    ui::RectF plate = item ? item->plateRect() : ui::RectF();
    if (plate.width > 0 && plate.height > 0) {
        const ui::PointF origin = item->mapToWindow({plate.x, plate.y});
        const ui::PointF corner = item->mapToWindow({plate.x + plate.width, plate.y + plate.height});
        plate = {origin.x, origin.y, corner.x - origin.x, corner.y - origin.y};
    } else {
        plate = {};
    }
    if (plate == m_blurPlate)
        return;
    m_blurPlate = plate;
    if (plate.width <= 0) {
        m_window->setBackgroundBlur(base::Rect(), 0);
        return;
    }
    const double radius = ui::Theme::current().smallRadius;
    const int left = int(std::floor(plate.x));
    const int top = int(std::floor(plate.y));
    const base::Rect rect(left, top, int(std::ceil(plate.x + plate.width)) - left,
                          int(std::ceil(plate.y + plate.height)) - top);
    ui::Path shape;
    shape.addRoundedRect(plate, radius, radius);
    m_window->setBackgroundBlur(rect, int(std::lround(radius)), {}, shape);
}

void MenuBarWindow::updateBattery()
{
    const Battery &battery = m_menuBar->battery();
    const bool powerSaver = m_menuBar->powerProfiles().activeProfile() == "power-saver";
    m_battery->showBattery(battery, battery.showPercentage(), powerSaver);
    if (!m_menuBar->isControlShown(MenuBar::Control::Battery))
        m_battery->setVisible(false);
    layoutRow();
}

void MenuBarWindow::setIndicators(MenuBarIndicators *indicators)
{
    m_indicatorsChanged.reset();
    m_indicators = indicators;
    if (m_indicators)
        m_indicatorsChanged = m_indicators->changed.connect([this] { updateIndicators(); });
    updateIndicators();
}

void MenuBarWindow::updateIndicators()
{
    const MenuBarIndicators::Audio audio = m_indicators ? m_indicators->audio() : MenuBarIndicators::Audio();
    m_volume->setVisible(audio.hasSink && m_menuBar->isControlShown(MenuBar::Control::Sound));
    const double level = audio.hasSink ? audio.volume * 100.0 : -1;
    const char *volumeIcon = level <= 0 ? "audio-volume-muted-symbolic"
            : level <= 25              ? "audio-volume-low-symbolic"
            : level <= 75              ? "audio-volume-medium-symbolic"
                                       : "audio-volume-high-symbolic";
    m_volume->setIconName(audio.hasSink && !audio.muted ? volumeIcon : "audio-volume-muted-symbolic");

    m_network->showNetwork(m_indicators ? m_indicators->network() : MenuBarIndicators::Network());
    if (!m_menuBar->isControlShown(MenuBar::Control::WiFi))
        m_network->setVisible(false);
    m_bluetooth->showBluetooth(m_indicators ? m_indicators->bluetooth() : MenuBarIndicators::Bluetooth());
    if (!m_menuBar->isControlShown(MenuBar::Control::Bluetooth))
        m_bluetooth->setVisible(false);
    m_caffeine->setVisible(m_menuBar->isControlShown(MenuBar::Control::Caffeine));
    m_tiling->setVisible(m_menuBar->isControlShown(MenuBar::Control::Tiling));
    m_screenshot->setVisible(m_menuBar->isControlShown(MenuBar::Control::Screenshot));

    layoutRow();
}

void MenuBarWindow::setDeviceUsage(std::unique_ptr<DeviceUsage> usage)
{
    m_deviceUsageChanged.reset();
    m_deviceUsage = std::move(usage);
    const auto update = [this] {
        const DeviceUsage *usage = m_deviceUsage.get();
        m_control->setIndicatorColor(usage && usage->camera()            ? std::optional<ui::Color>(ui::accent::green)
                                     : usage && usage->microphone()    ? std::optional<ui::Color>(ui::accent::orange)
                                     : usage && usage->systemAudio()   ? std::optional<ui::Color>(ui::accent::purple)
                                                                       : std::nullopt);
        layoutRow();
    };
    if (m_deviceUsage)
        m_deviceUsageChanged = m_deviceUsage->usesChanged.connect(update);
    update();
}

void MenuBarWindow::setRecording(bool recording)
{
    m_recording->setVisible(recording);
    layoutRow();
}

void MenuBarWindow::setAgentControl(bool active)
{
    m_agentControl->setVisible(active);
    layoutRow();
}

void MenuBarWindow::layoutRow()
{
    if (!m_clock)
        return;
    const auto preferred = [](ui::View *view, double width) {
        ui::LayoutHints hints;
        hints.preferredWidth = width;
        hints.fillHeight = true;
        if (view->layoutHints().preferredWidth != width || !view->layoutHints().fillHeight)
            view->setLayoutHints(hints);
    };
    preferred(m_recording, m_recording->preferredWidth());
    preferred(m_agentControl, m_agentControl->preferredWidth());
    m_statusItems->setVisible(m_statusItems->count() > 0);
    preferred(m_statusItems, m_statusItems->preferredWidth());
    m_tray->setVisible(m_tray->count() > 0);
    preferred(m_tray, m_tray->preferredWidth());
    for (StatusIcon *icon : {m_volume, m_bluetooth, m_network, m_battery, m_control, m_caffeine, m_tiling,
                             m_screenshot})
        preferred(icon, icon->preferredWidth());
    preferred(m_clock, m_clock->preferredWidth());
    m_root->requestLayout();
}

void MenuBarWindow::updateClock()
{
    const auto now = std::chrono::system_clock::now();
    const int64_t seconds = std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
    const base::Locale locale(m_menuBar->timeLocale());
    m_clock->setText(locale.toString(base::DateTime::fromSecondsSinceEpoch(seconds), m_menuBar->timeFormat()));
    armClock();
}

void MenuBarWindow::armClock()
{
    if (m_clockFd < 0)
        return;
    timespec now {};
    clock_gettime(CLOCK_REALTIME, &now);
    const time_t period = clock_format::showsSeconds(m_menuBar->timeFormat()) ? 1 : 60;
    itimerspec spec {};
    spec.it_value.tv_sec = (now.tv_sec / period + 1) * period;
    timerfd_settime(m_clockFd, TFD_TIMER_ABSTIME | TFD_TIMER_CANCEL_ON_SET, &spec, nullptr);
}

void MenuBarWindow::addPanels(MenuBarPanels *panels)
{
    if (!panels || std::find(m_panels.begin(), m_panels.end(), panels) != m_panels.end())
        return;
    m_panels.push_back(panels);
    m_panelSubscriptions.push_back(panels->panelsChanged.connect([this] { updateChecked(); }));
    updateChecked();
}

void MenuBarWindow::removePanels(MenuBarPanels *panels)
{
    const auto it = std::find(m_panels.begin(), m_panels.end(), panels);
    if (it == m_panels.end())
        return;
    m_panelSubscriptions.erase(m_panelSubscriptions.begin() + (it - m_panels.begin()));
    m_panels.erase(it);
    updateChecked();
}

MenuBarPanels *MenuBarWindow::panelsFor(Panel panel) const
{
    for (MenuBarPanels *panels : m_panels) {
        if (panels->hasPanel(panel))
            return panels;
    }
    return nullptr;
}

BarItem *MenuBarWindow::itemFor(Panel panel) const
{
    switch (panel) {
    case Panel::ControlCenter:
        return m_control;
    case Panel::Network:
        return m_network;
    case Panel::Bluetooth:
        return m_bluetooth;
    case Panel::Volume:
        return m_volume;
    case Panel::Battery:
        return m_battery;
    case Panel::NotificationCenter:
        return m_clock;
    }
    return nullptr;
}

void MenuBarWindow::updateChecked()
{
    for (Panel panel : {Panel::ControlCenter, Panel::Network, Panel::Bluetooth, Panel::Volume, Panel::Battery,
                        Panel::NotificationCenter}) {
        MenuBarPanels *panels = panelsFor(panel);
        const bool level = (panel == Panel::Volume && m_levelItem == Item::Sound)
                || (panel == Panel::ControlCenter && m_levelItem == Item::ControlCenter);
        itemFor(panel)->setChecked(level || (panels && panels->isOpen(panel)));
    }
}

void MenuBarWindow::setLevelPopup(MenuBarLevelPopup *popup)
{
    if (popup == m_levelPopup)
        return;
    if (m_levelPopup)
        m_levelPopup->setBarItems(nullptr);
    m_levelPopup = popup;
    if (m_levelPopup)
        m_levelPopup->setBarItems(this);
}

std::optional<base::Rect> MenuBarWindow::levelAnchor(Item item) const
{
    const StatusIcon *icon = item == Item::Sound ? m_volume : m_control;
    if (!icon || !icon->isVisible() || icon->geometry().width <= 0)
        return std::nullopt;
    const ui::PointF origin = icon->mapToWindow({0, 0});
    return base::Rect(int(std::lround(origin.x)), int(std::lround(origin.y)),
                      int(std::lround(icon->geometry().width)), int(std::lround(icon->geometry().height)));
}

bool MenuBarWindow::showsLevelControls(Level level) const
{
    const auto open = [this](Panel panel) {
        const MenuBarPanels *panels = panelsFor(panel);
        return panels && panels->isOpen(panel);
    };
    return open(Panel::ControlCenter) || (level == Level::Volume && open(Panel::Volume));
}

void MenuBarWindow::showLevel(std::optional<Item> item)
{
    if (item == m_levelItem)
        return;
    m_levelItem = item;
    updateChecked();
}

void MenuBarWindow::togglePanel(Panel panel)
{
    MenuBarPanels *panels = panelsFor(panel);
    if (!panels)
        return;
    const bool wasOpen = panels->isOpen(panel);
    closePopups();
    if (wasOpen)
        return;
    BarItem *item = itemFor(panel);
    const ui::PointF origin = item->mapToWindow({0, 0});
    const base::Rect anchor(int(std::lround(origin.x)), int(std::lround(origin.y)),
                            int(std::lround(item->geometry().width)), int(std::lround(item->geometry().height)));
    panels->openPanel(panel, m_window.get(), anchor);
}

void MenuBarWindow::closePanels()
{
    for (MenuBarPanels *panels : m_panels)
        panels->closePanels();
}

void MenuBarWindow::toggleControlMenu(StatusIcon *icon, MenuBar::Control control)
{
    const bool wasOpen = m_controlMenu && m_controlMenu->isOpen() && m_controlMenuIcon == icon;
    closePopups();
    if (wasOpen)
        return;

    // The previous menu goes on the next loop turn: it may be closing.
    if (m_controlMenu) {
        m_controlMenu->onClosed = nullptr;
        core::mainLoop()->post([menu = std::shared_ptr<ui::Menu>(std::move(m_controlMenu))] {});
    }
    m_controlMenu = std::make_unique<ui::Menu>();
    ui::Menu &menu = *m_controlMenu;
    if (control == MenuBar::Control::Battery) {
        Battery &battery = m_menuBar->battery();
        const size_t percentage = menu.addItem(tr("Show Percentage"),
                                               [&battery] { battery.setShowPercentage(!battery.showPercentage()); });
        menu.setItemChecked(percentage, battery.showPercentage());
        menu.addSeparator();
    }
    if (control == MenuBar::Control::Tiling) {
        const wm::WindowManager *wm = m_shell->windowManager();
        const wm::TilingMode current = wm ? wm->tilingMode() : wm::TilingMode::Grid;
        menu.setItemEnabled(menu.addItem(tr("Layout"), {}), false);
        const struct {
            wm::TilingMode mode;
            const char *label;
        } layouts[] = {
            {wm::TilingMode::Grid, "Grid"},
            {wm::TilingMode::Columns, "Columns"},
            {wm::TilingMode::Rows, "Rows"},
            {wm::TilingMode::MainStack, "Main + Stack"},
        };
        for (const auto &layout : layouts) {
            const size_t item = menu.addItem(tr(layout.label), [this, mode = layout.mode] { selectTilingMode(mode); });
            menu.setItemChecked(item, current == layout.mode);
        }
        menu.addSeparator();
    }
    menu.addItem(tr("Remove"), [menuBar = m_menuBar.get(), control] { menuBar->setControlShown(control, false); });
    menu.onClosed = [this] {
        if (StatusIcon *icon = std::exchange(m_controlMenuIcon, nullptr))
            icon->setContextMenuPressed(false);
    };

    m_controlMenuIcon = icon;
    icon->setContextMenuPressed(true);
    menu.setAvailableGeometry(availableGeometry());
    menu.popupAt(icon->window(), icon->mapToWindow({icon->leftInset(), icon->geometry().height + kMenuGap}));
}

void MenuBarWindow::toggleControlCenterMenu(StatusIcon *icon)
{
    const bool wasOpen = m_controlMenu && m_controlMenu->isOpen() && m_controlMenuIcon == icon;
    closePopups();
    if (wasOpen)
        return;

    // The previous menu goes on the next loop turn: it may be closing.
    if (m_controlMenu) {
        m_controlMenu->onClosed = nullptr;
        core::mainLoop()->post([menu = std::shared_ptr<ui::Menu>(std::move(m_controlMenu))] {});
    }
    m_controlMenu = std::make_unique<ui::Menu>();
    ui::Menu &menu = *m_controlMenu;
    const auto afterMenu = [this](std::function<void()> action) {
        return [this, alive = std::weak_ptr<bool>(m_alive), action = std::move(action)] {
            // After the menu closes on its own: closing it in the action could
            // cut the activation short.
            core::mainLoop()->post([this, alive, action = std::move(action)] {
                if (alive.lock())
                    action();
            });
        };
    };
    menu.addItem(tr("Edit Controls"), afterMenu([this] {
        MenuBarPanels *panels = panelsFor(Panel::ControlCenter);
        if (!panels)
            return;
        if (!panels->isOpen(Panel::ControlCenter))
            togglePanel(Panel::ControlCenter);
        if (auto *centre = dynamic_cast<ControlCenter *>(panels))
            centre->setEditing(true);
    }));
    menu.addSeparator();
    menu.addItem(tr("Menu Bar Settings…"), [shell = m_shell] { shell->openSettings({"-m", "menubar"}); });
    menu.onClosed = [this] {
        if (StatusIcon *closed = std::exchange(m_controlMenuIcon, nullptr))
            closed->setContextMenuPressed(false);
    };

    m_controlMenuIcon = icon;
    icon->setContextMenuPressed(true);
    menu.setAvailableGeometry(availableGeometry());
    menu.popupAt(icon->window(), icon->mapToWindow({icon->leftInset(), icon->geometry().height + kMenuGap}));
}

void MenuBarWindow::closeControlMenu()
{
    if (m_controlMenu && m_controlMenu->isOpen())
        m_controlMenu->close();
}

void MenuBarWindow::closePopups()
{
    if (m_levelPopup)
        m_levelPopup->dismiss();
    closePanels();
    closeControlMenu();
    if (m_barMenu && m_barMenu->isOpen())
        m_barMenu->close();
    if (m_appMenus)
        m_appMenus->closeMenu();
    m_tray->closeMenu();
}

void MenuBarWindow::openBarMenu(ui::PointF windowPosition)
{
    closePopups();
    // The previous menu goes on the next loop turn: it may be closing.
    if (m_barMenu) {
        m_barMenu->onClosed = nullptr;
        core::mainLoop()->post([menu = std::shared_ptr<ui::Menu>(std::move(m_barMenu))] {});
    }
    m_barMenu = std::make_unique<ui::Menu>();
    m_barMenu->addItem(tr("Menu Bar Settings…"), [shell = m_shell] { shell->openSettings({"-m", "menubar"}); });
    m_barMenu->setAvailableGeometry(availableGeometry());
    m_barMenu->popupAt(m_window->window(), windowPosition);
}

MenuBarAppMenusHost MenuBarWindow::appMenusHost()
{
    MenuBarAppMenusHost host;
    host.bar = this;
    host.menuBar = m_menuBar.get();
    host.closePanels = [this] {
        closePanels();
        closeControlMenu();
    };
    host.closeTrayMenu = [this] { m_tray->closeMenu(); };
    host.availableGeometry = [this] { return availableGeometry(); };
    return host;
}

void MenuBarWindow::setAppMenus(std::unique_ptr<MenuBarAppMenus> appMenus)
{
    if (m_appMenus) {
        m_appMenus->closeMenu();
        m_appMenus->setVisible(false);
        std::shared_ptr<ui::View> retired(m_menuSlot->takeChild(m_appMenus));
        core::mainLoop()->post([retired] {});
        m_appMenus = nullptr;
    }
    if (!appMenus)
        return;
    m_appMenus = appMenus.get();
    m_menuSlot->addChild(std::move(appMenus));
    m_appMenus->barChanged();
    m_menuSlot->requestLayout();
}

std::vector<BarItem *> MenuBarWindow::barItems() const
{
    return {m_recording, m_agentControl, m_volume, m_bluetooth, m_network, m_battery, m_control,
            m_caffeine,  m_tiling,       m_screenshot, m_clock};
}

BarItem *MenuBarWindow::barItemForId(const std::string &id) const
{
    for (BarItem *item : barItems()) {
        if (item && item->name() == id)
            return item;
    }
    return nullptr;
}

void MenuBarWindow::applyBarOrder()
{
    if (!m_root)
        return;
    const std::vector<std::string> defaults = MenuBar::defaultBarOrder();
    const auto reorderable = [&defaults](const std::string &id) {
        return std::find(defaults.begin(), defaults.end(), id) != defaults.end();
    };
    std::vector<std::string> current;
    for (const auto &child : m_root->children()) {
        if (reorderable(child->name()))
            current.push_back(child->name());
    }
    if (current == m_barOrder)
        return;

    std::vector<ui::View *> pending;
    for (const auto &child : m_root->children()) {
        if (reorderable(child->name()))
            pending.push_back(child.get());
    }
    std::vector<std::pair<std::string, std::unique_ptr<ui::View>>> taken;
    for (ui::View *view : pending) {
        std::unique_ptr<ui::View> owned = m_root->takeChild(view);
        if (owned)
            taken.emplace_back(owned->name(), std::move(owned));
    }
    const auto readd = [this, &taken](const std::string &id) {
        const auto it = std::find_if(taken.begin(), taken.end(),
                                     [&id](const auto &entry) { return entry.first == id; });
        if (it == taken.end())
            return;
        m_root->addChild(std::move(it->second));
        taken.erase(it);
    };
    for (const std::string &id : m_barOrder)
        readd(id);
    for (auto &entry : taken)
        m_root->addChild(std::move(entry.second));
    m_root->requestLayout();
}

void MenuBarWindow::beginBarDrag(BarItem *item)
{
    if (!m_root || !item)
        return;
    // No lens under the pointer while an item is held.
    for (BarItem *other : barItems()) {
        if (other)
            other->setMagnify(1.0);
    }
    if (m_statusItems) {
        for (StatusItemSlot *slot : m_statusItems->slots())
            slot->setMagnify(1.0);
    }
    if (m_tray) {
        for (int row = 0; row < m_tray->count(); ++row) {
            if (TrayItemView *trayItem = m_tray->item(row))
                trayItem->setMagnify(1.0);
        }
    }

    m_dragSlots.clear();
    m_dragFixedCount = 0;
    m_dragReorderable = isBarOrderItem(item->name());
    m_dragRest = item->geometry();
    m_dragGapWidth = m_dragRest.width;
    for (const auto &owned : m_root->children()) {
        ui::View *child = owned.get();
        if (!child->isVisible() || child == m_menuSlot || child == item)
            continue;
        BarDragSlot slot;
        slot.view = child;
        slot.rest = child->geometry();
        slot.currentX = slot.rest.x;
        slot.targetX = slot.rest.x;
        slot.fixed = !isBarOrderItem(child->name());
        if (slot.fixed && m_dragFixedCount == int(m_dragSlots.size()))
            ++m_dragFixedCount;
        m_dragSlots.push_back(slot);
    }
    // The gap starts at the item's own place among the reorderable icons.
    m_dragIndex = 0;
    if (m_dragReorderable) {
        bool found = false;
        for (const std::string &id : m_barOrder) {
            if (id == item->name()) {
                found = true;
                break;
            }
            for (const BarDragSlot &slot : m_dragSlots) {
                if (!slot.fixed && slot.view->name() == id) {
                    ++m_dragIndex;
                    break;
                }
            }
        }
        if (!found)
            m_dragIndex = std::max(0, int(m_dragSlots.size()) - m_dragFixedCount);
    }
    m_dragBarHeight = m_root->geometry().height;
    if (m_dragBarHeight <= 0)
        m_dragBarHeight = m_menuBar->height();
    const ui::PointF origin = item->mapToWindow({0, 0});
    const ui::PointF pointer = item->mapToWindow(item->pressPosition());
    const ui::PointF centre {origin.x + item->geometry().width / 2, origin.y + item->geometry().height / 2};
    m_dragGrab = {centre.x - pointer.x, centre.y - pointer.y};
    m_dragPoint = pointer;
    m_dragLift = 0;
    m_lastDragTickMs = 0;
    m_dragDroplet = {};
    m_dragCentre = {};
    m_dragGlassDrop = {};
    m_dragGlassRadius = -1;
    m_dragGlassBar = -1;
    m_root->raiseChild(item);
    // The drop and the preview are ready before the window grows and lays out.
    updateBarDrag();
    updateGeometry();
    updateBarDrag();
    m_root->requestLayout();
    lensMoved();
}

void MenuBarWindow::endBarDrag(BarItem *item)
{
    if (item)
        item->setTransform({});
    m_dragSlots.clear();
    m_dragFixedCount = 0;
    m_dragIndex = 0;
    m_dragReorderable = false;
    m_dragGapWidth = 0;
    m_dragGrab = {};
    m_dragBarHeight = 0;
    m_dragDroplet = {};
    m_dragCentre = {};
    m_dragLift = 0;
    m_lastDragTickMs = 0;
    m_dragGlassDrop = {};
    m_dragGlassRadius = -1;
    m_dragGlassBar = -1;
    m_blurPlate = invalidPlate();
    updateGeometry();
    // A raised item may have kept its place; put the children back in the
    // saved order either way.
    applyBarOrder();
    layoutRow();
}

void MenuBarWindow::finishBarDrag(BarItem *item)
{
    m_draggedBarItem = nullptr;
    if (!m_root || !item)
        return;
    const std::string id = item->name();
    if (!isBarOrderItem(id))
        return;

    // The order the parting icons were showing: the gap preview is the result.
    std::vector<std::string> others;
    const int fixed = std::clamp(m_dragFixedCount, 0, int(m_dragSlots.size()));
    for (int i = fixed; i < int(m_dragSlots.size()); ++i)
        others.push_back(m_dragSlots[size_t(i)].view->name());
    std::vector<std::string> order = m_barOrder;
    std::erase(order, id);
    const size_t position = size_t(std::clamp(m_dragIndex, 0, int(others.size())));
    if (position < others.size()) {
        const auto it = std::find(order.begin(), order.end(), others[position]);
        if (it != order.end())
            order.insert(it, id);
        else
            order.push_back(id);
    } else {
        // Past every visible icon: after the last one, keeping hidden ones last.
        size_t after = order.size();
        for (size_t i = 0; i < order.size(); ++i) {
            BarItem *other = barItemForId(order[i]);
            if (other && other->isVisible() && other->geometry().width > 0)
                after = i + 1;
        }
        order.insert(order.begin() + long(after), id);
    }
    if (order == m_barOrder)
        return;
    m_barOrder = order;
    applyBarOrder();
    layoutRow();
    m_menuBar->setBarOrder(m_barOrder);
}

void MenuBarWindow::updateBarDrag()
{
    if (!m_draggedBarItem || !m_root)
        return;
    const ui::RectF root = m_root->localRect();
    if (root.width <= 0 || root.height <= 0)
        return;
    const double barHeight = m_dragBarHeight > 0 ? m_dragBarHeight : root.height;
    const double lift = smoothStep(m_dragLift);
    const double scale = 1.0 + (kDragScale - 1.0) * lift;
    const double dropHeight = barHeight * scale + 2.0 * kDragPadY;
    const double dropWidth = std::max(m_dragGapWidth * scale + 2.0 * kDragPadX, dropHeight);
    const double halfHeight = dropHeight / 2.0;
    const double halfWidth = dropWidth / 2.0;
    ui::PointF target {m_dragPoint.x + m_dragGrab.x, m_dragPoint.y + m_dragGrab.y + kDragDrop * lift};
    target.x = std::clamp(target.x, halfWidth + 1.0, std::max(halfWidth + 1.0, root.width - halfWidth - 1.0));
    target.y = std::clamp(target.y, halfHeight + 1.0, std::max(halfHeight + 1.0, root.height - halfHeight - 1.0));
    m_dragCentre = target;
    m_dragDroplet = {target.x - halfWidth, target.y - halfHeight, dropWidth, dropHeight};

    if (!m_dragReorderable)
        return;
    const int fixed = std::clamp(m_dragFixedCount, 0, int(m_dragSlots.size()));
    const int count = int(m_dragSlots.size()) - fixed;
    double total = m_dragGapWidth;
    for (const BarDragSlot &slot : m_dragSlots)
        total += slot.rest.width;
    const double start = std::max(0.0, root.width - total);
    double fixedWidth = 0;
    for (int i = 0; i < fixed; ++i)
        fixedWidth += m_dragSlots[size_t(i)].rest.width;
    std::vector<double> prefix(size_t(count) + 1, 0.0);
    for (int i = 0; i < count; ++i)
        prefix[size_t(i) + 1] = prefix[size_t(i)] + m_dragSlots[size_t(fixed + i)].rest.width;
    const auto gapCentre = [&](int k) { return start + fixedWidth + prefix[size_t(k)] + m_dragGapWidth / 2.0; };
    int best = std::clamp(m_dragIndex, 0, count);
    double bestDistance = std::abs(target.x - gapCentre(best));
    for (int k = 0; k <= count; ++k) {
        const double distance = std::abs(target.x - gapCentre(k));
        // A little hysteresis keeps the preview from flickering at a boundary.
        if (distance + 2.0 < bestDistance) {
            best = k;
            bestDistance = distance;
        }
    }
    const bool changed = best != m_dragIndex;
    m_dragIndex = best;
    const int gap = fixed + m_dragIndex;
    double x = start;
    bool moving = false;
    for (int i = 0; i < int(m_dragSlots.size()); ++i) {
        if (i == gap)
            x += m_dragGapWidth;
        BarDragSlot &slot = m_dragSlots[size_t(i)];
        slot.targetX = x;
        if (std::abs(slot.targetX - slot.currentX) > 0.05)
            moving = true;
        x += slot.rest.width;
    }
    if (changed || moving)
        lensMoved();
}

void MenuBarWindow::applyBarDragLayout()
{
    if (!m_root || !m_draggedBarItem)
        return;
    const ui::RectF rootRect = m_root->localRect();
    const double barHeight = m_dragBarHeight > 0 ? m_dragBarHeight : rootRect.height;
    double total = m_dragGapWidth;
    for (const BarDragSlot &slot : m_dragSlots)
        total += slot.rest.width;
    const double start = std::max(0.0, rootRect.width - total);
    if (m_menuSlot)
        m_menuSlot->setGeometry({0, 0, start, barHeight});
    for (const BarDragSlot &slot : m_dragSlots)
        slot.view->setGeometry({slot.currentX, 0, slot.rest.width, barHeight});
    if (m_statusItems)
        m_statusItems->requestLayout();
    if (m_tray)
        m_tray->requestLayout();
    m_draggedBarItem->setGeometry({m_dragRest.x, 0, m_dragRest.width, barHeight});
    const double lift = smoothStep(m_dragLift);
    ui::Transform transform;
    transform.scale = 1.0 + (kDragScale - 1.0) * lift;
    transform.translation = {m_dragCentre.x - (m_dragRest.x + m_dragRest.width / 2.0),
                             m_dragCentre.y - barHeight / 2.0};
    m_draggedBarItem->setTransform(transform);
}

bool MenuBarWindow::stepBarDrag(double nowMs)
{
    if (!m_draggedBarItem || !m_root)
        return false;
    const double dt = m_lastDragTickMs > 0.0 ? std::clamp(nowMs - m_lastDragTickMs, 1.0, 64.0) : 16.0;
    m_lastDragTickMs = nowMs;
    bool changed = false;
    if (m_dragLift < 1.0) {
        m_dragLift = std::min(1.0, m_dragLift + dt / kDragLiftMs);
        changed = true;
    }
    const double blend = 1.0 - std::exp(-dt / kDragTauMs);
    for (BarDragSlot &slot : m_dragSlots) {
        const double delta = slot.targetX - slot.currentX;
        if (std::abs(delta) > 0.35) {
            slot.currentX += delta * blend;
            changed = true;
        } else if (slot.currentX != slot.targetX) {
            slot.currentX = slot.targetX;
            changed = true;
        }
    }
    if (changed) {
        updateBarDrag();
        m_root->requestLayout();
    }
    return m_dragLift < 1.0 || changed;
}

void MenuBarWindow::updateCaffeine()
{
    if (m_caffeine)
        m_caffeine->setChecked(m_shell->caffeineEnabled());
}

void MenuBarWindow::toggleCaffeine()
{
    m_shell->setCaffeine(!m_shell->caffeineEnabled());
    updateCaffeine();
}

void MenuBarWindow::updateTiling()
{
    if (!m_tiling)
        return;
    const wm::WindowManager *wm = m_shell->windowManager();
    m_tiling->setChecked(wm && wm->tilingEnabled());
}

void MenuBarWindow::toggleTiling()
{
    if (wm::WindowManager *wm = m_shell->windowManager())
        wm->setTilingEnabled(!wm->tilingEnabled());
    updateTiling();
}

void MenuBarWindow::selectTilingMode(wm::TilingMode mode)
{
    m_menuBar->setTilingMode(mode);
    if (wm::WindowManager *wm = m_shell->windowManager()) {
        if (wm->tilingMode() != mode)
            wm->setTilingMode(mode);
        if (!wm->tilingEnabled())
            wm->setTilingEnabled(true);
    }
    updateTiling();
}

void MenuBarWindow::takeScreenshot()
{
    base::dbus::Connection *bus = m_shell->bus();
    if (!bus)
        return;
    closePopups();
    bus->send(bus->newMethodCall("org.cutefish.Screenshot", "/Screenshot", "org.cutefish.Screenshot",
                                 "startCaptureMode"));
}

double MenuBarWindow::magnificationAt(double windowX) const
{
    if (m_draggedBarItem || !m_lensEnabled || m_lensPeak <= 1.0 || m_magnifier.amount() <= 0.0)
        return 1.0;
    // A raised-cosine lens three and a half 28-pixel slots wide, shaped like
    // the dock's displacement curve and eased by the same magnifier state.
    constexpr double kRadius = 3.5 * 28.0;
    const double distance = std::abs(windowX - m_magnifier.focus());
    if (distance >= kRadius)
        return 1.0;
    const double ease = 0.5 * (1.0 + std::cos(std::numbers::pi * distance / kRadius));
    return 1.0 + (m_lensPeak - 1.0) * m_magnifier.amount() * ease;
}

void MenuBarWindow::pointerMoved(double windowX)
{
    if (!m_lensEnabled || m_draggedBarItem)
        return;
    if (m_magnifier.track(windowX))
        lensMoved();
}

void MenuBarWindow::pointerLeft()
{
    if (m_draggedBarItem)
        return;
    if (m_magnifier.leave())
        lensMoved();
}

void MenuBarWindow::lensMoved()
{
    if (m_magnificationFrames)
        m_magnificationFrames->start();
}

bool MenuBarWindow::stepMagnification(double nowMs)
{
    m_magnifier.advance(nowMs);
    const bool dragMoving = stepBarDrag(nowMs);
    if (m_root)
        m_root->requestLayout();
    if (m_appMenus)
        m_appMenus->requestLayout();
    if (m_statusItems)
        m_statusItems->requestLayout();
    if (m_tray)
        m_tray->requestLayout();
    if (m_magnifier.isMoving() || dragMoving)
        return true;
    m_magnifier.stop();
    return false;
}

void MenuBarWindow::applyLensLayout()
{
    if (!m_root)
        return;
    // A held item floats over the bar in its own glass drop while the other
    // items part to open a gap where it will land.
    if (m_draggedBarItem) {
        applyBarDragLayout();
        return;
    }
    if (!m_statusItems || !m_tray || !m_clock)
        return;
    const ui::RectF rootRect = m_root->localRect();

    const bool active = m_lensEnabled && m_lensPeak > 1.0 && m_magnifier.amount() > 0.0;

    struct Slot {
        ui::View *view = nullptr;
        ui::RectF rest;
        double expanded = 0;
    };
    std::vector<Slot> slots;
    slots.reserve(m_root->children().size());
    double totalExpanded = 0;
    for (const auto &owned : m_root->children()) {
        ui::View *child = owned.get();
        if (child == m_menuSlot || !child->isVisible())
            continue;
        Slot slot;
        slot.view = child;
        slot.rest = child->geometry();
        if (child == m_statusItems) {
            double cursor = 0;
            for (StatusItemSlot *status : m_statusItems->slots()) {
                const double restWidth = m_statusItems->slotWidth(status);
                const double center = slot.rest.x + cursor + restWidth / 2;
                const double scale = active ? magnificationAt(m_root->mapToWindow({center, 0}).x) : 1.0;
                status->setMagnify(scale);
                slot.expanded += restWidth * scale;
                cursor += restWidth;
            }
            m_statusItems->requestLayout();
        } else if (child == m_tray) {
            for (int row = 0; row < m_tray->count(); ++row) {
                TrayItemView *item = m_tray->item(row);
                const double localX = slot.rest.width - SystemTrayView::kItemWidth * (row + 1);
                const double center = slot.rest.x + localX + SystemTrayView::kItemWidth / 2;
                const double scale = active ? magnificationAt(m_root->mapToWindow({center, 0}).x) : 1.0;
                item->setMagnify(scale);
                slot.expanded += SystemTrayView::kItemWidth * scale;
            }
            m_tray->requestLayout();
        } else if (auto *item = dynamic_cast<BarItem *>(child)) {
            const double center = slot.rest.x + slot.rest.width / 2;
            const double scale = active ? magnificationAt(m_root->mapToWindow({center, 0}).x) : 1.0;
            item->setMagnify(scale);
            slot.expanded = slot.rest.width * scale;
        } else {
            slot.expanded = slot.rest.width;
        }
        totalExpanded += slot.expanded;
        slots.push_back(slot);
    }

    // At rest the row keeps the exact rounded geometry RowLayout gave it.
    if (!active)
        return;
    if (m_menuSlot) {
        const ui::RectF rest = m_menuSlot->geometry();
        const double width = std::max(0.0, rootRect.width - totalExpanded);
        m_menuSlot->setGeometry({rest.x, rest.y, width, rest.height});
    }
    double x = rootRect.width - totalExpanded;
    for (Slot &slot : slots) {
        if (dynamic_cast<BarItem *>(slot.view)) {
            const double offset = (slot.expanded - slot.rest.width) / 2;
            slot.view->setGeometry({x + offset, slot.rest.y, slot.rest.width, slot.rest.height});
        } else {
            slot.view->setGeometry({x, slot.rest.y, slot.expanded, slot.rest.height});
        }
        x += slot.expanded;
    }
}

void MenuBarWindow::updateMagnification()
{
    const bool on = m_menuBar->magnification();
    const double height = m_window ? double(m_window->geometry().height()) : double(MenuBarWindow::kHeight);
    const double fit = std::max(1.0, height / BarContext::kIconSize);
    const double factor = on ? std::min(std::clamp(double(m_menuBar->magnifiedIconSize()) / BarContext::kIconSize, 1.0, 2.0),
                                         fit)
                             : 1.0;
    m_lensEnabled = on && factor > 1.0;
    m_lensPeak = factor;
    m_magnifier.setEnabled(m_lensEnabled);
    for (BarItem *item : barItems())
        item->setMagnify(1.0);
    if (m_root) {
        m_root->requestLayout();
        if (m_appMenus)
            m_appMenus->requestLayout();
        if (m_statusItems)
            m_statusItems->requestLayout();
        if (m_tray)
            m_tray->requestLayout();
    }
}

ui::RectF MenuBarWindow::availableGeometry() const
{
    const Shell::Output *output = m_shell->output(m_window->outputName());
    if (!output)
        return {};
    // The bar spans the whole output width, so only a top or bottom dock limits its menus.
    const base::Rect area = m_shell->workArea(*output);
    const base::Rect bounds = output->bounds;
    const base::Point origin = m_window->geometry().topLeft();
    return {double(bounds.x() - origin.x()), double(area.y() - origin.y()), double(bounds.width()),
            double(area.height())};
}

} // namespace cutefish::shell
