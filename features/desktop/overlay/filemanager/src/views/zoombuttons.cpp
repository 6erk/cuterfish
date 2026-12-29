// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "views/zoombuttons.h"

#include "base/i18n.h"
#include "ui/header_button.h"
#include "ui/header_button_group.h"
#include "ui/painter.h"
#include "ui/theme.h"
#include "ui/window.h"
#include "ui/window_controls.h"

#include <algorithm>
#include <cmath>

namespace fm {

using cutefish::i18n::tr;

static constexpr double kHeight = ui::HeaderButtonGroup::kSegment;
static constexpr double kInset = 3;
static constexpr double kItemWidth = 28;
static constexpr double kGap = 4;
static constexpr double kEndPadding = kInset - kGap / 2;

// A minus or a plus drawn inside the segment's round plate.
class ZoomButton : public ui::HeaderButton
{
public:
    explicit ZoomButton(bool zoomIn)
        : ui::HeaderButton({}, kHeight)
        , m_zoomIn(zoomIn)
    {
        setTracksHover(true);
    }

protected:
    void paint(ui::Painter& painter) override
    {
        const ui::RectF plate = localRect().shrunk({kGap / 2, kInset, kGap / 2, kInset});
        painter.save();
        painter.clipRoundedRect(plate, plate.height / 2);
        paintSegment(painter);
        const bool dark = window() ? window()->headerDarkMode() : ui::Theme::current().darkMode;
        const bool active = window() && window()->isActive();
        const ui::Color ink = ui::window_controls::inkColor(dark, active || isHovered());
        painter.multiplyOpacity(isEnabled() ? 0.76 : 0.27);
        const double cx = plate.x + plate.width / 2;
        const double cy = plate.y + plate.height / 2;
        const double half = 5;
        const double thickness = 1.5;
        const ui::Rect bar = painter.snappedRect({cx - half, cy - thickness / 2, half * 2, thickness});
        painter.fillDeviceRoundedRect(bar, bar.height / 2.0, ink);
        if (m_zoomIn) {
            const ui::Rect stem = painter.snappedRect({cx - thickness / 2, cy - half, thickness, half * 2});
            painter.fillDeviceRoundedRect(stem, stem.width / 2.0, ink);
        }
        painter.restore();
    }

private:
    bool m_zoomIn;
};

ZoomButtons::ZoomButtons()
{
    setMovesWindow(true);
    m_out = addChild<ZoomButton>(false);
    m_out->setName("zoomOutButton");
    m_in = addChild<ZoomButton>(true);
    m_in->setName("zoomInButton");
    m_out->onClicked = [this] {
        if (onZoomOut)
            onZoomOut();
    };
    m_in->onClicked = [this] {
        if (onZoomIn)
            onZoomIn();
    };
    retranslate();
}

void ZoomButtons::retranslate()
{
    m_out->setToolTip(tr("Zoom Out"));
    m_in->setToolTip(tr("Zoom In"));
}

void ZoomButtons::update(bool canZoomIn, bool canZoomOut)
{
    if (m_in->isEnabled() != canZoomIn)
        m_in->setEnabled(canZoomIn);
    if (m_out->isEnabled() != canZoomOut)
        m_out->setEnabled(canZoomOut);
}

ui::SizeF ZoomButtons::sizeHint() const
{
    return {2 * kItemWidth + 2 * kEndPadding, kHeight};
}

ui::RectF ZoomButtons::visualRect() const
{
    return ui::window_controls::visualRect(localRect(), {});
}

void ZoomButtons::layout()
{
    m_out->setGeometry({kEndPadding, 0, kItemWidth, kHeight});
    m_in->setGeometry({kEndPadding + kItemWidth, 0, kItemWidth, kHeight});
}

void ZoomButtons::paint(ui::Painter& painter)
{
    const bool dark = window() ? window()->headerDarkMode() : ui::Theme::current().darkMode;
    ui::window_controls::paintGroupPlate(painter, localRect(), dark);
}

} // namespace fm
