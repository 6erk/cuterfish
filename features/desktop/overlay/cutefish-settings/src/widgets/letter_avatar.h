// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <string>

#include "ui/view.h"

namespace cutefish::ui {
class Label;
class Painter;
}

namespace settings {

// The first letter of a user name, upper case; "?" for an empty name.
std::string letterAvatarInitial(const std::string& userName);

// The glossy, translucent disc behind a letter avatar, tinted with the
// account's colour: lighter at the top, deeper at the bottom, a glassy sheen
// across the top and a fine white rim inside the outline.
void paintLetterAvatarDisc(cutefish::ui::Painter& painter, const cutefish::ui::RectF& bounds,
                           const std::string& userName);

// A round letter avatar with no picture: a tinted glass disc with the first
// letter of the name in white. An ImageView placed above it covers it once a
// picture has decoded.
class LetterAvatar : public cutefish::ui::View
{
public:
    explicit LetterAvatar(std::string userName = {});

    void setUserName(std::string userName);
    const std::string& userName() const { return m_userName; }

    cutefish::ui::SizeF sizeHint() const override;

protected:
    void layout() override;
    void paint(cutefish::ui::Painter& painter) override;

private:
    std::string m_userName;
    cutefish::ui::Label* m_letter;
};

} // namespace settings
