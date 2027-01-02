// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_MENUBAR_MENU_BAR_WINDOW_H_
#define CUTEFISH_SHELL_MENUBAR_MENU_BAR_WINDOW_H_

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "base/geometry.h"
#include "base/signal.h"
#include "shell/shell.h"
#include "shell/dock/dock_magnification.h"
#include "shell/menubar/bar_item.h"
#include "shell/menubar/menu_bar.h"
#include "shell/menubar/menu_bar_app_menus.h"
#include "shell/menubar/menu_bar_panels.h"

namespace cutefish::ui {
class Menu;
}

namespace cutefish::shell {

class ClockItem;
class DeviceUsage;
class DockWindow;
class VpnNotifier;
class ShellWindow;
class MenuBarBackdrop;
class StatusIcon;
class StatusItemsView;
class StopItem;
class SystemTrayView;
class Wallpaper;

class MenuBarWindow : public Component, public BarContext, public MenuBarLevelItems
{
public:
    static constexpr int kHeight = 32;

    MenuBarWindow(Shell *shell, std::unique_ptr<MenuBar> menuBar);
    ~MenuBarWindow() override;

    MenuBar &menuBar() { return *m_menuBar; }
    MenuBarBackdrop &backdrop() { return *m_backdrop; }
    // Null leaves the bar's contents to the theme.
    void setWallpaper(Wallpaper *wallpaper);
    // Gives the bar the dock's glass material and transparency setting.
    void setDockWindow(DockWindow *dockWindow);
    DeviceUsage *deviceUsage() const { return m_deviceUsage.get(); }
    void setDeviceUsage(std::unique_ptr<DeviceUsage> usage);
    VpnNotifier &vpnNotifier() { return *m_vpnNotifier; }
    ShellWindow *window() const { return m_window.get(); }

    // A null setAppMenus() takes the app menus out, before their component
    // goes.
    MenuBarAppMenusHost appMenusHost();
    void setAppMenus(std::unique_ptr<MenuBarAppMenus> appMenus);

    void addPanels(MenuBarPanels *panels);
    void removePanels(MenuBarPanels *panels);
    void setIndicators(MenuBarIndicators *indicators);
    void togglePanel(MenuBarPanels::Panel panel);
    void closePanels();
    void closePopups();
    // The popup the volume and brightness keys show, which may hang from the
    // bar's items; null to take it off.
    void setLevelPopup(MenuBarLevelPopup *popup);
    ShellWindow *levelBar() const override { return m_window.get(); }
    std::optional<base::Rect> levelAnchor(Item item) const override;
    void showLevel(std::optional<Item> item) override;
    bool showsLevelControls(Level level) const override;

    void setRecording(bool recording);
    std::function<void()> onStopRecording;
    void setAgentControl(bool active);
    std::function<void()> onStopAgentControl;

    SystemTrayView *tray() const { return m_tray; }
    StatusItemsView *statusItems() const { return m_statusItems; }
    StatusIcon *volumeIcon() const { return m_volume; }
    StatusIcon *bluetoothIcon() const { return m_bluetooth; }
    StatusIcon *networkIcon() const { return m_network; }
    StatusIcon *batteryIcon() const { return m_battery; }
    StatusIcon *controlIcon() const { return m_control; }
    ClockItem *clock() const { return m_clock; }
    ui::Menu *controlMenu() const { return m_controlMenu.get(); }
    bool lightContents() const override;
    bool glassBackground() const override { return m_menuBar && m_menuBar->isGlassBackgroundShown(); }
    double magnificationAt(double windowX) const override;
    ui::Color fill() const { return m_fill; }
    bool panelOpen() const;
    void platePainted() override;
    void updateClock();

private:
    class Root;
    class MagnificationFrames;

    void updateGeometry();
    void updateLook();
    void updateIndicators();
    void updateBattery();
    void layoutRow();
    void armClock();
    void toggleControlMenu(StatusIcon *icon, MenuBar::Control control);
    void toggleControlCenterMenu(StatusIcon *icon);
    void closeControlMenu();
    // Puts the bar's own icons in the saved order, and saves a new one when a
    // held bar icon is dropped somewhere else.
    void applyBarOrder();
    void beginBarDrag(BarItem *item);
    void endBarDrag(BarItem *item);
    void finishBarDrag(BarItem *item);
    // A held item floats as liquid glass: the bar's glass bends around it and
    // the other items part to open a gap where it will land, before the drop.
    void updateBarDrag();
    void applyBarDragLayout();
    bool stepBarDrag(double nowMs);
    BarItem *barItemForId(const std::string &id) const;
    void openBarMenu(ui::PointF windowPosition);
    MenuBarPanels *panelsFor(MenuBarPanels::Panel panel) const;
    BarItem *itemFor(MenuBarPanels::Panel panel) const;
    void updateChecked();
    void updatePlateBlur();
    void updateGlass();
    void updateStatusItemLimits();
    void updateCaffeine();
    void toggleCaffeine();
    void updateTiling();
    void toggleTiling();
    void selectTilingMode(wm::TilingMode mode);
    void takeScreenshot();
    void updateMagnification();
    void pointerMoved(double windowX);
    void pointerLeft();
    void lensMoved();
    bool stepMagnification(double nowMs);
    // Spreads the bar's items around the pointer like the dock's lens.
    void applyLensLayout();
    std::vector<BarItem *> barItems() const;
    ui::RectF availableGeometry() const;

    Shell *m_shell;
    std::unique_ptr<MenuBar> m_menuBar;
    std::unique_ptr<MenuBarBackdrop> m_backdrop;
    Wallpaper *m_wallpaper = nullptr;
    std::unique_ptr<DeviceUsage> m_deviceUsage;
    std::unique_ptr<VpnNotifier> m_vpnNotifier;
    base::Subscription m_deviceUsageChanged;
    std::unique_ptr<ShellWindow> m_window;
    Root *m_root = nullptr;
    ui::View *m_menuSlot = nullptr;
    MenuBarAppMenus *m_appMenus = nullptr;
    StopItem *m_recording = nullptr;
    StopItem *m_agentControl = nullptr;
    StatusItemsView *m_statusItems = nullptr;
    SystemTrayView *m_tray = nullptr;
    StatusIcon *m_volume = nullptr;
    StatusIcon *m_bluetooth = nullptr;
    StatusIcon *m_network = nullptr;
    StatusIcon *m_battery = nullptr;
    StatusIcon *m_control = nullptr;
    StatusIcon *m_caffeine = nullptr;
    StatusIcon *m_tiling = nullptr;
    StatusIcon *m_screenshot = nullptr;
    ClockItem *m_clock = nullptr;
    bool m_lensEnabled = false;
    double m_lensPeak = 1.0;
    DockMagnifier m_magnifier;
    std::unique_ptr<MagnificationFrames> m_magnificationFrames;
    std::unique_ptr<ui::Menu> m_controlMenu;
    std::unique_ptr<ui::Menu> m_barMenu;
    StatusIcon *m_controlMenuIcon = nullptr;
    std::vector<std::string> m_barOrder;
    // The bar icon a held drag is carrying; null between drags.
    BarItem *m_draggedBarItem = nullptr;
    // In window coordinates, the drag's last pointer position.
    ui::PointF m_dragPoint;
    // Every other visible bar view, laid out from the right: the fixed ones
    // (status items, tray) then the reorderable icons. `currentX` follows
    // `targetX` on the frame clock, so the others slide apart to make room.
    struct BarDragSlot
    {
        ui::View *view = nullptr;
        ui::RectF rest;
        double currentX = 0;
        double targetX = 0;
        bool fixed = false;
    };
    std::vector<BarDragSlot> m_dragSlots;
    // How many leading slots are fixed (not reorderable bar icons).
    int m_dragFixedCount = 0;
    // Where the held icon would be inserted among the reorderable others.
    int m_dragIndex = 0;
    bool m_dragReorderable = false;
    // The width the held icon's empty slot keeps open in the preview.
    double m_dragGapWidth = 0;
    // The held icon's slot at rest, in window coordinates.
    ui::RectF m_dragRest;
    // From the item's centre to the pointer, so it does not jump on lift.
    ui::PointF m_dragGrab;
    // The bar's own height, before the window grew for the drag.
    double m_dragBarHeight = 0;
    // The glass drop around the held item, in window coordinates.
    ui::PointF m_dragCentre;
    ui::RectF m_dragDroplet;
    // 0 at pick-up to 1 once the item has lifted out of the bar.
    double m_dragLift = 0;
    double m_lastDragTickMs = 0;
    // The drop the bar's glass was last set for.
    ui::RectF m_dragGlassDrop;
    double m_dragGlassRadius = -1;
    double m_dragGlassBar = -1;
    std::vector<MenuBarPanels *> m_panels;
    std::vector<base::Subscription> m_panelSubscriptions;
    MenuBarIndicators *m_indicators = nullptr;
    MenuBarLevelPopup *m_levelPopup = nullptr;
    std::optional<Item> m_levelItem;
    base::Subscription m_indicatorsChanged;
    // A wall-clock timerfd: it fires on the minute (or second) the clock
    // shows next, after a suspend, and whenever the system time is set.
    int m_clockFd = -1;
    int m_clockWatch = 0;
    bool m_lightContents = false;
    ui::Color m_fill {0, 0, 0, 0};
    DockWindow *m_dockWindow = nullptr;
    bool m_glassDark = false;
    bool m_glassOpaque = false;
    double m_glassRadius = 0;
    // In window coordinates; empty for none. An invalid plate (negative size)
    // makes the next updatePlateBlur() hand the state to the surface again.
    ui::RectF m_blurPlate;
    static ui::RectF invalidPlate() { return {-1, -1, -1, -1}; }
    std::vector<base::Subscription> m_subscriptions;
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);
};

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_MENUBAR_MENU_BAR_WINDOW_H_
