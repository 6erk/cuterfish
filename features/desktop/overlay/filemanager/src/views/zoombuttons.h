// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "core/common.h"

#include <functional>

#include "ui/view.h"

namespace cutefish::ui {
class HeaderButton;
}

namespace fm {

// A zoom-out and a zoom-in button on one plate, in the header buttons'
// style, for the browser's and the chooser's headers.
class ZoomButtons : public ui::View
{
public:
    ZoomButtons();

    void retranslate();
    // Each button is enabled while its step is possible.
    void update(bool canZoomIn, bool canZoomOut);
    ui::SizeF sizeHint() const override;
    ui::RectF visualRect() const override;

    std::function<void()> onZoomIn;
    std::function<void()> onZoomOut;

protected:
    void layout() override;
    void paint(ui::Painter& painter) override;

private:
    ui::HeaderButton* m_out;
    ui::HeaderButton* m_in;
};

} // namespace fm
