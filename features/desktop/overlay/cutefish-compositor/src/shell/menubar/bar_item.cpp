// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/menubar/bar_item.h"

#include <algorithm>
#include <chrono>
#include <cmath>

#include "core/main_loop.h"
#include "ui/icon.h"
#include "ui/painter.h"
#include "ui/theme.h"
#include "ui/window.h"

namespace cutefish::shell {

// The glass drop around a held item: the same padding the bar window's liquid
// glass outline uses (MenuBarWindow::updatePlateBlur).
static constexpr double kDragGlassPadX = 8.0;
static constexpr double kDragGlassPadY = 4.0;

ui::Color BarContext::textColor() const
{
    return lightContents() ? ui::Color::rgb(0xFFFFFF) : ui::Color {0, 0, 0, 217};
}

ui::Color BarContext::menuTextColor() const
{
    return lightContents() ? ui::Color::rgb(0xFFFFFF) : ui::Color::rgb(0x000000);
}

static double anchorCentre(double length)
{
    const int whole = int(length);
    if (whole % 2)
        return (length + 1) / 2;
    return length / 2;
}

BarItem::BarItem(BarContext *bar)
    : m_bar(bar)
{
}

void BarItem::setInsets(double left, double right)
{
    m_leftInset = left;
    m_rightInset = right;
    requestLayout();
    requestPaint();
}

void BarItem::setGlyphWidth(double width)
{
    m_glyphWidth = width;
    requestPaint();
}

void BarItem::setChecked(bool checked)
{
    if (checked == m_checked)
        return;
    m_checked = checked;
    requestPaint();
}

void BarItem::setContextMenuPressed(bool pressed)
{
    if (pressed == m_contextMenuPressed)
        return;
    m_contextMenuPressed = pressed;
    requestPaint();
}

ui::RectF BarItem::centred(const ui::SizeF &size) const
{
    const ui::RectF bounds = localRect();
    return {anchorCentre(bounds.width) - anchorCentre(size.width) + centerOffset(),
            anchorCentre(bounds.height) - anchorCentre(size.height), size.width, size.height};
}

double BarItem::plateWidth(double scale) const
{
    double pixels = std::round((geometry().width - m_leftInset - m_rightInset) * scale);
    if (m_glyphWidth > 0 && std::fmod(pixels - std::round(m_glyphWidth * scale), 2.0) != 0)
        pixels -= 1;
    return pixels / scale;
}

bool BarItem::isPlateShown() const
{
    // A held (dragging) item carries no plate: with glass on, the bar window
    // draws its glass instead, bending around the item
    // (MenuBarWindow::updatePlateBlur). With glass off the stock Cutefish
    // plate shows for a checked or open item.
    return !m_dragging && (m_checked || m_contextMenuPressed);
}

ui::RectF BarItem::plateRect() const
{
    if (!isPlateShown())
        return {};
    const ui::Window *w = window();
    const double scale = w ? w->scale() : 1;
    const double width = plateWidth(scale);
    return {m_leftInset + (geometry().width - m_leftInset - m_rightInset - width) / 2, 4, width,
            geometry().height - 8};
}

ui::Color BarItem::plateColor() const
{
    // The field under an open right-click menu is only a faint tint: as
    // see-through as the Control Center icon's field looks, whatever part of
    // the wallpaper sits behind the bar. Over a bright bar the old smoked glass
    // read as a solid grey field; a pinned element's menu field must not.
    if (m_contextMenuPressed && !m_checked)
        return m_bar->lightContents() ? ui::Color {8, 14, 24, 30} : ui::Color {0, 0, 0, 20};
    // A checked or open item sits on a smoked-glass plate when the bar is white.
    return m_bar->lightContents() ? ui::Color {8, 14, 24, 88} : ui::Color {0, 0, 0, 26};
}

void BarItem::paint(ui::Painter &painter)
{
    m_bar->platePainted();
    if (m_dragging) {
        if (!m_bar->glassBackground())
            return;
        // Held: the compositor's glass lens follows the item; the item only adds
        // the rim light of its own glass drop, so it floats like liquid glass
        // instead of sitting in a dark plate.
        const double scale = std::max(transform().scale, 0.01);
        const ui::RectF bounds = localRect();
        const double halfHeight = bounds.height / 2.0 + kDragGlassPadY / scale;
        const double halfWidth = std::max(bounds.width / 2.0 + kDragGlassPadX / scale, halfHeight);
        const ui::RectF drop {bounds.x + bounds.width / 2.0 - halfWidth, bounds.y + bounds.height / 2.0 - halfHeight,
                              halfWidth * 2.0, halfHeight * 2.0};
        const double radius = std::min(halfWidth, halfHeight);
        const bool light = m_bar->lightContents();
        ui::Path outline;
        outline.addRoundedRect(drop, radius, radius);
        // Gloss: white light pooling in the upper part of the drop.
        painter.fillPath(outline, ui::LinearGradient::vertical(
                                         drop, ui::Color {255, 255, 255, uint8_t(light ? 44 : 30)},
                                         ui::Color {255, 255, 255, 0}));
        // Rim light: a bright line along the upper edge, a faint one below.
        painter.save();
        painter.clip({drop.x, drop.y, drop.width, drop.height * 0.55});
        painter.strokePath(outline, ui::Color {255, 255, 255, uint8_t(light ? 190 : 155)}, 1.4 / scale);
        painter.restore();
        painter.strokePath(outline, ui::Color {255, 255, 255, uint8_t(light ? 70 : 55)}, 1.0 / scale);
        return;
    }
    const double radius = ui::Theme::current().smallRadius;
    const ui::RectF plate = plateRect();
    if (plate.width <= 0 || plate.height <= 0)
        return;
    painter.drawRoundedRect(plate, {radius, 0, ui::Corners::Circular}, plateColor());
}

void BarItem::pointerEnter()
{
    if (onEntered)
        onEntered();
    if (onHoverChanged)
        onHoverChanged(true);
}

void BarItem::pointerLeave()
{
    if (onHoverChanged)
        onHoverChanged(false);
}

void BarItem::setMagnify(double factor)
{
    factor = std::clamp(factor, 1.0, 2.0);
    if (std::abs(factor - m_magnify) < 0.001)
        return;
    m_magnify = factor;
    ui::Transform transform;
    transform.scale = factor;
    setTransform(transform);
}

static constexpr std::chrono::milliseconds kHoldDelay {400};
static constexpr double kDragSlop = 8.0;

void BarItem::startHold()
{
    if (!m_draggable)
        return;
    if (!m_holdTimer) {
        m_holdTimer = std::make_unique<base::Timer>(core::mainLoop());
        m_holdTimer->setSingleShot(true);
        m_holdTimer->onTimeout = [this] { beginDrag(); };
    }
    m_holdTimer->start(kHoldDelay);
}

void BarItem::stopHold()
{
    if (m_holdTimer && m_holdTimer->isActive())
        m_holdTimer->stop();
}

void BarItem::beginDrag()
{
    if (!m_pressed || m_pressedButton != ui::MouseButton::Left || !m_draggable || m_dragging)
        return;
    m_dragging = true;
    requestPaint();
    if (onDragStart)
        onDragStart();
}

void BarItem::pointerPress(const ui::PointerEvent &event)
{
    m_pressed = true;
    m_pressedButton = event.button;
    m_pressPosition = event.position;
    m_lastPointer = event.position;
    m_doubleClicked = false;
    if (event.clickCount == 2 && onDoubleClicked) {
        m_doubleClicked = true;
        onDoubleClicked(event);
        return;
    }
    if (onPressed)
        onPressed(event);
    if (m_draggable && event.button == ui::MouseButton::Left && event.clickCount == 1)
        startHold();
}

void BarItem::pointerMove(const ui::PointerEvent &event)
{
    if (m_dragging) {
        m_lastPointer = event.position;
        if (onDragMove)
            onDragMove(event.position);
        return;
    }
    if (m_pressed && m_draggable && m_holdTimer && m_holdTimer->isActive()) {
        const double dx = event.position.x - m_pressPosition.x;
        const double dy = event.position.y - m_pressPosition.y;
        if (dx * dx + dy * dy > kDragSlop * kDragSlop)
            stopHold();
    }
    if (onPositionChanged)
        onPositionChanged(event);
}

void BarItem::cancelPress()
{
    stopHold();
    m_pressed = false;
    m_doubleClicked = false;
    if (m_dragging) {
        m_dragging = false;
        requestPaint();
        if (onDragEnd)
            onDragEnd(m_lastPointer);
    }
}

void BarItem::pointerRelease(const ui::PointerEvent &event)
{
    if (m_dragging) {
        m_dragging = false;
        m_pressed = false;
        m_doubleClicked = false;
        stopHold();
        requestPaint();
        if (onDragEnd)
            onDragEnd(event.position);
        return;
    }
    stopHold();
    const bool click = m_pressed && localRect().contains(event.position) && !m_doubleClicked;
    m_pressed = false;
    m_doubleClicked = false;
    if (click && onClicked) {
        ui::PointerEvent clicked = event;
        clicked.button = m_pressedButton;
        onClicked(clicked);
    }
}

static ui::RectF shadowBox(const ui::RectF &content)
{
    return {anchorCentre(content.width) - anchorCentre(content.width + 16),
            anchorCentre(content.height) - anchorCentre(content.height + 16) + 1, content.width + 16,
            content.height + 16};
}

class ShadowContent final : public ui::View
{
protected:
    void layout() override
    {
        const ui::RectF box = localRect();
        for (const auto &child : children()) {
            const ui::SizeF size = m_size;
            child->setGeometry({anchorCentre(box.width) - anchorCentre(size.width),
                                anchorCentre(box.height) - anchorCentre(size.height), size.width, size.height});
        }
    }

public:
    ui::SizeF m_size;
};

class BarIcon::Face final : public ui::View
{
public:
    void set(const std::string &file, bool tinted, const std::string &glyph, ui::Color color)
    {
        m_file = file;
        m_tinted = tinted;
        m_color = color;
        if (!glyph.empty() && !m_glyph)
            m_glyph = addChild<ui::Icon>(glyph, 16);
        if (m_glyph) {
            m_glyph->setIconName(glyph);
            m_glyph->setColor(color);
            m_glyph->setVisible(!glyph.empty());
        }
        requestLayout();
        requestPaint();
    }

protected:
    void layout() override
    {
        const ui::RectF bounds = localRect();
        if (m_glyph) {
            m_glyph->setSize(bounds.height);
            m_glyph->setGeometry(bounds);
        }
    }

    void paint(ui::Painter &painter) override
    {
        if (m_file.empty())
            return;
        const ui::Rect device = painter.snappedRect(localRect());
        const double scale = painter.scale();
        const ui::PointF offset = painter.offset();
        painter.save();
        if (!m_tinted)
            painter.multiplyOpacity(m_color.a / 255.0);
        painter.drawSvg(m_file,
                        {device.x / scale - offset.x, device.y / scale - offset.y, device.width / scale,
                         device.height / scale},
                        m_tinted ? std::optional<ui::Color>(m_color) : std::nullopt);
        painter.restore();
    }

private:
    std::string m_file;
    bool m_tinted = false;
    ui::Color m_color;
    ui::Icon *m_glyph = nullptr;
};

BarIcon::BarIcon()
{
    // First, so it is drawn under the icon. A tight, fairly dark shadow keeps
    // white glyphs readable on bright parts of the wallpaper.
    m_shadow = addChild<ui::BlurredCopy>(5, 0.45);
    m_shadow->setOpacity(0.82);
    m_shadow->setVisible(false);
    auto *content = m_shadow->setContent<ShadowContent>();
    m_shadowFace = content->addChild<Face>();
    m_edge = addChild<Face>();
    m_edge->setVisible(false);
    m_face = addChild<Face>();
}

void BarIcon::update()
{
    m_face->set(m_file, m_monochrome || !m_glyph.empty(), m_glyph, m_color);
    m_edge->set(m_file, true, m_glyph, ui::Color {0, 0, 0, 200});
    m_edge->setVisible(m_dropShadow);
    m_shadow->setVisible(m_dropShadow);
    if (m_dropShadow) {
        m_shadowFace->set(m_file, true, m_glyph, ui::Color {0, 0, 0, 255});
        m_shadow->contentChanged();
    }
}

void BarIcon::setSource(std::string file, bool monochrome)
{
    if (file == m_file && monochrome == m_monochrome && m_glyph.empty())
        return;
    m_file = std::move(file);
    m_monochrome = monochrome;
    m_glyph.clear();
    update();
}

void BarIcon::setGlyph(std::string name)
{
    if (name == m_glyph && m_file.empty())
        return;
    m_file.clear();
    m_glyph = std::move(name);
    update();
}

void BarIcon::setColor(ui::Color color)
{
    if (color == m_color)
        return;
    m_color = color;
    update();
}

void BarIcon::setDropShadow(bool shadow)
{
    if (shadow == m_dropShadow)
        return;
    m_dropShadow = shadow;
    update();
}

void BarIcon::layout()
{
    const ui::RectF bounds = localRect();
    m_face->setGeometry(bounds);
    m_edge->setGeometry({bounds.x, bounds.y + 1, bounds.width, bounds.height});
    const ui::RectF box = shadowBox(bounds);
    if (box != m_shadow->geometry()) {
        m_shadow->setGeometry(box);
        static_cast<ShadowContent *>(m_shadow->content())->m_size = {bounds.width, bounds.height};
        m_shadow->contentChanged();
    }
}

BarLabel::BarLabel()
{
    m_shadow = addChild<ui::BlurredCopy>(5, 0.45);
    m_shadow->setOpacity(0.78);
    m_shadow->setVisible(false);
    auto *content = m_shadow->setContent<ShadowContent>();
    m_shadowText = content->addChild<ui::Label>();
    m_shadowText->setColor(ui::Color {0, 0, 0, 255});
    m_label = addChild<ui::StyledLabel>();
    for (ui::Label *label : {m_shadowText, static_cast<ui::Label *>(m_label)}) {
        label->setFontSize(BarContext::kFontPointSize * 4 / 3);
        label->setElide(ui::Label::Elide::None);
    }
    m_label->setSubpixelAntialiasing(false);
}

void BarLabel::setText(std::string text)
{
    if (text == m_label->text())
        return;
    m_label->setText(text);
    m_shadowText->setText(std::move(text));
    requestLayout();
    m_shadow->contentChanged();
}

const std::string &BarLabel::text() const
{
    return m_label->text();
}

void BarLabel::setWeight(int weight)
{
    if (weight == m_weight)
        return;
    m_weight = weight;
    m_label->setWeight(weight);
    m_shadowText->setWeight(weight);
    requestLayout();
    m_shadow->contentChanged();
}

void BarLabel::setFontFeatures(const std::vector<std::pair<std::string, int>> &features)
{
    m_label->setFontFeatures(features);
    m_shadowText->setFontFeatures(features);
    requestLayout();
    m_shadow->contentChanged();
}

void BarLabel::setDropShadow(bool shadow)
{
    // A firm one-pixel lower edge plus the soft halo above; the old 14% edge
    // disappeared on light wallpapers.
    m_label->setStyle(shadow ? ui::StyledLabel::Style::Raised : ui::StyledLabel::Style::Normal,
                      ui::Color {0, 0, 0, shadow ? 160 : 0});
    m_shadow->setVisible(shadow);
}

void BarLabel::setTextColor(ui::Color color)
{
    m_label->setColor(color);
}

ui::SizeF BarLabel::sizeHint() const
{
    return m_label->sizeHint();
}

void BarLabel::layout()
{
    const ui::RectF bounds = localRect();
    m_label->setGeometry(bounds);
    const ui::RectF box = shadowBox(bounds);
    if (box != m_shadow->geometry()) {
        m_shadow->setGeometry(box);
        static_cast<ShadowContent *>(m_shadow->content())->m_size = {bounds.width, bounds.height};
        m_shadow->contentChanged();
    }
}

} // namespace cutefish::shell
