// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "decoration/caption_overlay.h"

#include <algorithm>
#include <format>
#include <string>
#include <utility>

#include "compositor/compositor.h"
#include "decoration/decoration_theme.h"
#include "render/rounded_shape.h"
#include "scene/node.h"
#include "ui/window_controls.h"
#include "wm/window.h"
#include "wm/window_manager.h"
#include "wm/window_state.h"

namespace cutefish::decoration {

namespace {

// Aeri's own buttons, in its top-right notch: a 30 by 24 slot each, 2 apart,
// 3 from the window's top and right edges, inside a 32 point notch. The
// shell's plates are centred on the slots, so each covers the glyph the app
// drew there and its clicks replace the app's.
constexpr int kSlotWidth = 30;
constexpr int kSlotGap = 2;
constexpr int kSlotHeight = 24;
constexpr int kEdgeInset = 3;
constexpr int kNotchHeight = 32;
// The app resizes itself from the outer 5 points; its buttons leave those
// strips, and the rounded corner, to the app and the window manager.
constexpr int kResizeEdge = 5;
// Aeri's full window is at least 480 tall and its mini player under 135.
// Between the two (the window is still small while it grows back from the
// mini player) the plates stay off.
constexpr int kMinimumFrameHeight = 200;

std::string iconName(CaptionButtonType type, bool restore)
{
    switch (type) {
    case CaptionButtonType::Minimize:
        return "minimize";
    case CaptionButtonType::Maximize:
        return restore ? "restore" : "maximize";
    case CaptionButtonType::Close:
        return "close";
    }
    return "";
}

base::Point innerCenter(const base::Rect& rect)
{
    return {(2 * rect.x() + rect.width() - 1) / 2, (2 * rect.y() + rect.height() - 1) / 2};
}

} // namespace

class CaptionOverlayNode : public scene::Node
{
public:
    CaptionOverlayNode(const CaptionOverlay* overlay, Theme* theme)
        : scene::Node("caption-overlay")
        , m_overlay(overlay)
        , m_theme(theme)
    {
    }

    Content content() const override { return Content::Translucent; }

protected:
    void paint(render::Renderer& renderer, const base::Rect& geometry) const override
    {
        if (!m_overlay || !m_overlay->window() || geometry.isEmpty()
            || !renderer.drawsInto(geometry))
            return;

        const double scale = renderer.rasterScale();
        const bool dark = m_theme->darkMode();
        // The plate's glass lets what lies under it show through, and the
        // app's own glyph is there. An opaque foot the colour of the app's
        // notch (dark: black 42% over its background; light: white 55% over
        // it) keeps that glyph out of sight.
        const render::Color foot = dark ? render::Color {0.027f, 0.023f, 0.032f, 1.0f}
                                        : render::Color {0.984f, 0.980f, 0.988f, 1.0f};
        for (const CaptionButton& button : m_overlay->buttons()) {
            const base::Rect target = button.geometry().translated(geometry.origin());
            if (!geometry.contains(innerCenter(target)))
                continue;

            renderer.pushRoundedClip(
                    render::RoundedShape {base::RectF(target), target.height() / 2.0, {1.0, 1.0}});
            renderer.fillRect(target, foot);
            renderer.popRoundedClip();

            ui::window_controls::State state;
            state.artwork = iconName(button.type(), m_overlay->isRestoreButton());
            state.dark = dark;
            state.active = m_overlay->isActive();
            state.colored = m_theme->coloredWindowControls();
            state.hovered = button.isHovered();
            state.pressed = button.isPressed();
            const std::string key = std::format("control:{}:{}:{}{}{}{}{}", scale, state.artwork,
                                                int(state.dark), int(state.active),
                                                int(state.hovered), int(state.pressed),
                                                int(state.colored));
            render::Texture* texture = m_theme->texture(renderer, key, [&] {
                return ui::window_controls::render(state, scale,
                                                   ui::Bitmap::Format::Rgba8888Premultiplied);
            });
            if (!texture)
                continue;
            const int margin = int(ui::window_controls::kShadowMargin);
            // Mapped, so the texels land on whole physical pixels.
            renderer.drawTextureMapped(texture, target.adjusted(-margin, -margin, margin, margin),
                                       1.0f, base::AffineTransform());
        }
    }

private:
    const CaptionOverlay* m_overlay = nullptr;
    Theme* m_theme = nullptr;
};

CaptionOverlay::CaptionOverlay(wm::Window* window, Theme* theme)
    : m_window(window)
    , m_theme(theme)
{
    // Left to right, as the app had them: minimize, maximize, close.
    m_buttons.emplace_back(CaptionButtonType::Minimize);
    m_buttons.emplace_back(CaptionButtonType::Maximize);
    m_buttons.emplace_back(CaptionButtonType::Close);

    if (scene::Node* windowNode = m_window->visualNode()) {
        auto node = std::make_unique<CaptionOverlayNode>(this, m_theme);
        m_node = static_cast<CaptionOverlayNode*>(windowNode->addChild(std::move(node)));
        // After the client's surface tree: over the buttons the app drew.
    }

    m_window->addObserver(this);
    m_theme->addObserver(this);
    refresh();
}

CaptionOverlay::~CaptionOverlay()
{
    m_theme->removeObserver(this);
    if (m_window)
        m_window->removeObserver(this);
    if (m_node) {
        scene::Node* node = m_node;
        m_node = nullptr;
        if (node->parent())
            node->parent()->removeChild(node);
    }
    scheduleRepaint();
}

bool CaptionOverlay::isActive() const
{
    return m_window && m_window->isActive();
}

bool CaptionOverlay::isRestoreButton() const
{
    // Snapped counts too: the button takes the window out of a state the
    // pointer did not put it in.
    return m_window
            && (m_window->state()->isMaximized()
                || (m_window->state()->isSnapped() && !m_window->isRestoringFromDrag()));
}

wm::Insets CaptionOverlay::extents() const
{
    return wm::Insets {0, 0, 0, 0};
}

base::Point CaptionOverlay::origin() const
{
    if (!m_window)
        return base::Point();
    return m_window->bounds().topLeft() + m_window->presentedBounds().topLeft();
}

base::Point CaptionOverlay::toFrame(const base::PointF& location) const
{
    if (!m_window)
        return base::Point();
    return location.toPoint() - m_window->bounds().topLeft()
            - m_window->presentedBounds().topLeft();
}

base::Rect CaptionOverlay::frameRect() const
{
    return m_window ? base::Rect(m_window->presentedBounds().size()) : base::Rect();
}

base::Rect CaptionOverlay::inputBounds() const
{
    if (!m_window || !m_window->isVisible() || m_window->state()->isFullscreen()
        || m_hitRects.empty())
        return base::Rect();
    base::Rect bounds;
    for (const base::Rect& rect : m_hitRects)
        bounds = bounds.united(rect);
    return bounds.isEmpty() ? bounds : bounds.translated(origin());
}

std::vector<base::Rect> CaptionOverlay::captionButtonBounds() const
{
    std::vector<base::Rect> bounds;
    if (!m_window || m_window->state()->isFullscreen() || !m_fitted)
        return bounds;
    const base::Point at = origin();
    for (const CaptionButton& button : m_buttons)
        bounds.push_back(button.geometry().translated(at));
    return bounds;
}

bool CaptionOverlay::layout()
{
    const base::Rect frame = frameRect();
    const int count = int(m_buttons.size());
    const int slotsWidth = kEdgeInset + count * kSlotWidth + (count - 1) * kSlotGap;
    const bool fitted = frame.width() >= slotsWidth && frame.height() >= kMinimumFrameHeight;
    bool changed = fitted != m_fitted;
    m_fitted = fitted;
    if (!fitted) {
        if (!m_hitRects.empty()) {
            m_hitRects.clear();
            changed = true;
        }
        return changed;
    }

    m_hitRects.resize(m_buttons.size());
    const int button = std::max(1, m_theme->metrics().buttonSize);
    const int centerY = kEdgeInset + kSlotHeight / 2;
    for (size_t i = 0; i < m_buttons.size(); ++i) {
        const int fromRight = int(m_buttons.size() - 1 - i);
        const int slotLeft =
                frame.right() - kEdgeInset - kSlotWidth - fromRight * (kSlotWidth + kSlotGap);
        const int centerX = slotLeft + kSlotWidth / 2;
        const base::Rect plate(centerX - button / 2, centerY - button / 2, button, button);
        if (m_buttons[i].geometry() != plate) {
            m_buttons[i].setGeometry(plate);
            changed = true;
        }
        // The app's own hit area runs from the window's top to the notch's
        // bottom over the whole slot; its resize strips stay the app's. A
        // maximized window has no resize strips of its own.
        const bool maximized = m_window && m_window->state()->isMaximized();
        const int left = slotLeft;
        const int right = std::min(slotLeft + kSlotWidth,
                                   maximized ? frame.right() : frame.right() - kResizeEdge);
        const base::Rect hit(left, maximized ? 0 : kResizeEdge, std::max(0, right - left),
                             kNotchHeight - (maximized ? 0 : kResizeEdge));
        if (m_hitRects[i] != hit) {
            m_hitRects[i] = hit;
            changed = true;
        }
    }
    return changed;
}

bool CaptionOverlay::updateNode()
{
    if (!m_node || !m_window)
        return false;
    const base::Rect geometry = m_window->presentedBounds();
    const bool visible = m_fitted && !m_window->state()->isFullscreen();
    bool changed = false;
    if (m_node->geometry() != geometry) {
        m_node->setGeometry(geometry);
        changed = true;
    }
    if (m_node->isVisible() != visible) {
        m_node->setVisible(visible);
        changed = true;
    }
    return changed;
}

void CaptionOverlay::refresh()
{
    const bool relaid = layout();
    const bool moved = updateNode();
    if (relaid || moved)
        scheduleRepaint();
}

void CaptionOverlay::scheduleRepaint()
{
    if (m_node)
        m_node->notifyChanged();
    if (m_window && m_window->manager() && m_window->manager()->compositor())
        m_window->manager()->compositor()->scheduleRepaint(true);
}

int CaptionOverlay::buttonIndexAt(const base::Point& framePoint) const
{
    for (size_t index = 0; index < m_hitRects.size(); ++index) {
        if (m_hitRects[index].contains(framePoint))
            return int(index);
    }
    return -1;
}

wm::FrameArea CaptionOverlay::areaAt(const base::PointF& at) const
{
    if (!m_window || !m_window->isVisible() || m_window->state()->isFullscreen()
        || m_hitRects.empty() || !inputBounds().contains(at.toPoint()))
        return wm::FrameArea::None;
    return buttonIndexAt(toFrame(at)) >= 0 ? wm::FrameArea::CaptionButton : wm::FrameArea::None;
}

input::CursorShape CaptionOverlay::cursorShapeAt(const base::PointF&) const
{
    return input::CursorShape::Default;
}

bool CaptionOverlay::setHoveredButton(int index)
{
    if (index == m_hoveredButton)
        return false;
    if (m_hoveredButton >= 0)
        m_buttons[m_hoveredButton].setHovered(false);
    m_hoveredButton = index;
    if (m_hoveredButton >= 0)
        m_buttons[m_hoveredButton].setHovered(true);
    scheduleRepaint();
    return true;
}

bool CaptionOverlay::onPointerMotion(input::Timestamp, const base::PointF& at)
{
    if (!m_window)
        return false;

    const base::Point framePoint = toFrame(at);
    if (m_pressedButton >= 0 && m_pressTouch)
        return true;
    if (m_pressedButton >= 0) {
        const bool inside = buttonIndexAt(framePoint) == m_pressedButton;
        if (m_buttons[m_pressedButton].setHovered(inside))
            scheduleRepaint();
        return true;
    }

    setHoveredButton(buttonIndexAt(framePoint));
    return true;
}

bool CaptionOverlay::onPointerButton(input::Timestamp timestamp, const base::PointF& at,
                                     bool pressed)
{
    if (!m_window)
        return false;

    if (pressed)
        return press(timestamp, at, std::nullopt);
    // A button a touch point holds is released by that point.
    if (m_pressedButton < 0 || m_pressTouch)
        return false;
    releaseButton(toFrame(at));
    return true;
}

bool CaptionOverlay::onTouchDown(input::Timestamp timestamp, int32_t id,
                                 const base::PointF& at)
{
    if (!m_window)
        return false;
    return press(timestamp, at, id);
}

bool CaptionOverlay::onTouchMotion(input::Timestamp, int32_t id, const base::PointF& at)
{
    if (!m_window || m_pressedButton < 0 || m_pressTouch != id)
        return false;
    m_pressTouchPoint = toFrame(at);
    const bool inside = buttonIndexAt(m_pressTouchPoint) == m_pressedButton;
    if (m_buttons[m_pressedButton].setHovered(inside))
        scheduleRepaint();
    return true;
}

bool CaptionOverlay::onTouchUp(input::Timestamp, int32_t id)
{
    if (!m_window || m_pressedButton < 0 || m_pressTouch != id)
        return false;
    m_pressTouch.reset();
    setHoveredButton(-1);
    releaseButton(m_pressTouchPoint);
    return true;
}

void CaptionOverlay::onTouchCancel()
{
    if (m_pressTouch)
        cancelPress();
}

void CaptionOverlay::cancelPress()
{
    if (m_pressedButton < 0)
        return;
    m_pressTouch.reset();
    m_buttons[m_pressedButton].setPressed(false);
    m_pressedButton = -1;
    setHoveredButton(-1);
    scheduleRepaint();
}

bool CaptionOverlay::press(input::Timestamp, const base::PointF& location,
                           std::optional<int32_t> touchId)
{
    // One press at a time holds a button, whichever device made it.
    if (m_pressedButton >= 0)
        return true;

    const base::Point framePoint = toFrame(location);
    const int index = buttonIndexAt(framePoint);
    if (index < 0)
        return false;
    m_pressedButton = index;
    m_pressTouch = touchId;
    m_pressTouchPoint = framePoint;
    m_buttons[index].setPressed(true);
    setHoveredButton(index);
    scheduleRepaint();
    return true;
}

void CaptionOverlay::releaseButton(const base::Point& framePoint)
{
    const int index = m_pressedButton;
    m_pressedButton = -1;
    m_buttons[index].setPressed(false);
    scheduleRepaint();
    if (buttonIndexAt(framePoint) == index)
        runButtonAction(m_buttons[index].type());
}

void CaptionOverlay::onPointerLeave()
{
    setHoveredButton(-1);
}

void CaptionOverlay::runButtonAction(CaptionButtonType type)
{
    switch (type) {
    case CaptionButtonType::Close:
        m_window->requestClose();
        break;
    case CaptionButtonType::Minimize:
        m_window->minimize();
        break;
    case CaptionButtonType::Maximize:
        toggleMaximize();
        break;
    }
}

void CaptionOverlay::toggleMaximize()
{
    if (m_window->state()->isMaximized())
        m_window->restore();
    else
        m_window->maximize();
}

void CaptionOverlay::onWindowBoundsChanged(wm::Window* window, const base::Rect&)
{
    if (window != m_window)
        return;
    refresh();
}

void CaptionOverlay::onWindowStateTypeChanged(wm::Window* window, wm::WindowStateType)
{
    if (window != m_window)
        return;
    refresh();
}

void CaptionOverlay::onWindowActivationChanged(wm::Window* window, bool)
{
    if (window != m_window)
        return;
    scheduleRepaint();
}

void CaptionOverlay::onWindowDestroying(wm::Window* window)
{
    if (window != m_window)
        return;
    // The window is going; drop out of it before it walks its observers again.
    m_window->removeObserver(this);
    m_window = nullptr;
    if (m_node) {
        scene::Node* node = m_node;
        m_node = nullptr;
        if (node->parent())
            node->parent()->removeChild(node);
    }
}

void CaptionOverlay::onThemeChanged()
{
    refresh();
}

} // namespace cutefish::decoration
