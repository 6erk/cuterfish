// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "widgets/letter_avatar.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <utility>

#include "cutefish/accounts/account_picture.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/path.h"

using namespace cutefish::ui;

namespace settings {

namespace {

Color mix(Color from, Color to, double t)
{
    t = std::clamp(t, 0.0, 1.0);
    const auto channel = [t](uint8_t a, uint8_t b) { return uint8_t(std::lround(a + (double(b) - a) * t)); };
    return {channel(from.r, to.r), channel(from.g, to.g), channel(from.b, to.b), from.a};
}

} // namespace

std::string letterAvatarInitial(const std::string& userName)
{
    if (userName.empty())
        return "?";
    // A whole UTF-8 code point, so a multi-byte name keeps its first letter.
    const unsigned char lead = static_cast<unsigned char>(userName.front());
    size_t length = 1;
    if ((lead & 0xE0) == 0xC0)
        length = 2;
    else if ((lead & 0xF0) == 0xE0)
        length = 3;
    else if ((lead & 0xF8) == 0xF0)
        length = 4;
    std::string letter = userName.substr(0, std::min(length, userName.size()));
    for (char& c : letter) {
        const unsigned char byte = static_cast<unsigned char>(c);
        if (byte < 0x80)
            c = char(std::toupper(byte));
    }
    return letter;
}

void paintLetterAvatarDisc(Painter& painter, const RectF& bounds, const std::string& userName)
{
    if (bounds.width <= 0 || bounds.height <= 0)
        return;
    const Color base = Color::rgb(cutefish::accounts::pictureColor(userName));
    const Color white = Color::rgb(0xFFFFFF);
    const Color black = Color::rgb(0x000000);
    const double radius = std::min(bounds.width, bounds.height) / 2;
    const Color top = mix(base, white, 0.28).withAlpha(0.78);
    const Color bottom = mix(base, black, 0.18).withAlpha(0.68);

    painter.save();
    painter.clipRoundedRect(bounds, radius);
    // The tinted glass body: brighter at the top, deeper at the bottom, and
    // translucent so the surface under it shows through a little.
    painter.fillRoundedRect(bounds, radius,
                            LinearGradient::vertical(bounds, top, bottom));
    // The glossy sheen, strongest just under the top edge and gone by the middle.
    painter.fillRoundedRect(bounds, radius,
                            LinearGradient {{bounds.x, bounds.y},
                                            {bounds.x, bounds.bottom()},
                                            {{0.0, white.withAlpha(0.46)},
                                             {0.18, white.withAlpha(0.24)},
                                             {0.52, white.withAlpha(0.0)},
                                             {1.0, white.withAlpha(0.0)}}});
    // A soft glow along the bottom, where light passes through the glass.
    painter.fillRoundedRect(bounds, radius,
                            LinearGradient {{bounds.x, bounds.y},
                                            {bounds.x, bounds.bottom()},
                                            {{0.0, white.withAlpha(0.0)},
                                             {0.70, white.withAlpha(0.0)},
                                             {1.0, white.withAlpha(0.12)}}});
    painter.restore();
    // The rim of the glass, inside the outline.
    painter.drawSmoothRectangle(bounds, radius, Color {0, 0, 0, 0}, std::max(1.0, bounds.height / 48.0),
                                white.withAlpha(0.36));
}

LetterAvatar::LetterAvatar(std::string userName)
    : m_userName(std::move(userName))
{
    m_letter = addChild<Label>();
    m_letter->setColor(Color::rgb(0xFFFFFF));
    m_letter->setWeight(600);
    m_letter->setTextAlignment(Label::TextAlignment::Center);
    m_letter->setVerticallyCentered(true);
    m_letter->setText(letterAvatarInitial(m_userName));
}

void LetterAvatar::setUserName(std::string userName)
{
    if (userName == m_userName)
        return;
    m_userName = std::move(userName);
    m_letter->setText(letterAvatarInitial(m_userName));
    requestLayout();
    requestPaint();
}

SizeF LetterAvatar::sizeHint() const
{
    return {40, 40};
}

void LetterAvatar::layout()
{
    const RectF bounds = localRect();
    const double side = std::min(bounds.width, bounds.height);
    m_letter->setFontSize(std::max(8.0, std::round(side * 0.44)));
    const SizeF size = m_letter->sizeHint();
    m_letter->setGeometry({std::round(bounds.x + (bounds.width - size.width) / 2),
                           std::round(bounds.y + (bounds.height - size.height) / 2), size.width, size.height});
}

void LetterAvatar::paint(Painter& painter)
{
    paintLetterAvatarDisc(painter, localRect(), m_userName);
}

} // namespace settings
