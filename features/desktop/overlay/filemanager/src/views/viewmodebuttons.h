// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "core/common.h"

#include "ui/view.h"

namespace cutefish::ui {
class HeaderButton;
}

namespace fm {

class ViewModeButtons : public ui::View
{
public:
    // The chooser keeps its view of its own, apart from the browser windows.
    explicit ViewModeButtons(bool chooser = false);

    void retranslate();
    void updateMode(bool arranged);
    int viewMethod() const;
    ui::SizeF sizeHint() const override;
    ui::RectF visualRect() const override;

protected:
    void layout() override;
    void paint(ui::Painter& painter) override;

private:
    void setViewMethod(int method);

    bool m_chooser;
    ui::HeaderButton* m_icons;
    ui::HeaderButton* m_list;
};

} // namespace fm
