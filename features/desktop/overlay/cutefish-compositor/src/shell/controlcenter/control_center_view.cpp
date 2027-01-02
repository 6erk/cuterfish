// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/controlcenter/control_center_view.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/i18n.h"
#include "base/paths.h"
#include "base/settings.h"
#include "shell/controlcenter/control_center_services.h"
#include "shell/controlcenter/level_slider.h"
#include "shell/controlcenter/panel_style.h"
#include "shell/controlcenter/status_panel.h"
#include "shell/controlcenter/tiles.h"
#include "shell/shell_style.h"
#include "ui/animation.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/theme.h"
#include "ui/window.h"

using cutefish::i18n::tr;

namespace cutefish::shell {

static std::string &settingsPathForTesting()
{
    static std::string path;
    return path;
}

void setControlCenterSettingsPathForTesting(std::string path)
{
    settingsPathForTesting() = std::move(path);
}

// The layout lives in shell.conf, beside the menu bar's settings; a test
// keeps its tiles in a file of its own instead of the user's.
static std::string settingsPath()
{
    const std::string &path = settingsPathForTesting();
    return path.empty() ? base::paths::cutefishConfig("shell") : path;
}

static std::string tilingModeLabel(wm::TilingMode mode)
{
    switch (mode) {
    case wm::TilingMode::Grid:
        return tr("Grid");
    case wm::TilingMode::Columns:
        return tr("Columns");
    case wm::TilingMode::Rows:
        return tr("Rows");
    case wm::TilingMode::MainStack:
        return tr("Main + Stack");
    }
    return tr("Grid");
}

static bool containsPoint(const ui::RectF &rect, const ui::PointF &point)
{
    return point.x >= rect.x && point.y >= rect.y && point.x < rect.x + rect.width
            && point.y < rect.y + rect.height;
}

// The overlay a tile wears while the Control Center is being edited: a
// remove badge at its top left, a resize handle at its top right and a drag
// area everywhere else. Holding the resize handle and dragging resizes the
// tile by grid cells.
class ControlCenterEditChrome final : public ui::View
{
public:
    ControlCenterEditChrome(std::function<void()> remove, std::function<void()> resizeBegin,
                            std::function<void(ui::PointF)> resizeMove, std::function<void()> resizeEnd,
                            std::function<void(ui::PointF)> dragStart, std::function<void(ui::PointF)> dragMove,
                            std::function<void(bool)> dragEnd, std::function<void()> toggleSymbol = {})
        : m_remove(std::move(remove))
        , m_resizeBegin(std::move(resizeBegin))
        , m_resizeMove(std::move(resizeMove))
        , m_resizeEnd(std::move(resizeEnd))
        , m_dragStart(std::move(dragStart))
        , m_drag(std::move(dragMove))
        , m_dragEnd(std::move(dragEnd))
        , m_toggleSymbol(std::move(toggleSymbol))
    {
        setName("controlcenter-edit-chrome");
    }

    void setInk(ui::Color ink)
    {
        if (m_ink == ink)
            return;
        m_ink = ink;
        requestPaint();
    }

    void setRadius(double radius)
    {
        if (m_radius == radius)
            return;
        m_radius = radius;
        requestPaint();
    }

    bool acceptsPointer() const override { return true; }

protected:
    ui::RectF minusRect() const { return {7, 7, 22, 22}; }
    ui::RectF resizeRect() const { return {geometry().width - 29, 7, 22, 22}; }

    void paint(ui::Painter &painter) override
    {
        const ui::RectF bounds = localRect();
        const double radius = std::min(m_radius, std::min(bounds.width, bounds.height) / 2);
        const ui::Color glyph {42, 42, 44, 255};
        const double scale = painter.scale();
        painter.drawSmoothRectangle(bounds.adjusted(1, 1, -1, -1), radius, ui::Color {0, 0, 0, 0}, 2,
                                    ui::Color {m_ink.r, m_ink.g, m_ink.b, uint8_t(215)});
        const ui::RectF minus = minusRect();
        const ui::Color badge = m_action == 1 ? ui::Color {225, 225, 225, 255} : ui::Color {255, 255, 255, 245};
        painter.fillEllipse(minus, badge);
        const double my = minus.y + minus.height / 2;
        painter.drawLine({minus.x + 6, my}, {minus.x + minus.width - 6, my}, glyph, 2.2 * scale);
        const ui::RectF resize = resizeRect();
        const ui::Color sizeBadge = m_action == 2 ? ui::Color {225, 225, 225, 255} : ui::Color {255, 255, 255, 245};
        painter.fillEllipse(resize, sizeBadge);
        const double cx = resize.x + resize.width / 2;
        const double cy = resize.y + resize.height / 2;
        // A diagonal double-headed grip.
        painter.drawLine({cx - 4.5, cy + 4.5}, {cx + 4.5, cy - 4.5}, glyph, 2.0 * scale);
        painter.drawLine({cx + 4.5, cy - 4.5}, {cx + 1.5, cy - 4.5}, glyph, 2.0 * scale);
        painter.drawLine({cx + 4.5, cy - 4.5}, {cx + 4.5, cy - 1.5}, glyph, 2.0 * scale);
        painter.drawLine({cx - 4.5, cy + 4.5}, {cx - 1.5, cy + 4.5}, glyph, 2.0 * scale);
        painter.drawLine({cx - 4.5, cy + 4.5}, {cx - 4.5, cy + 1.5}, glyph, 2.0 * scale);
    }

    void pointerPress(const ui::PointerEvent &event) override
    {
        if (event.button != ui::MouseButton::Left)
            return;
        m_pressed = true;
        if (containsPoint(minusRect(), event.position)) {
            m_action = 1;
        } else if (containsPoint(resizeRect(), event.position)) {
            m_action = 2;
            m_resizeMoved = false;
            m_pressWindow = mapToWindow(event.position);
            if (m_resizeBegin)
                m_resizeBegin();
        } else {
            m_action = 3;
            m_pressWindow = mapToWindow(event.position);
            m_dragging = false;
        }
        requestPaint();
    }

    void pointerMove(const ui::PointerEvent &event) override
    {
        if (!m_pressed)
            return;
        const ui::PointF windowPoint = mapToWindow(event.position);
        const ui::PointF delta {windowPoint.x - m_pressWindow.x, windowPoint.y - m_pressWindow.y};
        if (m_action == 2) {
            if (std::abs(delta.x) + std::abs(delta.y) > 3)
                m_resizeMoved = true;
            if (m_resizeMove)
                m_resizeMove(delta);
            return;
        }
        if (m_action != 3)
            return;
        if (!m_dragging) {
            if (delta.x * delta.x + delta.y * delta.y <= 25)
                return;
            m_dragging = true;
            if (m_dragStart)
                m_dragStart(windowPoint);
        }
        if (m_drag)
            m_drag(windowPoint);
    }

    void pointerRelease(const ui::PointerEvent &event) override
    {
        if (!m_pressed)
            return;
        m_pressed = false;
        const int action = std::exchange(m_action, 0);
        const bool dragging = std::exchange(m_dragging, false);
        requestPaint();
        if (event.button != ui::MouseButton::Left)
            return;
        if (action == 1 && containsPoint(minusRect(), event.position)) {
            if (m_remove)
                m_remove();
        } else if (action == 2) {
            const bool moved = std::exchange(m_resizeMoved, false);
            if (m_resizeEnd)
                m_resizeEnd();
            // A click on the grip, without a drag, switches the tile between
            // its normal size and its compact glyph size.
            if (!moved && m_toggleSymbol)
                m_toggleSymbol();
        } else if (action == 3 && dragging) {
            if (m_dragEnd)
                m_dragEnd(true);
        }
    }

private:
    std::function<void()> m_remove;
    std::function<void()> m_resizeBegin;
    std::function<void(ui::PointF)> m_resizeMove;
    std::function<void()> m_resizeEnd;
    std::function<void(ui::PointF)> m_dragStart;
    std::function<void(ui::PointF)> m_drag;
    std::function<void(bool)> m_dragEnd;
    std::function<void()> m_toggleSymbol;
    ui::Color m_ink {255, 255, 255, 225};
    double m_radius = panel::tileRadius();
    bool m_pressed = false;
    bool m_dragging = false;
    bool m_resizeMoved = false;
    int m_action = 0;
    ui::PointF m_pressWindow;
};

// A chip in the Edit Controls area that adds a removed tile back.
class ControlCenterAddChip final : public ui::View
{
public:
    static constexpr double kHeight = 28;

    explicit ControlCenterAddChip(std::string text)
    {
        setName("controlcenter-add-chip");
        m_label = addChild<ui::Label>();
        m_label->setText(std::move(text));
        setVisible(false);
    }

    void setText(std::string text)
    {
        m_label->setText(std::move(text));
        requestLayout();
    }

    void setInk(ui::Color ink)
    {
        m_ink = ink;
        m_label->setColor(ink);
        requestPaint();
    }

    double preferredWidth() const { return std::max(72.0, m_label->sizeHint().width + 44); }
    std::function<void()> onClicked;
    bool acceptsPointer() const override { return true; }

protected:
    void layout() override
    {
        const ui::SizeF hint = m_label->sizeHint();
        m_label->setGeometry({34, (geometry().height - hint.height) / 2, geometry().width - 42, hint.height});
    }

    void paint(ui::Painter &painter) override
    {
        const ui::RectF bounds = localRect();
        const ui::Color fill = panel::dark(this) ? ui::Color {255, 255, 255, uint8_t(m_pressed ? 54 : 28)}
                                                : ui::Color {0, 0, 0, uint8_t(m_pressed ? 42 : 22)};
        painter.drawSmoothRectangle(bounds.adjusted(0.5, 0.5, -0.5, -0.5), bounds.height / 2, fill, 1,
                                    ui::Color {m_ink.r, m_ink.g, m_ink.b, uint8_t(50)});
        const ui::RectF plus {8, (bounds.height - 16) / 2, 16, 16};
        const double scale = painter.scale();
        const double cx = plus.x + plus.width / 2;
        const double cy = plus.y + plus.height / 2;
        painter.drawSmoothRectangle(plus, 8, ui::Color {m_ink.r, m_ink.g, m_ink.b, uint8_t(34)}, 1,
                                    ui::Color {m_ink.r, m_ink.g, m_ink.b, uint8_t(170)});
        painter.drawLine({cx - 3.5, cy}, {cx + 3.5, cy}, ui::Color {m_ink.r, m_ink.g, m_ink.b, uint8_t(230)},
                         1.8 * scale);
        painter.drawLine({cx, cy - 3.5}, {cx, cy + 3.5}, ui::Color {m_ink.r, m_ink.g, m_ink.b, uint8_t(230)},
                         1.8 * scale);
    }

    void pointerPress(const ui::PointerEvent &event) override
    {
        if (event.button != ui::MouseButton::Left)
            return;
        m_pressed = true;
        requestPaint();
    }

    void pointerRelease(const ui::PointerEvent &event) override
    {
        const bool pressed = std::exchange(m_pressed, false);
        requestPaint();
        if (!pressed || event.button != ui::MouseButton::Left)
            return;
        if (containsPoint(localRect(), event.position) && onClicked)
            onClicked();
    }

private:
    ui::Label *m_label = nullptr;
    ui::Color m_ink {255, 255, 255, 230};
    bool m_pressed = false;
};

// The 'Done' pill at the bottom, shown only while editing.
class ControlCenterEditButton final : public ui::View
{
public:
    static constexpr double kHeight = 32;

    ControlCenterEditButton()
    {
        setName("controlcenter-edit-button");
        m_label = addChild<ui::Label>();
        m_label->setColor(ui::Color {255, 255, 255, 255});
        m_label->setTextAlignment(ui::Label::TextAlignment::Center);
        retranslate();
    }

    void retranslate()
    {
        m_label->setText(tr("Done"));
        requestLayout();
    }

    double preferredWidth() const { return std::max(122.0, m_label->sizeHint().width + 34); }
    std::function<void()> onClicked;
    bool acceptsPointer() const override { return true; }

protected:
    void layout() override
    {
        const ui::SizeF hint = m_label->sizeHint();
        m_label->setGeometry({14, (geometry().height - hint.height) / 2, geometry().width - 28, hint.height});
    }

    void paint(ui::Painter &painter) override
    {
        const ui::Color accent = ui::Theme::current().highlight;
        const ui::Color fill {accent.r, accent.g, accent.b, uint8_t(m_pressed ? 255 : 235)};
        painter.drawSmoothRectangle(localRect().adjusted(0.5, 0.5, -0.5, -0.5), geometry().height / 2, fill, 1,
                                    ui::Color {255, 255, 255, uint8_t(55)});
    }

    void pointerPress(const ui::PointerEvent &event) override
    {
        if (event.button != ui::MouseButton::Left)
            return;
        m_pressed = true;
        requestPaint();
    }

    void pointerRelease(const ui::PointerEvent &event) override
    {
        const bool pressed = std::exchange(m_pressed, false);
        requestPaint();
        if (!pressed || event.button != ui::MouseButton::Left)
            return;
        if (containsPoint(localRect(), event.position) && onClicked)
            onClicked();
    }

private:
    ui::Label *m_label = nullptr;
    bool m_pressed = false;
};

ControlCenterView::ControlCenterView(ControlCenterServices &services)
    : m_services(services)
    , m_separate(panel::separateModules())
{
    m_users = addChild<DeviceUsersTile>();

    m_wireless = addChild<CardItem>();
    // The look's own artwork where its pack brings some; the icon theme's
    // glyph else.
    if (panel::hasPackArtwork("network-wireless"))
        m_wireless->setArtwork("network-wireless");
    else
        m_wireless->setGlyph("network-wireless-connected-100");
    m_wireless->setTitle(tr("Wi-Fi"));
    m_wireless->onClicked = [this] { m_services.enableWireless(!m_wireless->isChecked()); };
    m_wireless->setHasDetail(true);
    m_wireless->onDetail = [this] {
        m_detailSource = m_wireless;
        if (onWirelessDetail)
            onWirelessDetail();
    };

    m_ethernet = addChild<CardItem>();
    m_ethernet->setArtwork("network-wired-symbolic");
    m_ethernet->setTitle(tr("Ethernet"));
    m_ethernet->setHasDetail(true);
    m_ethernet->onClicked = m_ethernet->onDetail = [this] {
        m_detailSource = m_ethernet;
        if (onEthernetDetail)
            onEthernetDetail();
    };

    m_bluetooth = addChild<CardItem>();
    m_bluetooth->setArtwork("bluetooth-symbolic");
    m_bluetooth->setTitle(tr("Bluetooth"));
    m_bluetooth->onClicked = [this] { m_services.setBluetoothEnabled(!m_services.bluetoothEnabled()); };
    m_bluetooth->setHasDetail(true);
    m_bluetooth->onDetail = [this] {
        m_detailSource = m_bluetooth;
        if (onBluetoothDetail)
            onBluetoothDetail();
    };

    m_darkMode = addChild<CardItem>();
    m_darkMode->setArtwork("dark-mode");
    m_darkMode->setTitle(tr("Dark Mode"));
    m_darkMode->onClicked = [this] { m_services.setDarkMode(!ui::Theme::current().darkMode); };

    m_doNotDisturb = addChild<CardItem>();
    m_doNotDisturb->setArtwork("do-not-disturb");
    m_doNotDisturb->setTitle(tr("Do Not Disturb"));
    m_doNotDisturb->onClicked = [this] { m_services.setDoNotDisturb(!m_services.doNotDisturb()); };

    m_camera = addChild<CardItem>();
    m_camera->setArtwork("camera");
    m_camera->setTitle(tr("Camera"));
    m_camera->onClicked = [this] { m_services.setCameraEnabled(!m_camera->isChecked()); };

    m_microphone = addChild<CardItem>();
    m_microphone->setArtwork("microphone");
    m_microphone->setTitle(tr("Microphone"));
    m_microphone->onClicked = [this] { m_services.setMicrophoneEnabled(!m_microphone->isChecked()); };

    m_tiling = addChild<CardItem>();
    m_tiling->setArtwork("tiling");
    m_tiling->setTitle(tr("Tiling"));
    m_tiling->setHasDetail(true);
    m_tiling->onClicked = [this] { m_services.setTilingEnabled(!m_services.tilingEnabled()); };
    m_tiling->onDetail = [this] { m_services.cycleTilingMode(); };

    m_caffeine = addChild<CardItem>();
    m_caffeine->setArtwork("caffeine");
    m_caffeine->setTitle(tr("Caffeine"));
    m_caffeine->onClicked = [this] { m_services.setCaffeine(!m_services.caffeineEnabled()); };

    m_screenshot = addChild<CardItem>();
    m_screenshot->setArtwork("screenshot");
    m_screenshot->setTitle(tr("Screenshot"));
    m_screenshot->onClicked = [this] {
        if (onScreenshot)
            onScreenshot();
        else
            m_services.takeScreenshot();
    };

    m_media = addChild<MediaTile>();
    m_media->onPrevious = [this] { m_services.mediaPrevious(); };
    m_media->onPlay = [this] { m_services.mediaPlay(); };
    m_media->onPause = [this] { m_services.mediaPause(); };
    m_media->onNext = [this] { m_services.mediaNext(); };
    m_media->onActivate = [this] {
        if (onMediaActivate)
            onMediaActivate();
        else
            m_services.mediaActivate();
    };

    // TRANSLATORS: the title of the screen brightness slider.
    m_brightness = addChild<TileSlider>(tr("Display"));
    m_brightness->slider()->setRange(1, 100, 1);
    m_brightness->slider()->setIcon(panel::artwork("brightness", false));
    m_brightness->setIcons(panel::artwork("brightness", true), panel::artwork("brightness", true));
    m_brightness->slider()->onMoved = [this](double value) {
        m_services.setBrightness(int(std::lround(value)));
    };

    m_sound = addChild<TileSlider>(tr("Sound"));
    m_sound->setIcons(panel::artwork("audio-volume-low-symbolic", true),
                      panel::artwork("audio-volume-high-symbolic", true));
    m_sound->setHasDetail(true);
    m_sound->onDetail = [this] {
        m_detailSource = m_sound;
        if (onSoundDetail)
            onSoundDetail();
    };
    m_sound->onLargeIconClicked = [this] {
        if (!m_services.hasSink())
            return;
        const bool mute = !m_services.muted();
        m_services.setMuted(mute);
        if (!mute && m_services.volume() <= 0)
            m_services.setVolume(0.5);
    };
    m_sound->slider()->setRange(0, 1, 0.01);
    m_sound->slider()->onMoved = [this](double value) {
        if (!m_services.hasSink())
            return;
        m_services.setVolume(value);
        m_services.setMuted(value == 0);
    };

    registerTile("wireless", m_wireless, m_separate);
    registerTile("ethernet", m_ethernet, false);
    registerTile("bluetooth", m_bluetooth, m_separate);
    registerTile("darkMode", m_darkMode, false);
    registerTile("doNotDisturb", m_doNotDisturb, false);
    registerTile("camera", m_camera, false);
    registerTile("microphone", m_microphone, false);
    registerTile("tiling", m_tiling, false);
    registerTile("caffeine", m_caffeine, false);
    registerTile("screenshot", m_screenshot, false);
    registerTile("media", m_media, true);
    registerTile("brightness", m_brightness, true);
    registerTile("sound", m_sound, true);

    const std::vector<std::string> order = m_separate
            ? std::vector<std::string> {"wireless", "ethernet", "media", "bluetooth", "brightness", "sound",
                                         "darkMode", "doNotDisturb", "camera", "microphone", "tiling",
                                         "caffeine", "screenshot"}
            : std::vector<std::string> {"wireless", "ethernet", "bluetooth", "media", "darkMode", "doNotDisturb",
                                         "camera", "microphone", "tiling", "caffeine", "screenshot",
                                         "brightness", "sound"};
    std::vector<Tile> ordered;
    for (const std::string &id : order) {
        const auto it = std::find_if(m_tiles.begin(), m_tiles.end(), [&id](const Tile &tile) { return tile.id == id; });
        if (it == m_tiles.end())
            continue;
        ordered.push_back(std::move(*it));
        m_tiles.erase(it);
    }
    for (Tile &tile : m_tiles)
        ordered.push_back(std::move(tile));
    m_tiles = std::move(ordered);

    if (m_separate) {
        m_brightness->setModule(true);
        m_sound->setModule(true);
        m_users->setCapsule(true);
    }
    m_media->setSquare(m_separate);
    loadLayout();

    m_moreLabel = addChild<ui::Label>();
    m_moreLabel->setText(tr("More Controls"));
    m_moreLabel->setVisible(false);
    for (Tile &tile : m_tiles) {
        tile.chip = addChild<ControlCenterAddChip>(tileTitle(tile.id));
        tile.chip->onClicked = [this, id = tile.id] { addTile(id); };
    }
    m_editButton = addChild<ControlCenterEditButton>();
    m_editButton->onClicked = [this] { setEditing(false); };
    m_editButton->setVisible(false);

    applyCardShapes();
    refresh();
}

ControlCenterView::~ControlCenterView() = default;

void ControlCenterView::retranslate()
{
    m_ethernet->setTitle(tr("Ethernet"));
    m_wireless->setTitle(tr("Wi-Fi"));
    m_bluetooth->setTitle(tr("Bluetooth"));
    m_darkMode->setTitle(tr("Dark Mode"));
    m_doNotDisturb->setTitle(tr("Do Not Disturb"));
    m_camera->setTitle(tr("Camera"));
    m_microphone->setTitle(tr("Microphone"));
    m_tiling->setTitle(tr("Tiling"));
    m_caffeine->setTitle(tr("Caffeine"));
    m_screenshot->setTitle(tr("Screenshot"));
    // TRANSLATORS: the title of the screen brightness slider.
    m_brightness->setTitle(tr("Display"));
    m_sound->setTitle(tr("Sound"));
    m_users->retranslate();
    if (m_moreLabel)
        m_moreLabel->setText(tr("More Controls"));
    for (Tile &tile : m_tiles) {
        if (tile.chip)
            tile.chip->setText(tileTitle(tile.id));
        if (tile.chrome)
            tile.chrome->setInk(panel::moduleTextColor(this));
    }
    if (m_editButton)
        m_editButton->retranslate();
    refresh();
}

void ControlCenterView::refresh()
{
    const double before = layoutHeight();

    m_users->setUsers(m_services.deviceUsers());
    m_users->setVisible(!m_users->users().empty());

    const NetworkDevices devices = m_services.networkDevices();
    const bool bluetooth = m_services.bluetoothAvailable();
    const bool wifiAvailable = m_separate ? m_services.wirelessHardwareEnabled() : devices.wifi;
    const bool ethernetAvailable = !m_separate && devices.ethernet != NetworkDevices::Ethernet::NoCarrier
            && !(devices.wifi && bluetooth);
    setTileAvailable("wireless", wifiAvailable);
    setTileAvailable("ethernet", ethernetAvailable);
    setTileAvailable("bluetooth", bluetooth);
    setTileAvailable("darkMode", true);
    setTileAvailable("doNotDisturb", true);
    setTileAvailable("camera", true);
    setTileAvailable("microphone", true);
    setTileAvailable("tiling", true);
    setTileAvailable("caffeine", true);
    setTileAvailable("screenshot", true);
    setTileAvailable("media", true);
    setTileAvailable("brightness", m_services.brightnessEnabled());
    setTileAvailable("sound", m_services.hasSink());
    applyTileVisibility();
    if (m_drag.active) {
        // A held tile that went away (a service came or went) ends its drag.
        const Tile *held = findTile(m_drag.id);
        if (!held || !tileShown(*held))
            cancelTileDrag();
    }
    updateConnections();
    m_wireless->setChecked(m_services.wirelessHardwareEnabled() && m_services.wirelessEnabled());
    const std::string network = m_services.wirelessName();
    m_wireless->setStatus(!m_wireless->isChecked() ? tr("Off") : !network.empty() ? network : tr("On"));

    m_bluetooth->setChecked(m_services.bluetoothEnabled());
    m_bluetooth->setStatus(m_bluetooth->isChecked() ? tr("On") : tr("Off"));

    m_darkMode->setChecked(ui::Theme::current().darkMode);
    m_darkMode->setStatus(m_darkMode->isChecked() ? tr("On") : tr("Off"));
    m_doNotDisturb->setChecked(m_services.doNotDisturb());
    m_doNotDisturb->setStatus(m_doNotDisturb->isChecked() ? tr("On") : tr("Off"));
    m_camera->setChecked(m_services.cameraEnabled());
    m_camera->setStatus(m_camera->isChecked() ? tr("On") : tr("Off"));
    m_microphone->setChecked(m_services.microphoneEnabled());
    m_microphone->setStatus(m_microphone->isChecked() ? tr("On") : tr("Off"));
    m_tiling->setChecked(m_services.tilingEnabled());
    m_tiling->setStatus(m_tiling->isChecked() ? tilingModeLabel(m_services.tilingMode()) : tr("Off"));
    m_caffeine->setChecked(m_services.caffeineEnabled());
    m_caffeine->setStatus(m_caffeine->isChecked() ? tr("On") : tr("Off"));
    m_screenshot->setStatus({});

    m_media->setState(m_services.media());

    m_brightness->slider()->setValue(m_services.brightness());

    // A muted sink (the tile's tall speaker, the keyboard's mute key, any
    // mixer) empties the bar and shows the muted speaker at both ends; the
    // stored volume returns when it is unmuted.
    const bool sink = m_services.hasSink();
    const bool muted = sink && m_services.muted();
    m_sound->slider()->setValue(sink && !muted ? m_services.volume() : 0);
    m_sound->slider()->setIcon(panel::artwork(volumeIconName(sink, muted ? 0 : m_services.volume()), false));
    m_sound->setIcons(panel::artwork(muted || !sink ? "audio-volume-muted-symbolic" : "audio-volume-low-symbolic", true),
                      panel::artwork(muted || !sink ? "audio-volume-muted-symbolic" : "audio-volume-high-symbolic", true));

    requestLayout();
    if (layoutHeight() != before && onHeightChanged)
        onHeightChanged();
}

void ControlCenterView::updateConnections()
{
    if (!m_separate) {
        const NetworkDevices devices = m_services.networkDevices();
        m_ethernet->setChecked(devices.ethernet == NetworkDevices::Ethernet::Connected);
        m_ethernet->setStatus(ethernetStatus(devices.ethernet));
    }

    const bool hadConnections = !m_connections.empty();
    m_connections.clear();
    for (CardItem *card : {m_wireless, m_ethernet, m_bluetooth}) {
        if (card->isVisible())
            m_connections.push_back(card);
    }
    if (m_separate || useGrid()) {
        if (m_resize)
            m_resize->stop();
        if (useGrid())
            m_connectionExtent = 0;
        return;
    }

    const bool hasConnections = !m_connections.empty();
    if (hasConnections == hadConnections)
        return;
    const double target = hasConnections ? kRowStep : 0;
    if (!window() || !isVisible()) {
        if (m_resize)
            m_resize->stop();
        m_connectionExtent = target;
        return;
    }

    if (!m_resize) {
        m_resize = std::make_unique<ui::Animation>(window());
        m_resize->setDuration(status_panel::kHeightDuration);
        m_resize->setEasing(ui::Animation::Easing::Linear);
    }
    m_resize->stop();
    m_resize->onUpdate = [this, from = m_connectionExtent, target](double t) {
        m_connectionExtent = from + (target - from) * panel::glide(t);
        requestLayout();
        if (onHeightChanged)
            onHeightChanged();
    };
    m_resize->start();
}

std::vector<CardItem *> ControlCenterView::pills() const
{
    std::vector<CardItem *> result;
    for (CardItem *card : {m_wireless, m_bluetooth}) {
        if (card->isVisible())
            result.push_back(card);
    }
    return result;
}

std::vector<CardItem *> ControlCenterView::circles() const
{
    return {m_darkMode, m_doNotDisturb, m_camera, m_microphone, m_tiling, m_caffeine, m_screenshot};
}

std::vector<CardItem *> ControlCenterView::shownCircles() const
{
    std::vector<CardItem *> result;
    for (CardItem *card : circles()) {
        if (card->isVisible())
            result.push_back(card);
    }
    return result;
}

void ControlCenterView::applyCardShapes()
{
    const auto cardFor = [this](const std::string &id) -> CardItem * {
        if (id == "wireless")
            return m_wireless;
        if (id == "ethernet")
            return m_ethernet;
        if (id == "bluetooth")
            return m_bluetooth;
        if (id == "darkMode")
            return m_darkMode;
        if (id == "doNotDisturb")
            return m_doNotDisturb;
        if (id == "camera")
            return m_camera;
        if (id == "microphone")
            return m_microphone;
        if (id == "tiling")
            return m_tiling;
        if (id == "caffeine")
            return m_caffeine;
        if (id == "screenshot")
            return m_screenshot;
        return nullptr;
    };
    for (Tile &tile : m_tiles) {
        const auto [cols, rows] = tileGridSize(tile);
        const bool symbol = tileSymbol(tile);
        if (CardItem *card = cardFor(tile.id)) {
            card->setSymbolOnly(symbol);
            if (!m_separate)
                card->setShape(CardItem::Shape::Tile);
            else
                card->setShape((cols >= 2 || rows >= 2) ? CardItem::Shape::Pill : CardItem::Shape::Circle);
        } else if (tile.id == "media") {
            m_media->setSymbolOnly(symbol);
            m_media->setSquare(!symbol && m_separate && rows >= 2);
        }
    }
}

// The device users on top; Wi-Fi and Bluetooth beside the media square; the
// sliders; a row of circles.
double ControlCenterView::separateHeight() const
{
    const double cell = panel::kModuleCell;
    const double gap = panel::kModuleGap;
    std::vector<double> heights;
    if (m_users->isVisible())
        heights.push_back(m_users->heightForWidth(kSeparateWidth));
    heights.push_back(2 * cell + gap);
    for (const TileSlider *slider : {m_brightness, m_sound}) {
        if (slider->isVisible())
            heights.push_back(slider->heightForWidth(kSeparateWidth));
    }
    const double circleRows = std::ceil(double(shownCircles().size()) / 4.0);
    if (circleRows > 0)
        heights.push_back(circleRows * cell + std::max(0.0, circleRows - 1) * gap);
    double height = 0;
    for (double value : heights)
        height += value;
    return heights.empty() ? 0 : height + (heights.size() - 1) * gap;
}

double ControlCenterView::groupedHeight() const
{
    const double width = kInnerWidth;
    std::vector<double> heights;
    if (m_users->isVisible())
        heights.push_back(m_users->heightForWidth(width));
    heights.push_back(CardItem::kHeight + m_connectionExtent);
    const int circleRows = int((shownCircles().size() + 1) / 2);
    if (circleRows > 0)
        heights.push_back(CardItem::kHeight + (circleRows - 1) * kRowStep);
    if (m_brightness->isVisible())
        heights.push_back(m_brightness->heightForWidth(width));
    if (m_sound->isVisible())
        heights.push_back(m_sound->heightForWidth(width));
    double height = 0;
    for (double value : heights)
        height += value;
    return heights.empty() ? 0 : height + (heights.size() - 1) * kGap;
}

void ControlCenterView::layoutSeparate()
{
    const double cell = panel::kModuleCell;
    const double gap = panel::kModuleGap;
    double y = 0;
    if (m_users->isVisible()) {
        // A capsule as wide as its names, centred over the modules.
        const double height = m_users->heightForWidth(kSeparateWidth);
        const double width = m_users->widthFor(kSeparateWidth);
        m_users->setGeometry({(kSeparateWidth - width) / 2, y, width, height});
        y += height + gap;
    }

    const double half = 2 * cell + gap;
    // Mixed layout: Wi-Fi and Bluetooth as 2:1 pills beside the media square.
    double pillY = y;
    for (CardItem *pill : pills()) {
        pill->setGeometry({0, pillY, half, cell});
        pillY += cell + gap;
    }
    m_media->setGeometry({half + gap, y, half, half});
    y += half + gap;

    for (TileSlider *slider : {m_brightness, m_sound}) {
        if (!slider->isVisible())
            continue;
        const double height = slider->heightForWidth(kSeparateWidth);
        slider->setGeometry({0, y, kSeparateWidth, height});
        y += height + gap;
    }

    int col = 0;
    double rowY = y;
    for (CardItem *circle : shownCircles()) {
        if (col == 4) {
            col = 0;
            rowY += cell + gap;
        }
        circle->setGeometry({col * (cell + gap), rowY, cell, cell});
        ++col;
    }
}

double ControlCenterView::radiusOf(const ui::View *module) const
{
    if (!m_separate)
        return panel::tileRadius();
    if (module == m_users)
        return module->geometry().height / 2;
    if (module != m_media && module != m_brightness && module != m_sound)
        return std::min(module->geometry().width, module->geometry().height) / 2;
    const double radius = module == m_media ? panel::mediaRadius() : panel::moduleRadius();
    return std::min(radius, std::min(module->geometry().width, module->geometry().height) / 2);
}

render::GlassParams ControlCenterView::glassOf(const ui::View *module) const
{
    const ui::RectF rect = module->geometry();
    return panel::fittedGlass(module == m_media ? panel::mediaGlass() : panel::moduleGlass(),
                              std::min(rect.width, rect.height));
}

static base::RectF windowRect(const ui::View *view)
{
    const ui::PointF origin = view->mapToWindow({0, 0});
    const ui::PointF end = view->mapToWindow({view->geometry().width, view->geometry().height});
    return base::RectF(origin.x, origin.y, end.x - origin.x, end.y - origin.y);
}

void ControlCenterView::appendGlass(std::vector<render::BackdropItem> &items, float opacity,
                                    const GlassPresence &presence, const ui::View *skip) const
{
    if (opacity <= 0)
        return;
    const std::optional<PresenceStyle> &style = shellStyle().controlCenter.presence;
    const auto add = [&](const ui::View *module, bool circular) {
        const base::RectF rect = windowRect(module);
        if (!module->isVisible() || module == skip || rect.isEmpty())
            return;
        render::BackdropItem item;
        item.rect = rect;
        item.radius = radiusOf(module);
        item.opacity = opacity;
        item.circular = circular;
        items.push_back(presentItem(item, glassOf(module), style.value_or(PresenceStyle {}), presence));
    };
    add(m_users, true);
    for (const CardItem *pill : pills())
        add(pill, true);
    add(m_media, false);
    add(m_brightness, false);
    add(m_sound, false);
    for (CardItem *circle : circles())
        add(circle, true);
}

double ControlCenterView::contentHeight() const
{
    if (!useGrid())
        return m_separate ? separateHeight() : groupedHeight();
    return planGrid().height;
}

ControlCenterView::GridMetrics ControlCenterView::gridMetrics() const
{
    GridMetrics metrics;
    metrics.columns = gridColumns();
    metrics.gap = m_separate ? panel::kModuleGap : kGap;
    metrics.x0 = m_separate ? 0.0 : kGap;
    metrics.width = m_separate ? kSeparateWidth : kInnerWidth;
    if (m_separate) {
        metrics.cellWidth = panel::kModuleCell;
        metrics.rowHeight = panel::kModuleCell;
        metrics.symbolCell = panel::kModuleCell;
        metrics.stepWidth = panel::kModuleCell + panel::kModuleGap;
        return metrics;
    }
    // Four unit columns across the inner width: a compact tile is a square of
    // one unit, an ordinary tile fills two units and an extended tile fills
    // four. Sliders and the media tile may span any number of units.
    metrics.cellWidth = (metrics.width - (metrics.columns - 1) * metrics.gap) / metrics.columns;
    // A symbol-only tile is as tall as a normal card (so it lines up with the
    // WLAN and Bluetooth cards), and a square of that size inside its cell.
    // Then a 2x2 block of symbol tiles has exactly the size of a 2x2 media tile.
    metrics.rowHeight = CardItem::kHeight;
    metrics.symbolCell = metrics.rowHeight;
    metrics.stepWidth = metrics.cellWidth + metrics.gap;
    return metrics;
}

// The height a tile wants, apart from a taller row it may share with compact
// tiles.
double ControlCenterView::slotNaturalHeight(const GridSlot &slot, const GridMetrics &metrics) const
{
    const Tile *tile = findTile(slot.id);
    const double rowsHeight = slot.rows * metrics.rowHeight + (slot.rows - 1) * metrics.gap;
    if (!tile)
        return rowsHeight;
    if (tileSymbol(*tile))
        return metrics.symbolCell;
    if (!m_separate && sliderTile(slot.id)) {
        // A grouped slider carries a title above its line.
        const double tileWidth = slot.cols * metrics.cellWidth + (slot.cols - 1) * metrics.gap;
        return tile->view->heightForWidth(tileWidth);
    }
    return rowsHeight;
}

// The slot's final rectangle on screen: a tile centres in a taller row and a
// compact tile is a square centred in its cell.
ui::RectF ControlCenterView::slotTileRect(const GridSlot &slot, const GridMetrics &metrics, double outerTop) const
{
    ui::RectF rect = slot.rect;
    rect.y += outerTop;
    const Tile *tile = findTile(slot.id);
    if (!tile)
        return rect;
    const double natural = slotNaturalHeight(slot, metrics);
    if (natural > 0 && natural < rect.height - 0.01) {
        rect.y += (rect.height - natural) / 2;
        rect.height = natural;
    }
    if (tileSymbol(*tile)) {
        const double side = std::min({rect.width, rect.height, metrics.symbolCell});
        rect = {rect.x + (rect.width - side) / 2, rect.y + (rect.height - side) / 2, side, side};
    }
    return rect;
}

// The tile's default size in grid columns (1..4) and rows (1..4).
//
// In the grouped look an ordinary card is half the panel wide (two units)
// and an extended one the full width (four); the sliders start full width
// and the media tile is a half-panel square. In the separate look the cells
// are the round modules' own.
std::pair<int, int> ControlCenterView::defaultTileSize(const Tile &tile) const
{
    int cols = 1;
    int rows = 1;
    if (m_separate) {
        if (tile.id == "media") {
            cols = 2;
            rows = tile.large ? 2 : 1;
        } else if (sliderTile(tile.id)) {
            cols = tile.large ? 4 : 2;
        } else {
            cols = tile.large ? 2 : 1;
        }
    } else {
        if (tile.id == "media") {
            cols = tile.large ? 2 : 4;
            rows = tile.large ? 2 : 1;
        } else if (sliderTile(tile.id)) {
            cols = tile.large ? 4 : 2;
        } else {
            cols = tile.large ? 4 : 2;
        }
    }
    return {cols, rows};
}

bool ControlCenterView::sliderTile(const std::string &id) const
{
    return id == "brightness" || id == "sound";
}

bool ControlCenterView::symbolSizeTile(const std::string &id) const
{
    return id != "brightness" && id != "sound" && id != "media";
}

bool ControlCenterView::tileSymbol(const Tile &tile) const
{
    return tile.customSymbol && symbolSizeTile(tile.id);
}

// The tile's size in grid units (columns and rows).
//
// The grid is four unit columns across in every look. A compact tile takes
// one unit: a square cell holding only its glyph. An ordinary card takes two
// units (half the panel) or four (the full width). The media tile and the
// sliders (music, sound and brightness) take any width from one to four
// units, and the media tile may also be one to four rows tall; the panel
// keeps whatever empty cells that leaves.
std::pair<int, int> ControlCenterView::tileGridSize(const Tile &tile) const
{
    int cols = 1;
    int rows = 1;
    if (tile.customSymbol && symbolSizeTile(tile.id))
        return {1, 1};
    if (tile.customCols > 0 && tile.customRows > 0) {
        cols = tile.customCols;
        rows = tile.customRows;
    } else {
        const std::pair<int, int> size = defaultTileSize(tile);
        cols = size.first;
        rows = size.second;
    }
    cols = std::clamp(cols, 1, gridColumns());
    rows = std::clamp(rows, 1, kMaxTileRows);
    if (sliderTile(tile.id)) {
        // A slider is one row high; a separate module keeps room for its line.
        rows = 1;
        if (m_separate)
            cols = std::clamp(cols, 2, gridColumns());
        return {cols, rows};
    }
    if (!m_separate && tile.id != "media") {
        // Grouped cards keep half-panel columns: two or the full four.
        cols = cols <= 2 ? 2 : 4;
    }
    return {cols, rows};
}

bool ControlCenterView::tileShown(const Tile &tile) const
{
    return tile.available && !tile.hidden;
}

bool ControlCenterView::hasHiddenTiles() const
{
    for (const Tile &tile : m_tiles) {
        if (tile.available && tile.hidden)
            return true;
    }
    return false;
}

ControlCenterView::GridPlan ControlCenterView::planGrid() const
{
    GridPlan plan;
    const GridMetrics metrics = gridMetrics();
    const int columns = metrics.columns;
    const double gap = metrics.gap;
    const double cellWidth = metrics.cellWidth;
    const double rowHeight = metrics.rowHeight;
    const double x0 = metrics.x0;
    const double width = metrics.width;
    if (m_users->isVisible())
        plan.usersHeight = m_users->heightForWidth(width);
    const double y0 = plan.usersHeight > 0 ? plan.usersHeight + gap : 0;

    // While a tile is held, the grid follows the order it would land in; the
    // saved order only changes on release.
    std::vector<const Tile *> ordered;
    ordered.reserve(m_tiles.size());
    if (m_drag.active && !m_drag.order.empty()) {
        for (const std::string &id : m_drag.order) {
            if (const Tile *tile = findTile(id))
                ordered.push_back(tile);
        }
        for (const Tile &tile : m_tiles) {
            if (std::find_if(ordered.begin(), ordered.end(), [&tile](const Tile *shown) { return shown->id == tile.id; })
                == ordered.end())
                ordered.push_back(&tile);
        }
    } else {
        for (const Tile &tile : m_tiles)
            ordered.push_back(&tile);
    }

    std::vector<std::vector<bool>> occupied;
    const auto ensureRows = [&](int rows) {
        while (int(occupied.size()) < rows)
            occupied.emplace_back(size_t(columns), false);
    };
    int maxRows = 0;
    // Tiles flow in order: each goes into the first free place at or after
    // the cursor. A tile that does not fit the rest of a row wraps to the
    // next one, leaving that space empty; holes before the cursor are never
    // filled by a later tile. That keeps the order and lets the user leave
    // empty spots on purpose.
    int cursorRow = 0;
    int cursorCol = 0;
    for (const Tile *tilePtr : ordered) {
        const Tile &tile = *tilePtr;
        if (!tileShown(tile))
            continue;
        const std::pair<int, int> size = tileGridSize(tile);
        const int cols = std::min(size.first, columns);
        const int rows = size.second;
        int row = cursorRow;
        int col = cursorCol;
        for (;;) {
            if (col + cols > columns) {
                col = 0;
                ++row;
                continue;
            }
            ensureRows(row + rows);
            bool free = true;
            for (int r = 0; r < rows && free; ++r) {
                for (int c = 0; c < cols; ++c) {
                    if (occupied[size_t(row + r)][size_t(col + c)]) {
                        free = false;
                        break;
                    }
                }
            }
            if (free)
                break;
            ++col;
        }
        for (int r = 0; r < rows; ++r) {
            for (int c = 0; c < cols; ++c)
                occupied[size_t(row + r)][size_t(col + c)] = true;
        }
        GridSlot slot;
        slot.id = tile.id;
        slot.col = col;
        slot.row = row;
        slot.cols = cols;
        slot.rows = rows;
        plan.slots.push_back(std::move(slot));
        maxRows = std::max(maxRows, row + rows);
        cursorRow = row;
        cursorCol = col + cols;
        if (cursorCol >= columns) {
            cursorRow = row + 1;
            cursorCol = 0;
        }
    }

    // Grow each row to its tallest tile. A compact tile is a square cell and
    // a grouped slider carries a title above its line; an ordinary tile in a
    // taller row (beside compact or multi-row tiles) keeps its own height and
    // centres.
    std::vector<double> rowHeights(size_t(maxRows), rowHeight);
    for (const GridSlot &slot : plan.slots) {
        double natural = slot.rows * rowHeight + (slot.rows - 1) * gap;
        const Tile *tile = findTile(slot.id);
        if (tile) {
            if (tileSymbol(*tile)) {
                natural = metrics.symbolCell;
            } else if (sliderTile(slot.id) && !m_separate) {
                const double tileWidth = slot.cols * cellWidth + (slot.cols - 1) * gap;
                natural = tile->view->heightForWidth(tileWidth);
            }
        }
        const double share = std::max(0.0, (natural - (slot.rows - 1) * gap) / slot.rows);
        for (int r = slot.row; r < slot.row + slot.rows && r < maxRows; ++r)
            rowHeights[size_t(r)] = std::max(rowHeights[size_t(r)], share);
    }
    std::vector<double> rowTops(size_t(maxRows), y0);
    double y = y0;
    for (int row = 0; row < maxRows; ++row) {
        rowTops[size_t(row)] = y;
        y += rowHeights[size_t(row)] + gap;
    }
    for (GridSlot &slot : plan.slots) {
        double height = (slot.rows - 1) * gap;
        for (int r = slot.row; r < slot.row + slot.rows && r < maxRows; ++r)
            height += rowHeights[size_t(r)];
        slot.rect = {x0 + slot.col * (cellWidth + gap), rowTops[size_t(slot.row)],
                     slot.cols * cellWidth + (slot.cols - 1) * gap, height};
    }
    const double tilesHeight = maxRows > 0 ? y - gap - y0 : 0;
    plan.height = plan.usersHeight + (plan.usersHeight > 0 && tilesHeight > 0 ? gap : 0) + tilesHeight;
    return plan;
}

double ControlCenterView::moreControlsHeight() const
{
    if (!m_moreLabel)
        return 0;
    const double width = m_separate ? kSeparateWidth : kInnerWidth;
    int rows = 0;
    double x = 0;
    for (const Tile &tile : m_tiles) {
        if (!tile.chip || !tile.available || !tile.hidden)
            continue;
        const double chipWidth = tile.chip->preferredWidth();
        if (rows == 0 || (x > 0 && x + chipWidth > width)) {
            ++rows;
            x = 0;
        }
        x += chipWidth + kChipGap;
    }
    if (rows == 0)
        return 0;
    const double labelHeight = std::max(16.0, m_moreLabel->sizeHint().height);
    return labelHeight + kMoreGap + rows * kChipHeight + (rows - 1) * kChipGap;
}

double ControlCenterView::editChromeHeight() const
{
    if (!m_editing)
        return 0;
    // The gap under the Done pill is added by layoutHeight(), the same as
    // the Control Center's own bottom padding.
    double extra = kEditTopGap + kEditButtonHeight;
    const double more = moreControlsHeight();
    if (more > 0)
        extra += more + kEditTopGap;
    return extra;
}

double ControlCenterView::layoutHeight() const
{
    // One panel: the same inner gap above the first tile and below the last
    // one, so the bottom tile never touches or is cut by the container.
    // Separate modules have no shared container; their edit controls keep
    // their own small bottom gap.
    const double top = m_separate ? 0.0 : kGap;
    const double bottom = m_separate ? (m_editing ? kEditBottomGap : 0.0) : kGap;
    return top + contentHeight() + editChromeHeight() + bottom;
}

double ControlCenterView::windowHeight(double scale) const
{
    double size = std::ceil(layoutHeight());
    if (!m_separate)
        return size;
    for (int i = 0; i < 120 && std::abs(size * scale - std::round(size * scale)) > 0.001; ++i)
        ++size;
    return size;
}

void ControlCenterView::layoutGrouped()
{
    const double width = kInnerWidth;
    double y = kGap;

    if (m_users->isVisible()) {
        const double height = m_users->heightForWidth(width);
        m_users->setGeometry({kGap, y, width, height});
        y += height + kGap;
    }

    const double area = CardItem::kHeight + m_connectionExtent;
    for (CardItem *card : m_connections)
        card->setClipsChildren(m_connectionExtent < kRowStep);
    if (m_connections.size() == 2) {
        const double row = (area - kGap) / 2;
        m_connections[0]->setGeometry({kGap, y, kColumn, row});
        m_connections[1]->setGeometry({kGap, y + row + kGap, kColumn, row});
        m_media->setGeometry({kColumn + 2 * kGap, y, kColumn, area});
    } else {
        const double row = std::max(0.0, m_connectionExtent - kGap);
        if (!m_connections.empty())
            m_connections.front()->setGeometry({kGap, y, width, row});
        m_media->setGeometry({kGap, y + m_connectionExtent, width, CardItem::kHeight});
    }
    y += area + kGap;

    int index = 0;
    for (CardItem *card : shownCircles()) {
        card->setGeometry({kGap + (index % 2) * (kColumn + kGap), y + (index / 2) * kRowStep,
                           kColumn, CardItem::kHeight});
        ++index;
    }
    y += int((shownCircles().size() + 1) / 2) * kRowStep;

    for (TileSlider *slider : {m_brightness, m_sound}) {
        if (!slider->isVisible())
            continue;
        const double height = slider->heightForWidth(width);
        slider->setGeometry({kGap, y, width, height});
        y += height + kGap;
    }
}

void ControlCenterView::layoutGrid()
{
    const double outerTop = m_separate ? 0.0 : kGap;
    const double width = m_separate ? kSeparateWidth : kInnerWidth;
    const GridPlan plan = planGrid();
    const GridMetrics metrics = gridMetrics();
    if (m_users->isVisible()) {
        const double height = plan.usersHeight;
        const double usersWidth = m_separate ? m_users->widthFor(width) : width;
        const double x = m_separate ? (kSeparateWidth - usersWidth) / 2 : kGap;
        m_users->setGeometry({x, outerTop, usersWidth, height});
    }
    for (Tile &tile : m_tiles)
        tile.view->setVisible(tileShown(tile));
    // Tiles on their way to a new slot glide there instead of jumping.
    const double glideT = m_shiftT < 1 ? panel::glide(std::clamp(m_shiftT, 0.0, 1.0)) : 1.0;
    for (const GridSlot &slot : plan.slots) {
        Tile *tile = findTile(slot.id);
        if (!tile)
            continue;
        const ui::RectF rect = slotTileRect(slot, metrics, outerTop);
        tile->rect = rect;
        if (m_drag.active && tile->id == m_drag.id) {
            // The held tile floats under the pointer; its slot is left open
            // and painted as the landing spot.
            m_drag.slot = rect;
            m_drag.slotRound = tileSymbol(*tile);
            m_drag.slotRadius = radiusOf(tile->view);
            tile->shifting = false;
            tile->view->setGeometry(floatingRect());
            continue;
        }
        ui::RectF geometry = rect;
        if (m_shiftT < 1 && tile->shifting) {
            const ui::RectF &from = tile->shiftFrom;
            geometry = {from.x + (rect.x - from.x) * glideT, from.y + (rect.y - from.y) * glideT,
                        from.width + (rect.width - from.width) * glideT,
                        from.height + (rect.height - from.height) * glideT};
        } else {
            tile->shifting = false;
        }
        tile->view->setGeometry(geometry);
    }
}

void ControlCenterView::layoutEditControls(double contentBottom)
{
    const double x0 = m_separate ? 0.0 : kGap;
    const double width = m_separate ? kSeparateWidth : kInnerWidth;
    const ui::Color ink = panel::moduleTextColor(this);
    const double more = m_editing ? moreControlsHeight() : 0;
    double y = contentBottom;
    if (m_editing && more > 0) {
        y += kEditTopGap;
        if (m_moreLabel) {
            m_moreLabel->setColor(ink);
            m_moreLabel->setVisible(true);
            const ui::SizeF hint = m_moreLabel->sizeHint();
            m_moreLabel->setGeometry({x0, y, width, hint.height});
            y += hint.height + kMoreGap;
        }
        double x = x0;
        for (Tile &tile : m_tiles) {
            if (!tile.chip)
                continue;
            const bool show = tile.available && tile.hidden;
            tile.chip->setVisible(show);
            if (!show)
                continue;
            tile.chip->setInk(ink);
            const double chipWidth = tile.chip->preferredWidth();
            if (x > x0 && x + chipWidth > x0 + width) {
                x = x0;
                y += kChipHeight + kChipGap;
            }
            tile.chip->setGeometry({x, y, chipWidth, kChipHeight});
            x += chipWidth + kChipGap;
        }
        y += kChipHeight + kEditTopGap;
    } else {
        if (m_moreLabel)
            m_moreLabel->setVisible(false);
        for (Tile &tile : m_tiles) {
            if (tile.chip)
                tile.chip->setVisible(false);
        }
        if (m_editing)
            y += kEditTopGap;
    }
    if (m_editButton) {
        if (m_editing) {
            const double buttonWidth = m_editButton->preferredWidth();
            m_editButton->setGeometry({x0 + (width - buttonWidth) / 2, y, buttonWidth, kEditButtonHeight});
            m_editButton->setVisible(true);
            raiseChild(m_editButton);
        } else {
            m_editButton->setVisible(false);
        }
    }
}

void ControlCenterView::layout()
{
    if (m_darkModeShown != ui::Theme::current().darkMode) {
        m_darkModeShown = ui::Theme::current().darkMode;
        m_darkMode->setChecked(m_darkModeShown);
        m_darkMode->setStatus(m_darkModeShown ? tr("On") : tr("Off"));
        m_media->setState(m_services.media());
    }
    if (useGrid())
        layoutGrid();
    else if (m_separate)
        layoutSeparate();
    else
        layoutGrouped();

    if (!useGrid()) {
        for (Tile &tile : m_tiles)
            tile.rect = tile.view->isVisible() ? tile.view->geometry() : ui::RectF();
    }

    const double contentBottom = (m_separate ? 0.0 : kGap) + contentHeight();
    layoutEditControls(contentBottom);

    for (Tile &tile : m_tiles) {
        const bool shown = tileShown(tile);
        if (m_editing && shown) {
            if (!tile.chrome) {
                const std::string id = tile.id;
                tile.chrome = addChild<ControlCenterEditChrome>(
                        [this, id] { removeTile(id); }, [this, id] { beginTileResize(id); },
                        [this, id](ui::PointF delta) { resizeTile(id, delta); }, [this] { endTileResize(); },
                        [this, id](ui::PointF point) { beginTileDrag(id, point); },
                        [this, id](ui::PointF point) { updateTileDrag(id, point); },
                        [this, id](bool commit) { endTileDrag(id, commit); },
                        [this, id] { toggleSymbolSize(id); });
            }
            const ui::RectF visual = tile.view->geometry();
            tile.chrome->setInk(panel::moduleTextColor(this));
            const bool roundTile = !m_separate && tileSymbol(tile);
            tile.chrome->setRadius(roundTile ? std::min(visual.width, visual.height) / 2
                                             : radiusOf(tile.view));
            tile.chrome->setGeometry(visual);
            tile.chrome->setVisible(true);
            raiseChild(tile.chrome);
        } else if (tile.chrome) {
            ui::View *chrome = tile.chrome;
            tile.chrome = nullptr;
            (void)takeChild(chrome);
        }
    }
    if (m_drag.active) {
        // The held tile and its chrome stay above everything else.
        if (Tile *held = findTile(m_drag.id)) {
            raiseChild(held->view);
            if (held->chrome)
                raiseChild(held->chrome);
        }
    }
}

void ControlCenterView::paint(ui::Painter &painter)
{
    // Where the held tile will land: a clear open slot under the other
    // tiles, round for a symbol.
    if (!m_drag.active || m_drag.slot.width <= 0 || m_drag.slot.height <= 0)
        return;
    const bool dark = panel::dark(this);
    const ui::Color fill = dark ? ui::Color {255, 255, 255, 26} : ui::Color {0, 0, 0, 16};
    const ui::Color rim = dark ? ui::Color {255, 255, 255, 72} : ui::Color {0, 0, 0, 50};
    const ui::RectF slot = m_drag.slot.adjusted(0.75, 0.75, -0.75, -0.75);
    if (m_drag.slotRound) {
        painter.fillEllipse(m_drag.slot, fill);
        painter.drawSmoothRectangle(slot, slot.height / 2, ui::Color {0, 0, 0, 0}, 1.5, rim);
    } else {
        const double radius = std::min(m_drag.slotRadius, std::min(slot.width, slot.height) / 2);
        painter.drawSmoothRectangle(slot, radius, fill, 1.5, rim);
    }
}

void ControlCenterView::registerTile(std::string id, ui::View *view, bool largeDefault)
{
    Tile tile;
    tile.id = std::move(id);
    tile.view = view;
    tile.large = largeDefault;
    m_tiles.push_back(std::move(tile));
}

ControlCenterView::Tile *ControlCenterView::findTile(const std::string &id)
{
    const auto it = std::find_if(m_tiles.begin(), m_tiles.end(), [&id](const Tile &tile) { return tile.id == id; });
    return it == m_tiles.end() ? nullptr : &*it;
}

const ControlCenterView::Tile *ControlCenterView::findTile(const std::string &id) const
{
    const auto it = std::find_if(m_tiles.begin(), m_tiles.end(), [&id](const Tile &tile) { return tile.id == id; });
    return it == m_tiles.end() ? nullptr : &*it;
}

std::string ControlCenterView::tileTitle(const std::string &id) const
{
    if (id == "wireless")
        return tr("Wi-Fi");
    if (id == "ethernet")
        return tr("Ethernet");
    if (id == "bluetooth")
        return tr("Bluetooth");
    if (id == "darkMode")
        return tr("Dark Mode");
    if (id == "doNotDisturb")
        return tr("Do Not Disturb");
    if (id == "camera")
        return tr("Camera");
    if (id == "microphone")
        return tr("Microphone");
    if (id == "tiling")
        return tr("Tiling");
    if (id == "caffeine")
        return tr("Caffeine");
    if (id == "screenshot")
        return tr("Screenshot");
    if (id == "media")
        return tr("Now Playing");
    if (id == "brightness")
        return tr("Display");
    if (id == "sound")
        return tr("Sound");
    return {};
}

void ControlCenterView::setTileAvailable(const std::string &id, bool available)
{
    if (Tile *tile = findTile(id))
        tile->available = available;
}

void ControlCenterView::applyTileVisibility()
{
    for (Tile &tile : m_tiles)
        tile.view->setVisible(tileShown(tile));
}

void ControlCenterView::loadLayout()
{
    base::Settings settings(settingsPath());
    const bool freeSizes = settings.boolValue("ControlCenter/FreeSizes", false);
    const bool hasOrder = settings.contains("ControlCenter/Order");
    const bool hasHidden = settings.contains("ControlCenter/Hidden");
    const bool hasLarge = settings.contains("ControlCenter/Large");
    const bool hasSizes = settings.contains("ControlCenter/Sizes");
    m_customLayout = hasOrder || hasHidden || hasLarge || hasSizes;
    if (!m_customLayout)
        return;
    if (hasOrder) {
        const std::vector<std::string> order = settings.stringListValue("ControlCenter/Order");
        std::vector<Tile> ordered;
        for (const std::string &id : order) {
            const auto it = std::find_if(m_tiles.begin(), m_tiles.end(),
                                         [&id](const Tile &tile) { return tile.id == id; });
            if (it == m_tiles.end())
                continue;
            ordered.push_back(std::move(*it));
            m_tiles.erase(it);
        }
        for (Tile &tile : m_tiles)
            ordered.push_back(std::move(tile));
        m_tiles = std::move(ordered);
    }
    if (hasHidden) {
        const std::vector<std::string> hidden = settings.stringListValue("ControlCenter/Hidden");
        const std::set<std::string> hiddenSet(hidden.begin(), hidden.end());
        for (Tile &tile : m_tiles)
            tile.hidden = hiddenSet.count(tile.id) > 0;
    }
    if (hasLarge) {
        const std::vector<std::string> large = settings.stringListValue("ControlCenter/Large");
        const std::set<std::string> largeSet(large.begin(), large.end());
        for (Tile &tile : m_tiles)
            tile.large = largeSet.count(tile.id) > 0;
    }
    if (hasSizes) {
        const std::vector<std::string> sizes = settings.stringListValue("ControlCenter/Sizes");
        for (const std::string &entry : sizes) {
            const size_t colon = entry.find(':');
            const size_t x = colon == std::string::npos ? std::string::npos : entry.find('x', colon + 1);
            if (colon == std::string::npos || x == std::string::npos)
                continue;
            Tile *tile = findTile(entry.substr(0, colon));
            if (!tile)
                continue;
            try {
                const int cols = std::stoi(entry.substr(colon + 1, x - colon - 1));
                std::string rowsText = entry.substr(x + 1);
                const bool symbol = !rowsText.empty() && (rowsText.back() == 's' || rowsText.back() == 'S');
                if (symbol)
                    rowsText.pop_back();
                const int rows = std::stoi(rowsText);
                if (symbol) {
                    // "1x1s": the compact glyph size. Sliders and the media
                    // tile keep their grid sizes only.
                    tile->customSymbol = symbolSizeTile(tile->id);
                    tile->customCols = tile->customSymbol ? 1 : 0;
                    tile->customRows = tile->customSymbol ? 1 : 0;
                } else if (cols > 0 && rows > 0) {
                    tile->customSymbol = false;
                    // Sizes saved before free scaling stored the grouped look's
                    // half-panel columns (1 or 2); they are full grid columns
                    // (1..4) now, and free spans may leave empty cells.
                    tile->customCols = (!m_separate && !freeSizes) ? std::clamp(cols * 2, 2, 4) : cols;
                    tile->customRows = std::clamp(rows, 1, kMaxTileRows);
                }
            } catch (...) {
            }
        }
    }
}

void ControlCenterView::saveLayout()
{
    base::Settings settings(settingsPath());
    std::vector<std::string> order;
    std::vector<std::string> hidden;
    std::vector<std::string> large;
    std::vector<std::string> sizes;
    for (const Tile &tile : m_tiles) {
        order.push_back(tile.id);
        if (tile.hidden)
            hidden.push_back(tile.id);
        if (tile.large)
            large.push_back(tile.id);
        if (tile.customSymbol && symbolSizeTile(tile.id))
            sizes.push_back(tile.id + ":1x1s");
        else if (tile.customCols > 0 && tile.customRows > 0)
            sizes.push_back(tile.id + ":" + std::to_string(tile.customCols) + "x" + std::to_string(tile.customRows));
    }
    settings.setValue("ControlCenter/Order", order);
    settings.setValue("ControlCenter/Hidden", hidden);
    settings.setValue("ControlCenter/Large", large);
    settings.setValue("ControlCenter/Sizes", sizes);
    settings.setValue("ControlCenter/FreeSizes", true);
    settings.sync();
}

void ControlCenterView::setEditing(bool editing)
{
    if (m_editing == editing)
        return;
    const double before = layoutHeight();
    if (!editing)
        cancelTileDrag();
    m_editing = editing;
    m_resizeId.clear();
    if (!m_editing) {
        if (m_moreLabel)
            m_moreLabel->setVisible(false);
        for (Tile &tile : m_tiles) {
            if (tile.chip)
                tile.chip->setVisible(false);
            if (tile.chrome) {
                ui::View *chrome = tile.chrome;
                tile.chrome = nullptr;
                (void)takeChild(chrome);
            }
        }
    }
    requestLayout();
    if (layoutHeight() != before && onHeightChanged)
        onHeightChanged();
}

void ControlCenterView::removeTile(const std::string &id)
{
    Tile *tile = findTile(id);
    if (!tile || tile->hidden)
        return;
    const double before = layoutHeight();
    tile->hidden = true;
    m_customLayout = true;
    saveLayout();
    applyTileVisibility();
    requestLayout();
    if (layoutHeight() != before && onHeightChanged)
        onHeightChanged();
}

void ControlCenterView::addTile(const std::string &id)
{
    Tile *tile = findTile(id);
    if (!tile || !tile->hidden || !tile->available)
        return;
    const double before = layoutHeight();
    tile->hidden = false;
    m_customLayout = true;
    saveLayout();
    applyTileVisibility();
    requestLayout();
    if (layoutHeight() != before && onHeightChanged)
        onHeightChanged();
}

void ControlCenterView::beginTileResize(const std::string &id)
{
    Tile *tile = findTile(id);
    if (!tile || !tileShown(*tile)) {
        m_resizeId.clear();
        return;
    }
    const std::pair<int, int> size = tileGridSize(*tile);
    m_resizeId = id;
    m_resizeStartCols = size.first;
    m_resizeStartRows = size.second;
    m_resizeStartSymbol = tile->customSymbol && symbolSizeTile(id);
}

void ControlCenterView::resizeTile(const std::string &id, ui::PointF delta)
{
    if (m_resizeId != id)
        return;
    Tile *tile = findTile(id);
    if (!tile)
        return;
    const GridMetrics metrics = gridMetrics();
    const double columnStep = std::max(1.0, metrics.cellWidth + metrics.gap);
    const double rowStep = std::max(1.0, metrics.rowHeight + metrics.gap);
    const bool slider = sliderTile(id);
    // The media tile and the sliders (music, sound and brightness) follow the
    // pointer one unit column at a time. Grouped cards keep their half-panel
    // steps (ordinary to extended); separate cards follow one unit column.
    const bool freeWidth = slider || id == "media" || m_separate;
    int stepCols = int(std::lround(delta.x / columnStep));
    if (!freeWidth)
        stepCols = int(std::lround(delta.x / (2 * columnStep))) * 2;
    const int stepRows = slider ? 0 : int(std::lround(delta.y / rowStep));
    int cols = m_resizeStartCols + stepCols;
    int rows = m_resizeStartRows + stepRows;
    bool symbol = tile->customSymbol;
    const bool canSymbol = symbolSizeTile(id);
    if (canSymbol) {
        // The size ladder runs ... 4x2, 2x2, 2x1, 1x1, then the compact
        // glyph size. Dragging the handle inward past one cell makes the tile
        // compact; dragging outward from it gives the tile back its text.
        if (m_resizeStartSymbol) {
            symbol = stepCols <= 0 && stepRows <= 0;
            if (!symbol) {
                cols = std::max(1, stepCols);
                rows = std::max(1, stepRows);
            }
        } else if (cols <= 0 || rows <= 0) {
            symbol = true;
        } else {
            symbol = false;
        }
    } else {
        symbol = false;
    }
    if (symbol) {
        cols = 1;
        rows = 1;
    } else {
        cols = std::clamp(cols, 1, metrics.columns);
        rows = std::clamp(rows, 1, kMaxTileRows);
        if (slider) {
            rows = 1;
            if (m_separate)
                cols = std::clamp(cols, 2, metrics.columns);
        } else if (!m_separate && id != "media") {
            // Grouped cards keep half-panel columns: two or the full four.
            cols = cols <= 2 ? 2 : 4;
        }
    }
    if (tile->customSymbol == symbol && tile->customCols == cols && tile->customRows == rows)
        return;
    tile->customSymbol = symbol;
    tile->customCols = cols;
    tile->customRows = rows;
    m_customLayout = true;
    applyCardShapes();
    requestLayout();
    if (onHeightChanged)
        onHeightChanged();
}

void ControlCenterView::toggleSymbolSize(const std::string &id)
{
    if (!symbolSizeTile(id))
        return;
    Tile *tile = findTile(id);
    if (!tile || !tileShown(*tile))
        return;
    if (tile->customSymbol) {
        tile->customSymbol = false;
        tile->customCols = 1;
        tile->customRows = 1;
    } else {
        tile->customSymbol = true;
        tile->customCols = 1;
        tile->customRows = 1;
    }
    m_customLayout = true;
    saveLayout();
    applyCardShapes();
    requestLayout();
    if (onHeightChanged)
        onHeightChanged();
}

void ControlCenterView::endTileResize()
{
    if (m_resizeId.empty())
        return;
    m_resizeId.clear();
    m_customLayout = true;
    saveLayout();
}

// ------------------------------------------------------------ tile dragging

ui::RectF ControlCenterView::floatingRect() const
{
    // The held tile stays within the tiles' area, so it never gets lost.
    const double left = m_separate ? 0.0 : kGap;
    const double top = left;
    const double areaWidth = m_separate ? kSeparateWidth : kInnerWidth;
    const double areaHeight = std::max(0.0, contentHeight());
    const double maxX = std::max(left, left + areaWidth - m_drag.size.width);
    const double maxY = std::max(top, top + areaHeight - m_drag.size.height);
    const double x = std::clamp(m_drag.pointer.x - m_drag.grab.x, left, maxX);
    const double y = std::clamp(m_drag.pointer.y - m_drag.grab.y, top, maxY);
    return {x, y, m_drag.size.width, m_drag.size.height};
}

void ControlCenterView::applyDragGeometry()
{
    if (!m_drag.active)
        return;
    Tile *tile = findTile(m_drag.id);
    if (!tile)
        return;
    const ui::RectF rect = floatingRect();
    tile->view->setGeometry(rect);
    if (tile->chrome)
        tile->chrome->setGeometry(rect);
    raiseChild(tile->view);
    if (tile->chrome)
        raiseChild(tile->chrome);
}

void ControlCenterView::clearShiftFrom()
{
    for (Tile &tile : m_tiles)
        tile.shifting = false;
}

void ControlCenterView::stopShiftAnimation()
{
    if (m_shift)
        m_shift->stop();
    m_shiftT = 1;
    clearShiftFrom();
}

void ControlCenterView::startShiftAnimation()
{
    // Remember where every other tile is now; the next layouts glide them
    // from there to the slots the new order gives them.
    for (Tile &tile : m_tiles) {
        if (!tileShown(tile) || tile.id == m_drag.id) {
            tile.shifting = false;
            continue;
        }
        tile.shiftFrom = tile.view->geometry();
        tile.shifting = tile.view->isVisible();
    }
    ui::Window *win = window();
    if (!win) {
        m_shiftT = 1;
        clearShiftFrom();
        return;
    }
    if (!m_shift) {
        m_shift = std::make_unique<ui::Animation>(win);
        m_shift->setDuration(std::chrono::milliseconds(170));
        m_shift->setEasing(ui::Animation::Easing::Linear);
        m_shift->onUpdate = [this](double t) {
            m_shiftT = t;
            requestLayout();
        };
        m_shift->onFinished = [this] {
            m_shiftT = 1;
            clearShiftFrom();
            requestLayout();
        };
    }
    m_shiftT = 0;
    m_shift->stop();
    m_shift->start();
}

void ControlCenterView::beginTileDrag(const std::string &id, ui::PointF windowPoint)
{
    Tile *tile = findTile(id);
    if (!tile || !tileShown(*tile) || !m_editing)
        return;
    if (m_drag.active) {
        const std::string held = m_drag.id;
        endTileDrag(held, false);
    }
    stopShiftAnimation();
    const double before = layoutHeight();
    const bool wasGrid = useGrid();
    // A move works on the grid, where the order decides the places.
    m_customLayout = true;
    m_drag = TileDrag {};
    m_drag.id = id;
    for (const Tile &each : m_tiles)
        m_drag.order.push_back(each.id);
    m_drag.active = true;
    const GridMetrics metrics = gridMetrics();
    const GridPlan plan = planGrid();
    const double outerTop = m_separate ? 0.0 : kGap;
    bool found = false;
    for (const GridSlot &slot : plan.slots) {
        if (slot.id != id)
            continue;
        m_drag.slot = slotTileRect(slot, metrics, outerTop);
        m_drag.size = m_drag.slot.size();
        found = true;
        break;
    }
    if (!found || m_drag.size.width <= 0 || m_drag.size.height <= 0) {
        m_drag = TileDrag {};
        requestLayout();
        return;
    }
    const ui::PointF point = mapFromWindow(windowPoint);
    m_drag.pointer = point;
    // Hold the tile where it was taken: the pointer keeps its place on it.
    m_drag.grab = {std::clamp(point.x - m_drag.slot.x, 0.0, m_drag.size.width),
                   std::clamp(point.y - m_drag.slot.y, 0.0, m_drag.size.height)};
    m_drag.slotRound = tileSymbol(*tile);
    m_drag.slotRadius = m_separate ? panel::moduleRadius() : panel::tileRadius();
    applyDragGeometry();
    requestPaint();
    requestLayout();
    if ((!wasGrid || layoutHeight() != before) && onHeightChanged)
        onHeightChanged();
}

void ControlCenterView::updateTileDrag(const std::string &id, ui::PointF windowPoint)
{
    if (!m_drag.active || m_drag.id != id)
        return;
    const ui::PointF point = mapFromWindow(windowPoint);
    if (point == m_drag.pointer)
        return;
    m_drag.pointer = point;
    applyDragGeometry();
    updateDragTarget();
}

void ControlCenterView::updateDragTarget()
{
    if (!m_drag.active)
        return;
    // Which tile the pointer points at decides where the held tile goes: the
    // left half of a tile puts it before that tile, the right half after it.
    const GridMetrics metrics = gridMetrics();
    const GridPlan plan = planGrid();
    const double outerTop = m_separate ? 0.0 : kGap;
    const ui::PointF point = m_drag.pointer;
    const Tile *over = nullptr;
    bool before = false;
    double best = 1e30;
    for (const GridSlot &slot : plan.slots) {
        if (slot.id == m_drag.id)
            continue;
        const ui::RectF rect = slotTileRect(slot, metrics, outerTop);
        if (rect.width <= 0 || rect.height <= 0)
            continue;
        const double dx = point.x < rect.x ? rect.x - point.x : (point.x > rect.right() ? point.x - rect.right() : 0);
        const double dy = point.y < rect.y ? rect.y - point.y : (point.y > rect.bottom() ? point.y - rect.bottom() : 0);
        const double distance = dx * dx + dy * dy;
        if (distance < best) {
            best = distance;
            over = findTile(slot.id);
            before = point.x < rect.x + rect.width / 2;
        }
    }
    // A small slack so the edge counts as on the tile; the gap between two
    // tiles does not, which keeps the target still while the pointer crosses it.
    if (!over || best > 4.0)
        return;
    std::vector<std::string> rest;
    rest.reserve(m_drag.order.size());
    for (const std::string &tid : m_drag.order) {
        if (tid != m_drag.id)
            rest.push_back(tid);
    }
    const auto it = std::find(rest.begin(), rest.end(), over->id);
    if (it == rest.end())
        return;
    const size_t position = size_t(it - rest.begin()) + (before ? 0 : 1);
    std::vector<std::string> next = rest;
    next.insert(next.begin() + std::min(position, next.size()), m_drag.id);
    if (next == m_drag.order)
        return;
    m_drag.order = std::move(next);
    const double heightBefore = layoutHeight();
    startShiftAnimation();
    requestLayout();
    requestPaint();
    if (layoutHeight() != heightBefore && onHeightChanged)
        onHeightChanged();
}

void ControlCenterView::endTileDrag(const std::string &id, bool commit)
{
    if (!m_drag.active || m_drag.id != id)
        return;
    const double before = layoutHeight();
    // Let go outside the panel: nothing changes.
    const bool dropped = commit && localRect().adjusted(-24, -24, 24, 24).contains(m_drag.pointer);
    if (dropped) {
        // Put the tiles in the order the grid showed while the tile was held.
        std::vector<Tile> ordered;
        ordered.reserve(m_tiles.size());
        for (const std::string &tid : m_drag.order) {
            const auto it = std::find_if(m_tiles.begin(), m_tiles.end(),
                                         [&tid](const Tile &tile) { return tile.id == tid; });
            if (it == m_tiles.end())
                continue;
            ordered.push_back(std::move(*it));
            m_tiles.erase(it);
        }
        for (Tile &tile : m_tiles)
            ordered.push_back(std::move(tile));
        m_tiles = std::move(ordered);
        m_customLayout = true;
        saveLayout();
    }
    stopShiftAnimation();
    m_drag = TileDrag {};
    requestPaint();
    requestLayout();
    if (layoutHeight() != before && onHeightChanged)
        onHeightChanged();
}

bool ControlCenterView::cancelTileDrag()
{
    if (!m_drag.active)
        return false;
    const std::string held = m_drag.id;
    endTileDrag(held, false);
    return true;
}

static double windowScale(const ui::View *view)
{
    const ui::Window *window = view->window();
    return window && window->scale() > 0 ? window->scale() : 1;
}

static double lerp(double from, double to, double t)
{
    return from + (to - from) * t;
}

static double ramp(double from, double to, double t)
{
    return std::clamp((t - from) / (to - from), 0.0, 1.0);
}

ControlCenterPager::ControlCenterPager(std::unique_ptr<ControlCenterView> main)
{
    m_main = main.get();
    addChild(std::move(main));
    m_main->onHeightChanged = [this] { sizeChanged(); };
    panel::setControlCenterRoot(this, true);
    if (shellStyle().controlCenter.details == DetailsStyle::FromModule) {
        m_sheet = addChild<ui::View>();
        m_sheet->setClipsChildren(true);
        m_sheet->setVisible(false);
    }
}

ControlCenterPager::~ControlCenterPager()
{
    panel::setControlCenterRoot(this, false);
}

bool ControlCenterPager::isSliding() const
{
    return m_tween && m_tween->isRunning();
}

void ControlCenterPager::showDetail(std::unique_ptr<StatusPanelView> page)
{
    ui::View *holder = m_sheet ? m_sheet : this;
    if (m_detail)
        holder->takeChild(m_detail);
    m_detail = page.get();
    holder->addChild(std::move(page));
    m_source = m_main->takeDetailSource();
    if (m_sheet)
        m_sheet->setVisible(true);
    m_detail->onShownBottomChanged = [this] {
        requestLayout();
        sizeChanged();
    };
    m_detail->setGeometry({0, 0, windowWidth(), m_detail->contentHeight()});
    m_detail->setShown(false);
    m_detail->setShown(true);
    slideTo(1);
}

void ControlCenterPager::showMain()
{
    if (m_detail)
        slideTo(0);
}

void ControlCenterPager::slideTo(double target)
{
    m_target = target;
    if (!window() || m_progress == target) {
        if (m_tween)
            m_tween->stop();
        setProgress(target);
        settle();
        return;
    }
    if (!m_tween) {
        m_tween = std::make_unique<ui::Animation>(window());
        m_tween->setDuration(status_panel::kHeightDuration);
        m_tween->setEasing(ui::Animation::Easing::Linear);
        m_tween->onUpdate = [this](double t) { setProgress(m_from + (m_target - m_from) * panel::glide(t)); };
        m_tween->onFinished = [this] { settle(); };
    }
    m_tween->stop();
    m_from = m_progress;
    m_main->setVisible(true);
    m_main->setLayered(true);
    m_detail->setLayered(true);
    if (!m_sheet) {
        setClipsChildren(true);
        setChildClipRadius(componentRadius(ShellComponent::ControlCenter, panel::kPanelRadius));
    }
    m_tween->start();
}

void ControlCenterPager::setProgress(double progress)
{
    if (progress == m_progress)
        return;
    m_progress = progress;
    requestLayout();
    sizeChanged();
}

void ControlCenterPager::settle()
{
    if (m_target == 0 && m_detail) {
        (m_sheet ? m_sheet : this)->takeChild(m_detail);
        m_detail = nullptr;
        m_source = nullptr;
        if (m_sheet)
            m_sheet->setVisible(false);
    }
    m_main->setVisible(m_target == 0);
    m_main->setLayered(false);
    if (m_detail)
        m_detail->setLayered(false);
    setClipsChildren(false);
    requestLayout();
    sizeChanged();
}

void ControlCenterPager::sizeChanged()
{
    if (onSizeChanged)
        onSizeChanged();
}

double ControlCenterPager::windowHeight(double scale) const
{
    const double main = m_main->windowHeight(scale);
    if (!m_detail)
        return main;
    const double detail = detailHeight();
    if (m_progress <= 0)
        return main;
    if (m_progress >= 1)
        return detail;
    if (holdsMorphRoom())
        return std::max(main, detail);
    return std::round(main + (detail - main) * m_progress);
}

double ControlCenterPager::detailHeight() const
{
    return m_detail ? std::max(1.0, std::round(m_detail->shownBottom())) : 0;
}

bool ControlCenterPager::holdsMorphRoom() const
{
    return m_sheet && m_detail && m_progress > 0 && m_progress < 1;
}

ui::RectF ControlCenterPager::sourceRect() const
{
    if (m_source && m_source->isVisible())
        return m_source->geometry();
    return {0, 0, windowWidth(), detailHeight()};
}

ui::RectF ControlCenterPager::morphPanelRect() const
{
    const double main = m_main->windowHeight(windowScale(this));
    return {0, 0, windowWidth(), lerp(main, detailHeight(), m_progress)};
}

base::RectF ControlCenterPager::glassRoom() const
{
    return holdsMorphRoom() ? windowRect(this) : base::RectF();
}

double ControlCenterPager::sourceRadius() const
{
    const double page = componentRadius(ShellComponent::ControlCenter, panel::kPanelRadius);
    return m_source && m_source->isVisible() ? m_main->radiusOf(m_source) : page;
}

ui::RectF ControlCenterPager::sheetRect() const
{
    const ui::RectF from = sourceRect();
    const double t = m_progress;
    return {lerp(from.x, 0, t), lerp(from.y, 0, t), lerp(from.width, windowWidth(), t),
            lerp(from.height, detailHeight(), t)};
}

double ControlCenterPager::sheetRadius() const
{
    const ui::RectF sheet = sheetRect();
    const double page = componentRadius(ShellComponent::ControlCenter, panel::kPanelRadius);
    return std::min(lerp(sourceRadius(), page, m_progress), std::min(sheet.width, sheet.height) / 2);
}

// The page grows out of its module, its contents fading in as the other
// modules fade out where they are.
void ControlCenterPager::layoutGrowing()
{
    const double scale = windowScale(this);
    const auto snapped = [scale](double x) { return std::round(x * scale) / scale; };
    m_main->setOpacity(m_detail ? 1 - ramp(0, kFadeOut, m_progress) : 1);
    m_main->setTransform({});
    if (!m_detail)
        return;
    const ui::RectF sheet = sheetRect();
    m_sheet->setGeometry({snapped(sheet.x), snapped(sheet.y), snapped(sheet.width), snapped(sheet.height)});
    m_sheet->setChildClipRadius(sheetRadius());
    m_detail->setGeometry({0, 0, windowWidth(), std::max(1.0, std::ceil(m_detail->shownBottom()))});
    m_detail->setOpacity(ramp(kContentFrom, kContentTo, m_progress));
    m_detail->setTransform({});
}

void ControlCenterPager::layout()
{
    const double scale = windowScale(this);
    const auto snapped = [scale](double x) { return std::round(x * scale) / scale; };
    m_main->setGeometry({0, 0, m_main->width(), m_main->windowHeight(scale)});
    if (m_sheet) {
        layoutGrowing();
        return;
    }
    m_main->setOpacity(1 - m_progress);
    m_main->setTransform({{snapped(-kSlide * m_progress), 0}, 1});
    if (m_detail) {
        m_detail->setGeometry({0, 0, windowWidth(), std::max(1.0, std::ceil(m_detail->shownBottom()))});
        m_detail->setOpacity(m_progress);
        m_detail->setTransform({{snapped(kSlide * (1 - m_progress)), 0}, 1});
    }
}

void ControlCenterPager::childrenLaidOut()
{
    if (onGlassChanged)
        onGlassChanged();
}

// The glass a growing page wears on its way from its module's to the
// panel's.
static render::GlassParams between(const render::GlassParams &module, const render::GlassParams &page, double t)
{
    render::GlassParams glass = page;
    const auto mix = [t](float from, float to) { return float(lerp(from, to, t)); };
    glass.bevel = mix(module.bevel, page.bevel);
    glass.depth = mix(module.depth, page.depth);
    glass.profile = mix(module.profile, page.profile);
    glass.displacement = mix(module.displacement, page.displacement);
    glass.chroma = mix(module.chroma, page.chroma);
    glass.saturation = mix(module.saturation, page.saturation);
    glass.rim = mix(module.rim, page.rim);
    glass.tintRed = mix(module.tintRed, page.tintRed);
    glass.tintGreen = mix(module.tintGreen, page.tintGreen);
    glass.tintBlue = mix(module.tintBlue, page.tintBlue);
    glass.tintAlpha = mix(module.tintAlpha, page.tintAlpha);
    return glass;
}

void ControlCenterPager::appendGrowingGlass(std::vector<render::BackdropItem> &items,
                                            const GlassPresence &presence) const
{
    const bool grows = m_detail && m_source && m_source->isVisible();
    if (m_main->isVisible() && m_progress < 1) {
        m_main->appendGlass(items, float(m_detail ? 1 - ramp(0, kFadeOut, m_progress) : 1), presence,
                            grows ? m_source : nullptr);
    }
    if (!m_detail)
        return;
    const double scale = windowScale(this);
    const auto snapped = [scale](double x) { return std::round(x * scale) / scale; };
    const ui::RectF sheet = sheetRect();
    const ui::PointF start = mapToWindow({sheet.x, sheet.y});
    const ui::PointF end = mapToWindow({sheet.x + sheet.width, sheet.y + sheet.height});
    render::BackdropItem page;
    page.rect = base::RectF(snapped(start.x), snapped(start.y), snapped(end.x - start.x), snapped(end.y - start.y));
    page.radius = sheetRadius();
    page.opacity = float(grows ? 1.0 : m_progress);
    const std::optional<PresenceStyle> &style = shellStyle().controlCenter.presence;
    items.push_back(presentItem(page, between(grows ? m_main->glassOf(m_source) : panel::moduleGlass(),
                                              panel::controlCenterGlass(), m_progress),
                                style.value_or(PresenceStyle {}), presence));
}

// The one panel as a piece of glass in the morph's room, which the window's
// own glass would fill.
void ControlCenterPager::appendPanelGlass(std::vector<render::BackdropItem> &items,
                                          const GlassPresence &presence) const
{
    const double scale = windowScale(this);
    const auto snapped = [scale](double x) { return std::round(x * scale) / scale; };
    const ui::RectF rect = morphPanelRect();
    const ui::PointF start = mapToWindow({rect.x, rect.y});
    const ui::PointF end = mapToWindow({rect.x + rect.width, rect.y + rect.height});
    render::BackdropItem panel;
    panel.rect = base::RectF(snapped(start.x), snapped(start.y), snapped(end.x - start.x), snapped(end.y - start.y));
    panel.radius = componentRadius(ShellComponent::ControlCenter, panel::kPanelRadius);
    const std::optional<PresenceStyle> &style = shellStyle().controlCenter.presence;
    items.push_back(presentItem(panel, panel::controlCenterGlass(), style.value_or(PresenceStyle {}), presence));
}

std::vector<render::BackdropItem> ControlCenterPager::glass(const GlassPresence &presence) const
{
    std::vector<render::BackdropItem> items;
    if (!m_main->isSeparate()) {
        if (holdsMorphRoom())
            appendPanelGlass(items, presence);
        return items;
    }
    if (m_sheet) {
        appendGrowingGlass(items, presence);
        return items;
    }
    // A page slides in over the modules, which slide out behind the frame's
    // edge.
    const base::RectF frame = windowRect(this);
    if (m_main->isVisible() && m_progress < 1) {
        const size_t first = items.size();
        m_main->appendGlass(items, float(1 - m_progress), presence);
        if (m_detail) {
            for (size_t i = first; i < items.size(); ++i)
                items[i].clip = frame;
        }
    }
    if (m_detail && !frame.isEmpty()) {
        render::BackdropItem page;
        page.rect = frame;
        page.radius = componentRadius(ShellComponent::ControlCenter, panel::kPanelRadius);
        page.opacity = float(m_progress);
        const std::optional<PresenceStyle> &style = shellStyle().controlCenter.presence;
        items.push_back(presentItem(page, panel::controlCenterGlass(), style.value_or(PresenceStyle {}), presence));
    }
    return items;
}

std::string volumeIconName(bool hasSink, double volume)
{
    const double level = hasSink ? volume * 100.0 : -1;
    if (level <= 0)
        return "audio-volume-muted-symbolic";
    if (level <= 25)
        return "audio-volume-low-symbolic";
    if (level <= 75)
        return "audio-volume-medium-symbolic";
    return "audio-volume-high-symbolic";
}

} // namespace cutefish::shell
