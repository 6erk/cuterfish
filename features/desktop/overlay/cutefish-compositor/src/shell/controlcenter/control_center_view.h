// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_CONTROLCENTER_CONTROL_CENTER_VIEW_H_
#define CUTEFISH_SHELL_CONTROLCENTER_CONTROL_CENTER_VIEW_H_

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "render/glass.h"
#include "shell/controlcenter/panel_style.h"
#include "shell/glass_presence.h"
#include "ui/view.h"

namespace cutefish::ui {
class Animation;
class Label;
} // namespace cutefish::ui

namespace cutefish::shell {

class CardItem;
class ControlCenterAddChip;
class ControlCenterEditButton;
class ControlCenterEditChrome;
class ControlCenterServices;
class DeviceUsersTile;
class MediaTile;
class StatusPanelView;
class TileSlider;

// Where the Control Center reads and saves its tile layout; empty uses the
// user's shell.conf. Tests point it at a file of their own.
void setControlCenterSettingsPathForTesting(std::string path);

// The Control Center's modules: tiles on its panel, or, where the look has
// them separate, each a piece of glass the window's backdrop draws
// (appendGlass()) with only its contents painted here.
class ControlCenterView : public ui::View
{
public:
    static constexpr double kWidth = 330;
    static constexpr double kGap = 10;
    // Separate modules fill a grid four cells wide, edge to edge.
    static constexpr double kSeparateWidth = 4 * panel::kModuleCell + 3 * panel::kModuleGap;

    explicit ControlCenterView(ControlCenterServices &services);
    ~ControlCenterView() override;

    void refresh();
    void retranslate();
    // Edit mode: resize handles, remove badges and the Done pill only show
    // while it is on. Turning it off retracts the panel to its normal size.
    void setEditing(bool editing);
    bool isEditing() const { return m_editing; }
    // True while a tile is held and moved in edit mode. Cancel puts every
    // tile back where it was (Esc).
    bool isDraggingTile() const { return m_drag.active; }
    bool cancelTileDrag();
    double windowHeight(double scale) const;
    bool isSeparate() const { return m_separate; }
    double width() const { return m_separate ? kSeparateWidth : kWidth; }
    // Each shown module's glass, in window coordinates, but `skip`'s.
    void appendGlass(std::vector<render::BackdropItem> &items, float opacity, const GlassPresence &presence,
                     const ui::View *skip = nullptr) const;
    double radiusOf(const ui::View *module) const;
    // A separate module's glass, fitted to its size.
    render::GlassParams glassOf(const ui::View *module) const;
    // The module whose detail page was asked for since the last call, if one
    // was.
    ui::View *takeDetailSource() { return std::exchange(m_detailSource, nullptr); }

    CardItem *wirelessCard() const { return m_wireless; }
    CardItem *ethernetCard() const { return m_ethernet; }
    CardItem *bluetoothCard() const { return m_bluetooth; }
    CardItem *darkModeCard() const { return m_darkMode; }
    CardItem *doNotDisturbCard() const { return m_doNotDisturb; }
    CardItem *cameraCard() const { return m_camera; }
    CardItem *microphoneCard() const { return m_microphone; }
    CardItem *tilingCard() const { return m_tiling; }
    CardItem *caffeineCard() const { return m_caffeine; }
    CardItem *screenshotCard() const { return m_screenshot; }
    DeviceUsersTile *deviceUsers() const { return m_users; }
    MediaTile *media() const { return m_media; }
    TileSlider *brightnessSlider() const { return m_brightness; }
    TileSlider *soundSlider() const { return m_sound; }

    std::function<void()> onWirelessDetail;
    std::function<void()> onEthernetDetail;
    std::function<void()> onBluetoothDetail;
    std::function<void()> onSoundDetail;
    std::function<void()> onScreenshot;
    std::function<void()> onMediaActivate;
    std::function<void()> onHeightChanged;

protected:
    void layout() override;
    // The landing spot of a tile that is being dragged.
    void paint(ui::Painter &painter) override;

private:
    static constexpr double kInnerWidth = kWidth - 2 * kGap;
    static constexpr double kColumn = (kInnerWidth - kGap) / 2;
    static constexpr double kRowStep = panel::kCardHeight + kGap;
    static constexpr double kEditTopGap = 10;
    static constexpr double kEditButtonHeight = 32;
    static constexpr double kEditBottomGap = 8;
    static constexpr double kChipHeight = 28;
    static constexpr double kChipGap = 8;
    static constexpr double kMoreGap = 6;
    static constexpr int kMaxTileRows = 4;

    struct Tile {
        std::string id;
        ui::View *view = nullptr;
        bool available = true;
        bool hidden = false;
        bool large = false;
        // Custom size in grid columns (1..4) and rows (1..4); 0,0 means the
        // tile's default size. These are free spans: a tile may leave empty
        // cells beside it.
        int customCols = 0;
        int customRows = 0;
        // The tile's own compact size: one cell, a circular plate with only
        // its glyph. Saved as the "1x1s" size in ControlCenter/Sizes.
        bool customSymbol = false;
        ControlCenterEditChrome *chrome = nullptr;
        ControlCenterAddChip *chip = nullptr;
        // Where the tile rests in the grid, in the view's coordinates. While
        // the tile is dragged this is its landing slot, not where it floats.
        ui::RectF rect;
        // Where the tile was when the tiles last made room for a dragged
        // one; the shift between there and its new slot is animated.
        ui::RectF shiftFrom;
        bool shifting = false;
    };

    struct GridMetrics {
        // Four unit columns: a compact tile takes one, a normal tile two and
        // a full-width tile four. Sliders and the media tile take any span.
        int columns = 4;
        double gap = kGap;
        // The width of one unit column.
        double cellWidth = kColumn;
        // The height of an ordinary tile's row.
        double rowHeight = panel::kCardHeight;
        // The side of a compact tile: a square cell.
        double symbolCell = kColumn;
        // One resize step: one unit column with its gap.
        double stepWidth = kColumn + kGap;
        double x0 = kGap;
        double width = kInnerWidth;
    };

    struct GridSlot {
        std::string id;
        int col = 0;
        int row = 0;
        int cols = 1;
        int rows = 1;
        ui::RectF rect;
    };

    struct GridPlan {
        std::vector<GridSlot> slots;
        double usersHeight = 0;
        double height = 0;
    };

    // A tile held in edit mode: it floats under the pointer while the grid
    // shows the slot it will land in and the other tiles make room for it.
    struct TileDrag {
        bool active = false;
        std::string id;
        // In the view's coordinates.
        ui::PointF pointer;
        // From the pointer to the floating tile's top-left corner.
        ui::PointF grab;
        ui::SizeF size;
        // The landing slot, in the view's coordinates.
        ui::RectF slot;
        double slotRadius = panel::kTileRadius;
        bool slotRound = false;
        // The order the tiles are shown in while the tile is held; it becomes
        // the saved order on release.
        std::vector<std::string> order;
    };

    void updateConnections();
    double layoutHeight() const;
    double contentHeight() const;
    double separateHeight() const;
    double groupedHeight() const;
    double moreControlsHeight() const;
    double editChromeHeight() const;
    bool useGrid() const { return m_customLayout; }
    int gridColumns() const { return 4; }
    GridMetrics gridMetrics() const;
    // A slot's final rectangle on screen: centred in a taller row and
    // square when the tile is a symbol.
    ui::RectF slotTileRect(const GridSlot &slot, const GridMetrics &metrics, double outerTop) const;
    double slotNaturalHeight(const GridSlot &slot, const GridMetrics &metrics) const;
    std::pair<int, int> defaultTileSize(const Tile &tile) const;
    std::pair<int, int> tileGridSize(const Tile &tile) const;
    // Whether the tile draws as its compact tile: only the glyph, centred
    // on a circular plate.
    bool tileSymbol(const Tile &tile) const;
    bool sliderTile(const std::string &id) const;
    // Tiles that can take the compact size (sliders and the media tile keep
    // their grid sizes only).
    bool symbolSizeTile(const std::string &id) const;
    void toggleSymbolSize(const std::string &id);
    void layoutSeparate();
    void layoutGrouped();
    void layoutGrid();
    void layoutEditControls(double contentBottom);
    GridPlan planGrid() const;
    std::vector<CardItem *> pills() const;
    std::vector<CardItem *> circles() const;
    std::vector<CardItem *> shownCircles() const;
    void applyCardShapes();

    void registerTile(std::string id, ui::View *view, bool largeDefault);
    Tile *findTile(const std::string &id);
    const Tile *findTile(const std::string &id) const;
    bool tileShown(const Tile &tile) const;
    std::string tileTitle(const std::string &id) const;
    void setTileAvailable(const std::string &id, bool available);
    void applyTileVisibility();
    void loadLayout();
    void saveLayout();
    void removeTile(const std::string &id);
    void addTile(const std::string &id);
    void beginTileResize(const std::string &id);
    void resizeTile(const std::string &id, ui::PointF delta);
    void endTileResize();
    void beginTileDrag(const std::string &id, ui::PointF windowPoint);
    void updateTileDrag(const std::string &id, ui::PointF windowPoint);
    void endTileDrag(const std::string &id, bool commit);
    // Works out the slot the pointer asks for and previews the new order
    // when it changed.
    void updateDragTarget();
    // Puts the floating tile (and its edit chrome) under the pointer.
    void applyDragGeometry();
    ui::RectF floatingRect() const;
    void startShiftAnimation();
    void stopShiftAnimation();
    void clearShiftFrom();
    bool hasHiddenTiles() const;

    ControlCenterServices &m_services;
    DeviceUsersTile *m_users;
    CardItem *m_wireless;
    CardItem *m_bluetooth;
    CardItem *m_ethernet;
    CardItem *m_darkMode;
    CardItem *m_doNotDisturb;
    CardItem *m_camera;
    CardItem *m_microphone;
    CardItem *m_tiling;
    CardItem *m_caffeine;
    CardItem *m_screenshot;
    MediaTile *m_media;
    TileSlider *m_brightness;
    TileSlider *m_sound;
    std::vector<Tile> m_tiles;
    std::vector<CardItem *> m_connections;
    double m_connectionExtent = 0;
    std::unique_ptr<ui::Animation> m_resize;
    ui::View *m_detailSource = nullptr;
    ui::Label *m_moreLabel = nullptr;
    ControlCenterEditButton *m_editButton = nullptr;
    bool m_darkModeShown = false;
    bool m_editing = false;
    bool m_customLayout = false;
    std::string m_resizeId;
    int m_resizeStartCols = 1;
    int m_resizeStartRows = 1;
    bool m_resizeStartSymbol = false;
    TileDrag m_drag;
    std::unique_ptr<ui::Animation> m_shift;
    double m_shiftT = 1;
    // As the look had it when this was made.
    bool m_separate = false;
};

// The modules and their detail page, which slides in over them or, where the
// look has it so, grows out of its module.
class ControlCenterPager : public ui::View
{
public:
    static constexpr double kSlide = 90;
    // The share of the way a page has grown by which the other modules have
    // faded out, and those between which its own contents fade in.
    static constexpr double kFadeOut = 0.35;
    static constexpr double kContentFrom = 0.25;
    static constexpr double kContentTo = 0.85;

    explicit ControlCenterPager(std::unique_ptr<ControlCenterView> main);
    ~ControlCenterPager() override;

    ControlCenterView *mainPage() const { return m_main; }
    // Null unless shown or sliding away.
    StatusPanelView *detailPage() const { return m_detail; }
    bool isShowingDetail() const { return m_detail && m_target == 1; }
    bool isSliding() const;
    // 0 at the tiles, 1 at the detail page.
    double progress() const { return m_progress; }

    void showDetail(std::unique_ptr<StatusPanelView> page);
    void showMain();

    double windowWidth() const { return m_main->width(); }
    double windowHeight(double scale) const;

    bool growsFromModule() const { return m_sheet != nullptr; }
    // A growing page's place and corner, from its module's (0) to its own
    // (1).
    ui::RectF sheetRect() const;
    double sheetRadius() const;

    // While a page grows out of its module the window holds the modules and
    // the page at once, so it is not resized each frame.
    bool holdsMorphRoom() const;
    // The one panel's place in that room on its way from the modules' to the
    // page's.
    ui::RectF morphPanelRect() const;

    // The modules' glass and the page's, in window coordinates, where the
    // modules are separate; the one panel's while it holds a morph's room.
    std::vector<render::BackdropItem> glass(const GlassPresence &presence) const;
    // Where glass() stays through a morph, in window coordinates; empty at
    // rest.
    base::RectF glassRoom() const;

    std::function<void()> onSizeChanged;
    // What glass() gives changed with the layout.
    std::function<void()> onGlassChanged;

protected:
    void layout() override;
    void childrenLaidOut() override;

private:
    void slideTo(double target);
    void setProgress(double progress);
    void settle();
    void sizeChanged();
    void layoutGrowing();
    void appendGrowingGlass(std::vector<render::BackdropItem> &items, const GlassPresence &presence) const;
    void appendPanelGlass(std::vector<render::BackdropItem> &items, const GlassPresence &presence) const;
    ui::RectF sourceRect() const;
    double sourceRadius() const;
    double detailHeight() const;

    ControlCenterView *m_main;
    // Clips a page as it grows out of its module; null where pages slide.
    ui::View *m_sheet = nullptr;
    // The module the page grows out of; null for a page asked for by none,
    // which fades in at its own place.
    const ui::View *m_source = nullptr;
    StatusPanelView *m_detail = nullptr;
    std::unique_ptr<ui::Animation> m_tween;
    double m_progress = 0;
    double m_from = 0;
    double m_target = 0;
};

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_CONTROLCENTER_CONTROL_CENTER_VIEW_H_
