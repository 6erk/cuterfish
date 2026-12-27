// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

#include "base/file.h"
#include "base/i18n.h"
#include "base/json.h"
#include "base/locale.h"
#include "base/paths.h"
#include "base/timer.h"
#include "cutefish/accounts/account_picture.h"
#include "cutefish/appearance/appearance.h"
#include "pages/wallpaper/wallpapergrid.h"
#include "pages/wallpaper/wallpapers.h"
#include "ui/bitmap.h"
#include "ui/cell_layout.h"
#include "ui/dialog_window.h"
#include "ui/file_chooser.h"
#include "ui/image_view.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/switch.h"
#include "ui/text_field.h"
#include "ui/theme.h"
#include "widgets/card.h"
#include "widgets/formdialog.h"
#include "widgets/listrow.h"
#include "widgets/metrics.h"
#include "widgets/rowcombobox.h"
#include "widgets/sections.h"
#include "widgets/sliderrow.h"
#include "window/page.h"
#include "window/pagelist.h"
#include "window/settingswindow.h"

using namespace cutefish::ui;
using cutefish::i18n::format;
using cutefish::i18n::tr;
using cutefish::i18n::trc;

namespace settings {

namespace {

constexpr double kFieldWidth = 250;
constexpr double kColorFieldWidth = 110;
constexpr const char* kGreeterRoot = "/var/lib/macshell-greeter";

constexpr std::array<const char*, 3> kFontCodes = {"rounded", "serif", "inter"};
constexpr std::array<const char*, 2> kMaterialCodes = {"solid", "glass"};
constexpr std::array<const char*, 2> kDateCodes = {"long", "short"};
constexpr std::array<const char*, 7> kTintPalette = {"#FFFFFF", "#FFE7C2", "#FFC2D6", "#D9C8FF",
                                                     "#BFE3FF", "#C6F2D6", "#FFF3A8"};

std::string trim(std::string text)
{
    const auto isSpace = [](unsigned char c) { return std::isspace(c) != 0; };
    const auto first = std::find_if_not(text.begin(), text.end(), isSpace);
    const auto last = std::find_if_not(text.rbegin(), text.rend(), isSpace).base();
    if (first >= last)
        return {};
    return std::string(first, last);
}

std::string upper(std::string text)
{
    for (char& c : text)
        c = char(std::toupper(static_cast<unsigned char>(c)));
    return text;
}

std::string normalizeHexColor(std::string text)
{
    text = trim(std::move(text));
    if (text.size() != 7 || text[0] != '#')
        return {};
    for (size_t i = 1; i < text.size(); ++i) {
        if (std::isxdigit(static_cast<unsigned char>(text[i])) == 0)
            return {};
    }
    return upper(std::move(text));
}

Color colorFromHex(const std::string& hex)
{
    const std::string color = normalizeHexColor(hex);
    if (color.empty())
        return Color::rgb(0xFFFFFF);
    const uint32_t value = uint32_t(std::stoul(color.substr(1), nullptr, 16));
    return Color::rgb(value);
}

Color mixColor(Color from, Color to, double t)
{
    t = std::clamp(t, 0.0, 1.0);
    const auto channel = [t](uint8_t a, uint8_t b) { return uint8_t(std::lround(a + (double(b) - a) * t)); };
    return {channel(from.r, to.r), channel(from.g, to.g), channel(from.b, to.b), from.a};
}

template<size_t N>
int codeIndex(const std::array<const char*, N>& codes, const std::string& code)
{
    const auto it = std::find_if(codes.begin(), codes.end(), [&code](const char* item) { return code == item; });
    return it == codes.end() ? -1 : int(it - codes.begin());
}

std::string jsonString(const cutefish::base::json::Value& object, const char* key, const std::string& fallback)
{
    const cutefish::base::json::Value& value = object[key];
    return value.isString() ? value.toString() : fallback;
}

bool jsonBool(const cutefish::base::json::Value& object, const char* key, bool fallback)
{
    const cutefish::base::json::Value& value = object[key];
    return value.isBool() ? value.toBool() : fallback;
}

double jsonNumber(const cutefish::base::json::Value& object, const char* key, double fallback)
{
    const cutefish::base::json::Value& value = object[key];
    return value.isNumber() ? value.toDouble() : fallback;
}

std::string readFileOrEmpty(const std::string& path)
{
    const std::optional<std::string> contents = cutefish::base::file::read(path);
    return contents ? *contents : std::string();
}

// The stock Cutefish pictures, as the Users page offers them; the first one
// is the default picture.
std::string defaultCutefishPicture()
{
    const std::vector<std::string> pictures = cutefish::accounts::presetPictures();
    return pictures.empty() ? std::string() : pictures.front();
}

// A view whose only job is to paint over its siblings.
class PaintLayer : public View
{
public:
    std::function<void(Painter& painter)> onPaint;

protected:
    void paint(Painter& painter) override
    {
        if (onPaint)
            onPaint(painter);
    }
};

struct LoginProfile
{
    std::string name;
    std::string avatar;
    std::string wallpaper;
    bool use24h = true;
    std::string language = "auto";
    std::string font = "rounded";
    int weight = 680;
    std::string material = "glass";
    double intensity = 0.6;
    std::string tint = "#FFFFFF";
    std::string date = "long";
};

// A round picture: the picture when there is one, else the account's colour
// with the first letter of the name, as the lock screen shows it.
class RoundAvatar : public View
{
public:
    explicit RoundAvatar(double diameter, std::string userName = {})
        : m_diameter(diameter)
        , m_userName(std::move(userName))
    {
        m_picture = addChild<ImageView>();
        m_picture->setFillMode(ImageView::FillMode::PreserveAspectCrop);
        m_picture->setCornerRadius(diameter / 2);
        m_picture->onStatusChanged = [this](ImageView::Status) { updateLetter(); };
        m_letter = addChild<Label>();
        m_letter->setColor(Color::rgb(0xFFFFFF));
        m_letter->setWeight(600);
        m_letter->setTextAlignment(Label::TextAlignment::Center);
        m_letter->setVerticallyCentered(true);
        m_ring = addChild<PaintLayer>();
        m_ring->onPaint = [this](Painter& painter) {
            painter.drawSmoothRectangle(localRect(), m_diameter / 2, Color {0, 0, 0, 0}, 1,
                                        Color::rgb(0xFFFFFF).withAlpha(0.22));
        };
        updateLetter();
    }

    void setDiameter(double diameter)
    {
        if (diameter == m_diameter)
            return;
        m_diameter = diameter;
        m_picture->setCornerRadius(diameter / 2);
        m_picture->setSourceSize({std::round(diameter * 2), std::round(diameter * 2)});
        requestLayout();
    }

    void setPicture(std::string path)
    {
        if (path == m_picture->source())
            return;
        m_picture->setSource(std::move(path));
        updateLetter();
    }

    void setUserName(std::string name)
    {
        if (name == m_userName)
            return;
        m_userName = std::move(name);
        updateLetter();
    }

    SizeF sizeHint() const override { return {m_diameter, m_diameter}; }

protected:
    void layout() override
    {
        m_picture->setGeometry(localRect());
        m_ring->setGeometry(localRect());
        m_letter->setFontSize(std::max(9.0, std::round(m_diameter * 0.42)));
        const SizeF size = m_letter->sizeHint();
        m_letter->setGeometry({std::round((m_diameter - size.width) / 2),
                               std::round((m_diameter - size.height) / 2), size.width, size.height});
    }

    void paint(Painter& painter) override
    {
        if (m_picture->status() != ImageView::Status::Ready)
            painter.fillEllipse(localRect(), Color::rgb(cutefish::accounts::pictureColor(m_userName)));
    }

private:
    void updateLetter()
    {
        const bool ready = m_picture->status() == ImageView::Status::Ready;
        m_letter->setVisible(!ready);
        std::string letter = m_userName.empty() ? std::string("?") : m_userName.substr(0, 1);
        m_letter->setText(upper(std::move(letter)));
        requestPaint();
    }

    double m_diameter;
    std::string m_userName;
    ImageView* m_picture;
    Label* m_letter;
    PaintLayer* m_ring;
};

// How tall the live login screen preview is for its width.
double previewHeightForWidth(double width)
{
    return std::clamp(std::round(width * 0.76), 236.0, 330.0);
}

// The login screen as the greeter draws it (MacGreeter's LockScreen.qml),
// in miniature: the wallpaper, the date and the clock with the chosen font,
// weight, material, glass amount and tint, then the avatar, the name, the
// password field and the Sleep / Restart / Shut Down chips along the bottom.
class LoginPreview : public View
{
public:
    LoginPreview()
    {
        m_wallpaper = addChild<ImageView>();
        m_wallpaper->setFillMode(ImageView::FillMode::PreserveAspectCrop);
        m_chrome = addChild<PaintLayer>();
        m_chrome->onPaint = [this](Painter& painter) { paintChrome(painter); };

        m_date = addChild<Label>();
        m_date->setTextAlignment(Label::TextAlignment::Center);
        m_date->setColor(Color::rgb(0xFFFFFF).withAlpha(0.92));
        m_date->setWeight(600);

        m_time = addChild<Label>();
        m_time->setTextAlignment(Label::TextAlignment::Center);

        m_avatar = addChild<RoundAvatar>(34.0, std::string());
        m_name = addChild<Label>();
        m_name->setTextAlignment(Label::TextAlignment::Center);
        m_name->setColor(Color::rgb(0xFFFFFF));
        m_name->setWeight(600);
        m_name->setFontFamily("Open Runde");

        m_pass = addChild<Label>(tr("Enter Password"));
        m_pass->setColor(Color::rgb(0xFFFFFF).withAlpha(0.62));
        m_pass->setFontFamily("Open Runde");

        for (int i = 0; i < 3; ++i) {
            m_chips[i] = addChild<Label>(chipText(i));
            m_chips[i]->setColor(Color::rgb(0xFFFFFF).withAlpha(0.94));
            m_chips[i]->setTextAlignment(Label::TextAlignment::Center);
            m_chips[i]->setVerticallyCentered(true);
            m_chips[i]->setFontFamily("Open Runde");
        }
        setProfile(LoginProfile {});
    }

    void setProfile(const LoginProfile& profile)
    {
        m_profile = profile;
        if (profile.name != m_name->text())
            m_name->setText(profile.name);
        m_avatar->setUserName(profile.name);
        m_avatar->setPicture(profile.avatar);
        if (profile.wallpaper != m_wallpaperPath) {
            m_wallpaperPath = profile.wallpaper;
            m_wallpaper->setSource(m_wallpaperPath);
        }
        updateClock();
        requestLayout();
        requestPaint();
    }

    // A second went by: update the time, and the date when midnight passed.
    void tick() { updateClock(); }

    SizeF sizeHint() const override { return {0, 240}; }
    double heightForWidth(double width) const override { return previewHeightForWidth(width); }

protected:
    void layout() override
    {
        const double width = geometry().width;
        const double height = geometry().height;
        if (width <= 0 || height <= 0)
            return;
        const double k = std::clamp(width / 780.0, 0.36, 0.62);
        m_radius = std::max(10.0, std::round(width * 0.045));
        m_wallpaper->setCornerRadius(m_radius);
        m_wallpaper->setGeometry(localRect());
        m_chrome->setGeometry(localRect());

        // Date above the clock.
        const bool serif = m_profile.font == "serif";
        m_date->setFontFamily(serif ? "Noto Serif Display" : "Open Runde");
        m_date->setFontSize(std::max(11.0, std::round((m_profile.date == "short" ? 23.0 : 25.0) * k)));
        const SizeF dateSize = m_date->sizeHint();
        const double dateTop = std::round(height * 0.075);
        m_date->setGeometry({std::round((width - dateSize.width) / 2), dateTop, dateSize.width, dateSize.height});

        // The big clock.
        const double clockBase = serif ? 168 : (m_profile.font == "rounded" ? 176 : 172);
        m_time->setFontFamily(serif ? "Noto Serif Display" : (m_profile.font == "inter" ? "Open Runde" : "Nunito"));
        m_time->setWeight(m_profile.weight);
        m_time->setFontSize(std::max(28.0, std::round(clockBase * (m_profile.weight < 330 ? 1.12 : 1.0) * k)));
        m_time->setLetterSpacing(m_profile.weight < 330 ? 0 : std::round(-1.5 * k * 10) / 10);
        const Color tint = colorFromHex(m_profile.tint);
        Color timeColor;
        if (m_profile.material == "solid") {
            // Solid: the digits pushed most of the way to the tint colour.
            timeColor = mixColor(Color::rgb(0xFFFFFF), tint, 0.35 + 0.4 * m_profile.intensity).withAlpha(0.94);
        } else {
            // Glass: clear (letting the wallpaper show through) to frosted.
            timeColor = mixColor(Color::rgb(0xFFFFFF), tint, 0.45).withAlpha(0.42 + 0.46 * m_profile.intensity);
        }
        m_time->setColor(timeColor);
        const SizeF timeSize = m_time->sizeHint();
        const double timeTop = dateTop + dateSize.height - std::round(14 * k);
        m_time->setGeometry({std::round((width - timeSize.width) / 2), timeTop, timeSize.width, timeSize.height});

        // Avatar, name and password field, centred at the bottom.
        const double gap = std::max(3.0, std::round(10 * k));
        const double avatarSide = std::max(34.0, std::round(70 * k));
        m_avatar->setDiameter(avatarSide);
        m_name->setFontSize(std::max(9.0, std::round(15 * k)));
        const SizeF nameSize = m_name->sizeHint();
        const double pillHeight = std::max(22.0, std::round(36 * k));
        const double pillWidth = std::max(104.0, std::round(210 * k));
        m_pass->setFontSize(std::max(8.0, std::round(14 * k)));
        const SizeF passSize = m_pass->sizeHint();
        const double loginHeight = avatarSide + gap + nameSize.height + gap + pillHeight;
        const double bottomMargin = std::round(78 * k);
        double top = std::max(timeTop + timeSize.height + gap, height - bottomMargin - loginHeight);
        top = std::round(top);
        m_avatar->setGeometry({std::round((width - avatarSide) / 2), top, avatarSide, avatarSide});
        top += avatarSide + gap;
        m_name->setGeometry({std::round((width - nameSize.width) / 2), top, nameSize.width, nameSize.height});
        top += nameSize.height + gap;
        m_pillRect = {std::round((width - pillWidth) / 2), top, pillWidth, pillHeight};
        const double passInset = std::max(9.0, std::round(14 * k));
        m_pass->setGeometry({m_pillRect.x + passInset, std::round(m_pillRect.y + (pillHeight - passSize.height) / 2),
                             passSize.width, passSize.height});

        // Sleep, Restart and Shut Down, along the bottom edge to the right.
        const double chipHeight = std::max(18.0, std::round(38 * k));
        const double chipPadding = std::max(9.0, std::round(30 * k) / 2);
        const double chipGap = std::max(4.0, std::round(10 * k));
        const double chipFont = std::max(8.0, std::round(15 * k));
        const double chipTop = std::round(height - std::round(30 * k) - chipHeight);
        double x = width - std::round(32 * k);
        for (int i = 2; i >= 0; --i) {
            Label* label = m_chips[i];
            label->setFontSize(chipFont);
            const double textWidth = label->sizeHint().width;
            const double chipWidth = std::round(textWidth + 2 * chipPadding);
            x -= chipWidth;
            m_chipRects[i] = {std::round(x), chipTop, chipWidth, chipHeight};
            label->setGeometry(m_chipRects[i]);
            x -= chipGap;
        }
    }

    void paint(Painter& painter) override
    {
        // The dark backdrop the wallpaper covers.
        painter.fillRoundedRect(localRect(), m_radius, Color::rgb(0x0B0B10));
    }

private:
    static std::string chipText(int index)
    {
        switch (index) {
        case 0:
            return tr("Sleep");
        case 1:
            return tr("Restart");
        default:
            return tr("Shut Down");
        }
    }

    // The login screen's language: the chosen one, else the system's.
    cutefish::base::Locale previewLocale() const
    {
        if (m_profile.language.empty() || m_profile.language == "auto")
            return cutefish::base::Locale::system();
        return cutefish::base::Locale::regional(m_profile.language, cutefish::base::RegionalPreferences {});
    }

    void updateClock()
    {
        const cutefish::base::DateTime now = cutefish::base::DateTime::fromSecondsSinceEpoch(static_cast<int64_t>(std::time(nullptr)));
        const cutefish::base::Locale locale = previewLocale();
        const bool shortDate = m_profile.date == "short";
        const std::string language = locale.language();
        const auto style = shortDate ? cutefish::base::Locale::FormatType::Short
                                     : cutefish::base::Locale::FormatType::Long;
        const std::string weekday = locale.dayName(now.date.dayOfWeek(), style);
        const std::string month = locale.monthName(now.date.month, style);
        const std::string day = std::to_string(now.date.day);
        std::string date;
        if (language == "de")
            date = weekday + ", " + day + ". " + month;
        else if (language == "ru")
            date = weekday + ", " + day + " " + month;
        else if (language == "es")
            date = weekday + ", " + day + (shortDate ? " " : " de ") + month;
        else if (language == "en")
            date = weekday + (shortDate ? " " : ", ") + month + " " + day;
        else
            date = locale.toString(now.date, locale.dateFormat(style));
        std::string time;
        if (m_profile.use24h) {
            time = locale.toString(now.time, "H:mm");
        } else {
            int hour = now.time.hour % 12;
            if (hour == 0)
                hour = 12;
            time = std::to_string(hour) + ":" + (now.time.minute < 10 ? "0" : "") + std::to_string(now.time.minute);
        }
        if (date != m_date->text()) {
            m_date->setText(date);
            requestLayout();
        }
        if (time != m_time->text()) {
            m_time->setText(time);
            requestLayout();
        }
    }

    // The glass password pill and the bottom chips, painted over the wallpaper
    // and under the text.
    void paintChrome(Painter& painter)
    {
        const Color white = Color::rgb(0xFFFFFF);
        const double radius = m_pillRect.height / 2;
        painter.drawShadow(m_pillRect, radius, 3.0, Color::rgb(0).withAlpha(0.22), {0, 2});
        painter.fillRoundedRect(m_pillRect, radius,
                                LinearGradient::vertical(m_pillRect, white.withAlpha(0.28), white.withAlpha(0.14)));
        painter.save();
        painter.clipRoundedRect(m_pillRect, radius);
        const RectF sheen {m_pillRect.x + m_pillRect.width * 0.10, m_pillRect.y + m_pillRect.height * 0.08,
                           m_pillRect.width * 0.80, m_pillRect.height * 0.36};
        painter.fillRoundedRect(sheen, sheen.height / 2, white.withAlpha(0.18));
        painter.restore();
        painter.drawSmoothRectangle(m_pillRect, radius, Color {0, 0, 0, 0}, 1, white.withAlpha(0.32));
        for (const RectF& chip : m_chipRects) {
            if (chip.width <= 0)
                continue;
            painter.drawSmoothRectangle(chip, chip.height / 2, white.withAlpha(0.14), 1, white.withAlpha(0.20));
        }
    }

    LoginProfile m_profile;
    std::string m_wallpaperPath;
    double m_radius = 12;

    ImageView* m_wallpaper;
    PaintLayer* m_chrome;
    Label* m_date;
    Label* m_time;
    RoundAvatar* m_avatar;
    Label* m_name;
    Label* m_pass;
    RectF m_pillRect;
    std::array<Label*, 3> m_chips {};
    std::array<RectF, 3> m_chipRects {};
};

// A stock Cutefish picture in a circle, ringed in the accent colour while it
// is selected.
class AvatarTile : public View
{
public:
    explicit AvatarTile(std::string path)
        : m_path(std::move(path))
    {
        m_picture = addChild<ImageView>();
        m_picture->setFillMode(ImageView::FillMode::PreserveAspectCrop);
        m_picture->setSourceSize({kPictureSize, kPictureSize});
        m_picture->setMipmap(true);
        m_picture->setCornerRadius(kPictureSize / 2);
        m_picture->setSource(m_path);
    }

    const std::string& path() const { return m_path; }

    void setSelected(bool selected)
    {
        if (selected == m_selected)
            return;
        m_selected = selected;
        requestPaint();
    }

    std::function<void()> onClicked;

    SizeF sizeHint() const override { return {kSize, kSize}; }
    bool acceptsPointer() const override { return true; }
    CursorShape cursorShape() const override { return CursorShape::Pointer; }

protected:
    void layout() override { m_picture->setGeometry(localRect().adjusted(kInset, kInset, -kInset, -kInset)); }

    void paint(Painter& painter) override
    {
        const double ring = m_selected ? 1 : m_hovered ? 0.4 : 0;
        if (ring > 0) {
            const RectF bounds = localRect();
            painter.drawRoundedRect(bounds, {bounds.width / 2, 0, Corners::Circular}, Color::rgb(0).withAlpha(0),
                                    kRingWidth, Theme::current().highlight.withAlpha(ring));
        }
    }

    void pointerEnter() override
    {
        m_hovered = true;
        requestPaint();
    }

    void pointerLeave() override
    {
        m_hovered = false;
        m_pressed = false;
        requestPaint();
    }

    void pointerPress(const PointerEvent& event) override { m_pressed = event.button == MouseButton::Left; }

    void pointerRelease(const PointerEvent& event) override
    {
        if (!m_pressed)
            return;
        m_pressed = false;
        if (localRect().contains(event.position) && onClicked)
            onClicked();
    }

private:
    static constexpr double kPictureSize = 56;
    static constexpr double kRingWidth = 2;
    static constexpr double kInset = 4;
    static constexpr double kSize = kPictureSize + 2 * kInset;

    std::string m_path;
    ImageView* m_picture;
    bool m_selected = false;
    bool m_hovered = false;
    bool m_pressed = false;
};

// The Cutefish pictures to pick from, or a file of one's own.
class PictureChoiceDialog : public FormDialog
{
public:
    PictureChoiceDialog(SettingsWindow& parent, std::string currentPath,
                        std::function<void(const std::string&)> onPicked)
        : FormDialog(parent, tr("Choose a picture"), 400)
        , m_onPicked(std::move(onPicked))
    {
        // The saved picture may be a copy of a stock one; find the stock
        // picture by its contents too.
        const std::string contents = readFileOrEmpty(currentPath);
        Card* card = content()->addChild<Card>();
        card->setPadding({metrics::cardHorizontalPadding, metrics::cardHorizontalPadding,
                          metrics::cardHorizontalPadding, metrics::cardHorizontalPadding});
        GridLayout* grid = card->addChild<GridLayout>(kColumns);
        grid->setColumnSpacing(metrics::xs);
        grid->setRowSpacing(metrics::xs);
        grid->setLayoutHints({.horizontalAlignment = Alignment::Center});

        for (const std::string& path : cutefish::accounts::presetPictures()) {
            AvatarTile* tile = grid->addChild<AvatarTile>(path);
            tile->onClicked = [this, path] { select(path); };
            m_tiles.push_back(tile);
            if (m_initial.empty()
                && (path == currentPath || (!contents.empty() && readFileOrEmpty(path) == contents)))
                m_initial = path;
        }
        if (m_initial.empty())
            m_initial = currentPath;

        RowLayout* buttons = addButtonRow();
        buttons->setLayoutHints({.fillWidth = true});
        // No picture at all: the login screen shows the first letter of the
        // name in a coloured circle, as it does for a user without a picture.
        m_noPicture = buttons->addChild<DialogButton>(tr("No Picture"));
        m_noPicture->setName("loginmanager:noPicture");
        m_noPicture->onClicked = [this] { select(std::string()); };
        DialogButton* choose = buttons->addChild<DialogButton>(tr("Choose File…"));
        choose->setName("loginmanager:chooseFile");
        choose->onClicked = [this] { chooseFile(); };
        buttons->addChild<View>()->setLayoutHints({.fillWidth = true});
        DialogButton* cancel = buttons->addChild<DialogButton>(tr("Cancel"));
        cancel->setName("loginmanager:pictureCancel");
        cancel->onClicked = [this] { requestClose(); };
        m_save = buttons->addChild<DialogButton>(tr("Save"), true);
        m_save->setName("loginmanager:pictureSave");
        m_save->onClicked = [this] { save(); };

        select(m_initial);
    }

    ~PictureChoiceDialog() override = default;

private:
    static constexpr int kColumns = 5;

    void select(const std::string& path)
    {
        m_hasSelection = true;
        m_selected = path;
        for (AvatarTile* tile : m_tiles)
            tile->setSelected(!path.empty() && tile->path() == path);
        if (m_noPicture)
            m_noPicture->setPrimary(path.empty());
        m_save->setEnabled(m_hasSelection && m_selected != m_initial);
    }

    void chooseFile()
    {
        m_chooser = std::make_unique<FileChooser>(window());
        m_chooser->setMode(FileChooser::Mode::OpenFile);
        m_chooser->setModal(true);
        m_chooser->setFilters(
                {FileChooser::Filter::fromNameFilter(
                         // TRANSLATORS: keep the ASCII parentheses and the pattern in them unchanged.
                         format(tr("Image files ({patterns})"),
                                {{"patterns", "*.jpg *.jpeg *.png *.webp *.bmp *.tif *.tiff *.avif"}})),
                 // TRANSLATORS: keep the ASCII parentheses and the pattern in them unchanged.
                 FileChooser::Filter::fromNameFilter(tr("All files (*)"))});
        m_chooser->setCurrentFolder(cutefish::base::paths::userDirectory(cutefish::base::paths::UserDirectory::Pictures));
        m_chooser->onAccepted = [this](const std::vector<std::string>& paths, const std::string&) {
            if (!paths.empty())
                select(paths.front());
        };
        m_chooser->open();
    }

    void save()
    {
        if (!m_hasSelection || !m_onPicked)
            return;
        m_onPicked(m_selected);
        close();
    }

    std::function<void(const std::string&)> m_onPicked;
    std::vector<AvatarTile*> m_tiles;
    std::string m_initial;
    std::string m_selected;
    bool m_hasSelection = false;
    DialogButton* m_noPicture = nullptr;
    DialogButton* m_save;
    std::unique_ptr<FileChooser> m_chooser;
};

// The clock tint colours MacShell offers, as round swatches with a ring on
// the chosen one.
class TintSwatches : public View
{
public:
    explicit TintSwatches(std::vector<std::string> colors)
        : m_colors(std::move(colors))
    {
    }

    void setSelected(const std::string& color)
    {
        const std::string selected = normalizeHexColor(color);
        if (selected == m_selected)
            return;
        m_selected = selected;
        requestPaint();
    }

    std::function<void(const std::string& color)> onPicked;

    SizeF sizeHint() const override
    {
        const double count = double(m_colors.size());
        return {count * kDot + std::max(0.0, count - 1) * kGap, kDot + 12};
    }
    bool acceptsPointer() const override { return true; }

protected:
    void paint(Painter& painter) override
    {
        const Color ring = Theme::current().highlight;
        for (size_t i = 0; i < m_colors.size(); ++i) {
            const RectF dot {double(i) * (kDot + kGap), 6, kDot, kDot};
            const Color fill = colorFromHex(m_colors[i]);
            const RoundedShape circle {kDot / 2, 0, Corners::Circular};
            if (upper(m_colors[i]) == m_selected)
                painter.drawRoundedRect(dot, circle, fill, 3, ring);
            else
                painter.drawRoundedRect(dot, circle, fill, 1, Color {0, 0, 0, 60});
        }
    }

    void pointerPress(const PointerEvent& event) override
    {
        if (event.button != MouseButton::Left)
            return;
        m_pressed = swatchAt(event.position);
        requestPaint();
    }

    void pointerRelease(const PointerEvent& event) override
    {
        if (m_pressed < 0)
            return;
        const int pressed = m_pressed;
        m_pressed = -1;
        requestPaint();
        if (!localRect().contains(event.position))
            return;
        if (swatchAt(event.position) == pressed && pressed < int(m_colors.size()) && onPicked)
            onPicked(m_colors[size_t(pressed)]);
    }

private:
    static constexpr double kDot = 22;
    static constexpr double kGap = 8;

    int swatchAt(PointF point) const
    {
        for (size_t i = 0; i < m_colors.size(); ++i) {
            const RectF target {double(i) * (kDot + kGap) - 3, 3, kDot + 6, kDot + 6};
            if (target.contains(point))
                return int(i);
        }
        return -1;
    }

    std::vector<std::string> m_colors;
    std::string m_selected;
    int m_pressed = -1;
};

// The Account card's picture row: the picture in a circle, its name, and the
// action that opens the picture chooser.
class PictureRow : public ListRow
{
public:
    PictureRow()
        : ListRow(tr("Picture"))
    {
        m_avatar = setLeading<RoundAvatar>(24.0);
        m_value = addContent<Label>(tr("Change…"));
        m_value->setColor(ColorId::Highlight);
    }

    void setUserName(std::string name) { m_avatar->setUserName(std::move(name)); }
    void setPicture(std::string path) { m_avatar->setPicture(std::move(path)); }

private:
    RoundAvatar* m_avatar;
    Label* m_value;
};

class LoginManagerPage : public Page
{
public:
    explicit LoginManagerPage(SettingsWindow& window)
        : Page(window, tr("Login Manager"))
    {
        struct passwd* pw = getpwuid(getuid());
        if (pw && pw->pw_name)
            m_user = pw->pw_name;
        else if (const char* user = std::getenv("USER"))
            m_user = user;
        if (pw && pw->pw_gecos) {
            std::string gecos = pw->pw_gecos;
            const size_t comma = gecos.find(',');
            if (comma != std::string::npos)
                gecos.erase(comma);
            m_defaultName = trim(gecos);
        }
        if (m_defaultName.empty())
            m_defaultName = m_user;
        m_dir = std::string(kGreeterRoot) + "/users/" + m_user;
        m_path = m_dir + "/profile.json";

        m_languageLabels = {tr("Automatic"), tr("English"), tr("Русский"), tr("Español")};

        m_error = content()->addChild<Footnote>();
        m_error->setName("loginmanager:error");
        m_error->setColor(accent::red);
        m_error->setVisible(false);

        loadProfile();
        ensureDefaultPicture();

        // ── Live preview ──
        Section* previewSection = content()->addChild<Section>(tr("Preview"));
        Card* previewCard = previewSection->addChild<Card>();
        previewCard->setPadding({metrics::cardHorizontalPadding, metrics::cardHorizontalPadding,
                                 metrics::cardHorizontalPadding, metrics::cardHorizontalPadding});
        m_preview = previewCard->addChild<LoginPreview>();
        m_preview->setName("loginmanager:preview");
        m_preview->setLayoutHints({.fillWidth = true, .maximumWidth = 480, .horizontalAlignment = Alignment::Center});

        // ── Account ──
        Section* account = content()->addChild<Section>(tr("Account"));
        Card* accountCard = account->addChild<Card>(Card::Style::List);
        TextFieldRow* nameRow = accountCard->addChild<TextFieldRow>(tr("Name"), kFieldWidth);
        nameRow->setName("loginmanager:name");
        m_nameField = nameRow->field();
        m_nameField->setName("loginmanager:nameField");
        m_nameField->setPlaceholder(tr("Name shown on the login screen"));
        m_nameField->setText(m_profile.name);
        m_nameField->onEditingFinished = [this] { setName(m_nameField->text()); };

        PictureRow* pictureRow = accountCard->addChild<PictureRow>();
        pictureRow->setName("loginmanager:picture");
        pictureRow->setUserName(m_profile.name);
        pictureRow->setPicture(m_profile.avatar);
        pictureRow->onClicked = [this] { choosePicture(); };
        m_pictureRow = pictureRow;

        // ── Login Screen ──
        Section* login = content()->addChild<Section>(tr("Login Screen"));
        Card* loginCard = login->addChild<Card>(Card::Style::List);
        m_use24h = loginCard->addChild<SwitchRow>(tr("24-Hour Clock"));
        m_use24h->setName("loginmanager:use24h");
        m_use24h->control()->setName("loginmanager:use24hSwitch");
        m_use24h->setChecked(m_profile.use24h);
        m_use24h->onToggled = [this](bool checked) { setUse24h(checked); };

        ComboRow* languageRow = loginCard->addChild<ComboRow>(tr("Language"));
        languageRow->setName("loginmanager:language");
        m_languageBox = languageRow->control();
        m_languageBox->setName("loginmanager:languageBox");
        m_languageBox->setItems(m_languageLabels);
        m_languageBox->onActivated = [this](int index) { setLanguage(index); };

        // ── Clock ──
        Section* clock = content()->addChild<Section>(tr("Clock"));
        Card* clockCard = clock->addChild<Card>(Card::Style::List);
        ComboRow* fontRow = clockCard->addChild<ComboRow>(tr("Font"));
        fontRow->setName("loginmanager:font");
        m_fontBox = fontRow->control();
        m_fontBox->setName("loginmanager:fontBox");
        m_fontBox->setItems({tr("Rounded"), tr("Serif"), tr("Default")});
        m_fontBox->onActivated = [this](int index) { setFont(index); };

        m_weight = clockCard->addChild<SliderRow>(tr("Weight"));
        m_weight->setName("loginmanager:weight");
        m_weight->setCaptions(tr("Thin"), tr("Heavy"));
        m_weight->setRange(100, 1000);
        m_weight->setStepSize(10);
        m_weight->setValue(m_profile.weight);
        m_weight->onMoved = [this](double value) { setWeight(value); };

        ComboRow* materialRow = clockCard->addChild<ComboRow>(tr("Style"));
        materialRow->setName("loginmanager:material");
        m_materialBox = materialRow->control();
        m_materialBox->setName("loginmanager:materialBox");
        m_materialBox->setItems(std::vector<std::string>{tr("Solid"), tr("Glass")});
        m_materialBox->onActivated = [this](int index) { setMaterial(index); };

        m_intensity = clockCard->addChild<SliderRow>(tr("Glass"));
        m_intensity->setName("loginmanager:intensity");
        m_intensity->setRange(0, 1);
        m_intensity->setStepSize(0.01);
        m_intensity->setValue(m_profile.intensity);
        m_intensity->onMoved = [this](double value) { setIntensity(value); };

        ListRow* colorRow = clockCard->addChild<ListRow>(tr("Color"));
        colorRow->setInteractive(false);
        colorRow->setContentSpacing(8);
        colorRow->setName("loginmanager:colorRow");
        m_swatches = colorRow->addContent<TintSwatches>(std::vector<std::string>(kTintPalette.begin(), kTintPalette.end()));
        m_swatches->setName("loginmanager:swatches");
        m_swatches->onPicked = [this](const std::string& color) { setTint(color); };

        TextFieldRow* colorInput = clockCard->addChild<TextFieldRow>(tr("Custom Color"), kColorFieldWidth);
        colorInput->setName("loginmanager:color");
        m_colorField = colorInput->field();
        m_colorField->setName("loginmanager:colorField");
        m_colorField->setPlaceholder("#FFFFFF");
        m_colorField->onEditingFinished = [this] { setTint(m_colorField->text()); };

        ComboRow* dateRow = clockCard->addChild<ComboRow>(tr("Date"));
        dateRow->setName("loginmanager:date");
        m_dateBox = dateRow->control();
        m_dateBox->setName("loginmanager:dateBox");
        m_dateBox->setItems(std::vector<std::string>{tr("Long"), tr("Short")});
        m_dateBox->onActivated = [this](int index) { setDate(index); };

        // ── Wallpaper: the Wallpaper page's picker, choosing the login wallpaper ──
        Section* wallpaper = content()->addChild<Section>(tr("Wallpaper"));
        Card* wallpaperCard = wallpaper->addChild<Card>();
        wallpaperCard->setSpacing(metrics::sectionSpacing);

        m_userWallpapers = wallpaperCard->addChild<WallpaperGrid>(tr("Your wallpapers"));
        m_userWallpapers->setName("loginmanager:userWallpapers");
        m_userWallpapers->setLayoutHints({.fillWidth = true});
        m_userWallpapers->setShowAddWallpaper(true);
        m_userWallpapers->onSelected = [this](const std::string& path) { selectWallpaper(path); };
        m_userWallpapers->onAddRequested = [this](PointF) { chooseWallpaperFile(); };

        m_systemWallpapers = wallpaperCard->addChild<WallpaperGrid>(trc("wallpaper section", "System"));
        m_systemWallpapers->setName("loginmanager:systemWallpapers");
        m_systemWallpapers->setLayoutHints({.fillWidth = true});
        m_systemWallpapers->setWallpapers(wallpapers::system());
        m_systemWallpapers->onSelected = [this](const std::string& path) { selectWallpaper(path); };

        m_folderColumn = wallpaperCard->addChild<ColumnLayout>();
        m_folderColumn->setSpacing(metrics::sectionSpacing);
        m_folderColumn->setLayoutHints({.fillWidth = true});

        ColumnLayout* colors = wallpaperCard->addChild<ColumnLayout>();
        colors->setSpacing(metrics::cardSpacing);
        colors->setLayoutHints({.fillWidth = true});
        colors->addChild<Label>(tr("Colors"));
        m_wallpaperColors = colors->addChild<ColorSwatches>();
        m_wallpaperColors->setName("loginmanager:colors");
        m_wallpaperColors->setLayoutHints({.fillWidth = true});
        m_wallpaperColors->onSelected = [this](const std::string& color) { selectWallpaperColor(color); };

        wallpaper->addChild<Footnote>(
                tr("Pictures and wallpapers are copied into the login screen's folder so it can show them."));

        clock->addChild<Footnote>(
                tr("These settings shape the MacShell login screen. They take effect the next time the login "
                   "screen appears."));

        m_changed = m_appearance.changed.connect([this] { updateWallpapers(); });
        m_folderImagesChanged = m_appearance.wallpaperFolderImagesChanged.connect([this](const std::string& folder) {
            for (size_t i = 0; i < m_folders.size(); ++i) {
                if (m_folders[i] == folder)
                    m_folderGrids[i]->setWallpapers(folderWallpapers(folder));
            }
        });
        updateWallpapers();

        syncControls();

        m_clockTimer.setInterval(std::chrono::seconds(1));
        m_clockTimer.onTimeout = [this] {
            if (m_preview)
                m_preview->tick();
        };
        m_clockTimer.start();
    }

private:
    void loadProfile()
    {
        m_profile = LoginProfile {};
        m_profile.name = m_defaultName;
        m_root = cutefish::base::json::Value::object();
        m_wallpaperSource.clear();
        m_wallpaperColor.clear();

        if (m_user.empty()) {
            showError(tr("Could not find the current user."));
            return;
        }
        const std::optional<std::string> text = cutefish::base::file::read(m_path);
        if (!text)
            return;
        const std::optional<cutefish::base::json::Value> parsed = cutefish::base::json::Value::parse(*text);
        if (!parsed || !parsed->isObject()) {
            showError(tr("The login screen settings file could not be read."));
            return;
        }
        m_root = *parsed;
        m_profile.name = jsonString(m_root, "name", m_defaultName);
        m_profile.avatar = jsonString(m_root, "avatar", {});
        m_avatarKeyPresent = m_root["avatar"].isString();
        m_avatarNone = jsonBool(m_root, "avatarNone", false);
        if (m_avatarNone)
            m_profile.avatar.clear();
        m_profile.wallpaper = jsonString(m_root, "wallpaper", {});
        m_wallpaperSource = jsonString(m_root, "wallpaperSource", {});
        m_wallpaperColor = jsonString(m_root, "wallpaperColor", {});
        if (normalizeHexColor(m_wallpaperColor).empty())
            m_wallpaperColor.clear();
        m_profile.use24h = jsonBool(m_root, "use24h", true);
        m_profile.language = jsonString(m_root, "language", "auto");
        if (m_profile.language.empty())
            m_profile.language = "auto";
        if (std::find(m_languageCodes.begin(), m_languageCodes.end(), m_profile.language) == m_languageCodes.end()) {
            m_languageCodes.push_back(m_profile.language);
            m_languageLabels.push_back(m_profile.language);
        }

        const cutefish::base::json::Value& clock = m_root["clock"];
        if (clock.isObject()) {
            const std::string font = jsonString(clock, "f", "rounded");
            m_profile.font = codeIndex(kFontCodes, font) >= 0 ? font : "rounded";
            m_profile.weight = std::clamp(int(std::lround(jsonNumber(clock, "w", 680))), 100, 1000);
            const std::string material = jsonString(clock, "m", "glass");
            m_profile.material = material == "solid" ? "solid" : "glass";
            m_profile.intensity = std::clamp(jsonNumber(clock, "i", 0.6), 0.0, 1.0);
            const std::string tint = normalizeHexColor(jsonString(clock, "c", "#FFFFFF"));
            m_profile.tint = tint.empty() ? "#FFFFFF" : tint;
            const std::string date = jsonString(clock, "d", "long");
            m_profile.date = date == "short" ? "short" : "long";
        }
    }

    // Without a picture of its own the login screen uses the default Cutefish
    // picture: it is copied into the login screen's folder and saved.
    void ensureDefaultPicture()
    {
        std::error_code ec;
        // A login screen without a picture is a choice: keep it, and keep an
        // explicitly empty avatar too (the login screen shows the letter).
        if (m_avatarNone || (m_avatarKeyPresent && m_profile.avatar.empty()))
            return;
        if (!m_profile.avatar.empty() && std::filesystem::exists(m_profile.avatar, ec))
            return;
        const std::string preset = defaultCutefishPicture();
        if (preset.empty())
            return;
        const std::string target = m_dir + "/avatar";
        std::string error;
        if (copyIntoProfile(preset, target, error)) {
            m_profile.avatar = target;
            if (!saveProfile())
                m_profile.avatar = preset;
        } else {
            m_profile.avatar = preset;
        }
    }

    bool saveProfile()
    {
        if (m_user.empty()) {
            showError(tr("Could not find the current user."));
            return false;
        }
        struct stat existing {};
        const bool existed = ::stat(m_path.c_str(), &existing) == 0;
        if (existed && geteuid() != 0 && existing.st_uid != geteuid()) {
            showError(tr("The login screen settings are not writable."));
            return false;
        }

        cutefish::base::json::Value root = m_root.isObject() ? m_root : cutefish::base::json::Value::object();
        root.insert("name", m_profile.name);
        root.insert("avatar", m_profile.avatar);
        root.insert("avatarNone", m_profile.avatar.empty());
        root.insert("wallpaper", m_profile.wallpaper);
        root.insert("wallpaperSource", m_wallpaperSource);
        root.insert("wallpaperColor", m_wallpaperColor);
        root.insert("use24h", m_profile.use24h);
        root.insert("language", m_profile.language);
        cutefish::base::json::Value clock = root["clock"];
        if (!clock.isObject())
            clock = cutefish::base::json::Value::object();
        clock.insert("f", m_profile.font);
        clock.insert("w", m_profile.weight);
        clock.insert("m", m_profile.material);
        clock.insert("i", m_profile.intensity);
        clock.insert("c", m_profile.tint);
        clock.insert("d", m_profile.date);
        root.insert("clock", std::move(clock));

        std::error_code error;
        const bool hadDirectory = std::filesystem::exists(m_dir, error);
        error.clear();
        std::filesystem::create_directories(m_dir, error);
        if (error) {
            showError(tr("Could not save the login screen settings."));
            return false;
        }
        if (!hadDirectory)
            ::chmod(m_dir.c_str(), 0755);

        const std::string text = root.serialize(true) + "\n";
        if (!cutefish::base::file::writeAtomically(m_path, text)) {
            showError(tr("Could not save the login screen settings."));
            return false;
        }
        ::chmod(m_path.c_str(), 0644);
        if (existed && geteuid() == 0)
            ::chown(m_path.c_str(), existing.st_uid, existing.st_gid);
        m_root = std::move(root);
        showError({});
        return true;
    }

    void showError(std::string message)
    {
        const bool shown = !message.empty();
        m_error->setText(std::move(message));
        m_error->setVisible(shown);
    }

    void refreshPreview()
    {
        if (m_preview)
            m_preview->setProfile(m_profile);
    }

    void syncControls()
    {
        if (m_nameField)
            m_nameField->setText(m_profile.name);
        if (m_pictureRow) {
            m_pictureRow->setUserName(m_profile.name);
            m_pictureRow->setPicture(m_profile.avatar);
        }
        if (m_colorField)
            m_colorField->setText(m_profile.tint);
        if (m_use24h)
            m_use24h->setChecked(m_profile.use24h);
        if (m_swatches)
            m_swatches->setSelected(m_profile.tint);
        if (m_languageBox) {
            const auto it = std::find(m_languageCodes.begin(), m_languageCodes.end(), m_profile.language);
            m_languageBox->setCurrentIndex(it == m_languageCodes.end() ? 0 : int(it - m_languageCodes.begin()));
        }
        if (m_fontBox) {
            const int index = codeIndex(kFontCodes, m_profile.font);
            m_fontBox->setCurrentIndex(index < 0 ? 0 : index);
        }
        if (m_materialBox)
            m_materialBox->setCurrentIndex(m_profile.material == "solid" ? 0 : 1);
        if (m_dateBox)
            m_dateBox->setCurrentIndex(m_profile.date == "short" ? 1 : 0);
        if (m_weight)
            m_weight->setValue(m_profile.weight);
        if (m_intensity) {
            m_intensity->setValue(m_profile.intensity);
            updateIntensityLabels();
        }
        updateWallpaperSelection();
        refreshPreview();
    }

    void updateIntensityLabels()
    {
        const bool solid = m_profile.material == "solid";
        m_intensity->setText(solid ? tr("Brightness") : tr("Glass"));
        m_intensity->setCaptions(solid ? tr("Subtle") : tr("Clear"), solid ? tr("Bright") : tr("Frosted"));
    }

    void setName(std::string name)
    {
        name = trim(std::move(name));
        if (name == m_profile.name) {
            m_nameField->setText(name);
            return;
        }
        const LoginProfile previous = m_profile;
        m_profile.name = name;
        if (!saveProfile()) {
            m_profile = previous;
            syncControls();
            return;
        }
        m_nameField->setText(m_profile.name);
        if (m_pictureRow)
            m_pictureRow->setUserName(m_profile.name);
        refreshPreview();
    }

    bool copyIntoProfile(const std::string& source, const std::string& target, std::string& error)
    {
        std::error_code ec;
        std::filesystem::create_directories(m_dir, ec);
        if (ec) {
            error = ec.message();
            return false;
        }
        const std::filesystem::path targetPath(target);
        if (std::filesystem::exists(targetPath, ec) && !ec) {
            ec.clear();
            if (std::filesystem::equivalent(std::filesystem::path(source), targetPath, ec) && !ec)
                return true;
        }
        ec.clear();
        std::filesystem::copy_file(std::filesystem::path(source), targetPath,
                                   std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) {
            error = ec.message();
            return false;
        }
        ::chmod(target.c_str(), 0644);
        return true;
    }

    void choosePicture()
    {
        m_pictureDialog = std::make_unique<PictureChoiceDialog>(
                settingsWindow(), m_profile.avatar,
                [this](const std::string& path) { setAvatar(path); });
        m_pictureDialog->onClosed = [this] { disposeDialog(m_pictureDialog); };
        m_pictureDialog->show();
    }

    void setAvatar(const std::string& source)
    {
        if (source.empty()) {
            // No picture: the login screen shows the single letter of the name.
            const LoginProfile previous = m_profile;
            m_profile.avatar.clear();
            m_avatarNone = true;
            if (!saveProfile()) {
                m_avatarNone = false;
                m_profile = previous;
                syncControls();
                return;
            }
            if (m_pictureRow) {
                m_pictureRow->setUserName(m_profile.name);
                m_pictureRow->setPicture(m_profile.avatar);
            }
            refreshPreview();
            return;
        }
        std::error_code ec;
        if (!std::filesystem::exists(source, ec)
            || !std::filesystem::is_regular_file(source, ec) || ec) {
            showError(tr("Picture file not found."));
            return;
        }
        const std::string target = m_dir + "/avatar";
        if (source != target) {
            std::string error;
            if (!copyIntoProfile(source, target, error)) {
                showError(tr("Could not copy the picture."));
                return;
            }
        }
        const LoginProfile previous = m_profile;
        m_profile.avatar = target;
        m_avatarNone = false;
        if (!saveProfile()) {
            m_profile = previous;
            syncControls();
            return;
        }
        if (m_pictureRow) {
            m_pictureRow->setUserName(m_profile.name);
            m_pictureRow->setPicture(m_profile.avatar);
        }
        refreshPreview();
    }

    // ── Wallpaper: the Wallpaper page's grids, colours and folders ──

    std::vector<std::string> folderWallpapers(const std::string& folder) const
    {
        std::vector<std::string> images = m_appearance.wallpaperFolderImages(folder);
        wallpapers::sortByFileName(images);
        return images;
    }

    void updateWallpapers()
    {
        if (!m_userWallpapers)
            return;
        m_userWallpapers->setWallpapers(m_appearance.userWallpapers());
        const std::vector<std::string> folders = m_appearance.wallpaperFolders();
        if (folders != m_folders) {
            while (!m_folderColumn->children().empty())
                m_folderColumn->takeChild(m_folderColumn->children().back().get());
            m_folderGrids.clear();
            for (const std::string& folder : folders) {
                WallpaperGrid* grid = m_folderColumn->addChild<WallpaperGrid>(wallpapers::folderTitle(folder), "folder");
                grid->setLayoutHints({.fillWidth = true});
                grid->setWallpapers(folderWallpapers(folder));
                grid->onSelected = [this](const std::string& path) { selectWallpaper(path); };
                m_folderGrids.push_back(grid);
            }
            m_folders = folders;
            m_folderColumn->setVisible(!folders.empty());
        }
        updateWallpaperSelection();
    }

    // The library wallpaper the login wallpaper was chosen from, matched by
    // its contents when the profile does not name it.
    std::string wallpaperSourceOf(const std::string& target) const
    {
        std::error_code ec;
        const auto targetSize = std::filesystem::file_size(target, ec);
        if (ec)
            return {};
        std::vector<std::string> candidates = m_appearance.userWallpapers();
        const std::vector<std::string> system = wallpapers::system();
        candidates.insert(candidates.end(), system.begin(), system.end());
        for (const std::string& folder : m_folders) {
            const std::vector<std::string> images = folderWallpapers(folder);
            candidates.insert(candidates.end(), images.begin(), images.end());
        }
        for (const std::string& path : candidates) {
            std::error_code error;
            if (std::filesystem::equivalent(path, target, error) && !error)
                return path;
            error.clear();
            const auto size = std::filesystem::file_size(path, error);
            if (error || size != targetSize)
                continue;
            if (readFileOrEmpty(path) == readFileOrEmpty(target))
                return path;
        }
        return {};
    }

    void updateWallpaperSelection()
    {
        if (!m_userWallpapers)
            return;
        const bool colorSelected = !m_wallpaperColor.empty();
        std::string source = m_wallpaperSource;
        if (source.empty() && !colorSelected && !m_profile.wallpaper.empty())
            source = wallpaperSourceOf(m_profile.wallpaper);
        m_userWallpapers->setCurrent(source, !colorSelected);
        m_systemWallpapers->setCurrent(source, !colorSelected);
        for (WallpaperGrid* grid : m_folderGrids)
            grid->setCurrent(source, !colorSelected);
        m_wallpaperColors->setCurrent(m_wallpaperColor, colorSelected);
    }

    void chooseWallpaperFile()
    {
        m_wallpaperChooser = std::make_unique<FileChooser>(&settingsWindow().window());
        m_wallpaperChooser->setTitle(tr("Choose a wallpaper"));
        m_wallpaperChooser->setFilters({FileChooser::Filter::fromNameFilter(
                // TRANSLATORS: keep the ASCII parentheses and the pattern in them unchanged.
                format(tr("Image files ({patterns})"),
                       {{"patterns", "*.jpg *.jpeg *.png *.webp *.bmp *.tif *.tiff *.avif"}}))});
        m_wallpaperChooser->setCurrentFolder(cutefish::base::paths::userDirectory(cutefish::base::paths::UserDirectory::Pictures));
        m_wallpaperChooser->onAccepted = [this](const std::vector<std::string>& paths, const std::string&) {
            if (!paths.empty())
                selectWallpaper(paths.front());
        };
        m_wallpaperChooser->open();
    }

    // The old login wallpaper, once the new one is saved; only files this
    // page copied into the profile's folder.
    void removeOldWallpaper(const std::string& old, const std::string& target)
    {
        if (old.empty() || old == target || old.rfind(m_dir + "/wallpaper.", 0) != 0)
            return;
        std::error_code error;
        std::filesystem::remove(old, error);
    }

    void selectWallpaper(const std::string& path)
    {
        std::error_code ec;
        if (!std::filesystem::exists(path, ec) || !std::filesystem::is_regular_file(path, ec) || ec) {
            showError(tr("Wallpaper file not found."));
            return;
        }
        std::string extension = std::filesystem::path(path).extension().string();
        if (!extension.empty() && extension[0] == '.')
            extension.erase(0, 1);
        extension = upper(std::move(extension));
        static constexpr std::array<const char*, 7> kImageExtensions = {"JPG", "JPEG", "PNG", "WEBP", "BMP", "GIF", "AVIF"};
        const bool supported = std::any_of(kImageExtensions.begin(), kImageExtensions.end(),
                                           [&extension](const char* item) { return extension == item; });
        if (!supported) {
            showError(tr("Choose a JPG, PNG, WebP, BMP, GIF or AVIF image."));
            return;
        }
        for (char& c : extension)
            c = char(std::tolower(static_cast<unsigned char>(c)));
        const std::string target = m_dir + "/wallpaper." + extension;
        if (path != target) {
            std::string error;
            if (!copyIntoProfile(path, target, error)) {
                showError(tr("Could not copy the wallpaper."));
                return;
            }
        }
        const LoginProfile previous = m_profile;
        const std::string previousSource = m_wallpaperSource;
        const std::string previousColor = m_wallpaperColor;
        const std::string old = m_profile.wallpaper;
        m_profile.wallpaper = target;
        m_wallpaperSource = path;
        m_wallpaperColor.clear();
        if (!saveProfile()) {
            m_profile = previous;
            m_wallpaperSource = previousSource;
            m_wallpaperColor = previousColor;
            syncControls();
            return;
        }
        removeOldWallpaper(old, target);
        updateWallpaperSelection();
        refreshPreview();
    }

    // A plain colour: the greeter shows pictures, so the colour becomes a
    // small solid picture in the login screen's folder.
    void selectWallpaperColor(std::string hex)
    {
        const std::string color = normalizeHexColor(std::move(hex));
        if (color.empty())
            return;
        const uint32_t value = uint32_t(std::stoul(color.substr(1), nullptr, 16));
        Bitmap bitmap(64, 64, Bitmap::Format::Argb32Premultiplied);
        if (bitmap.isNull())
            return;
        bitmap.fill(Color::rgb(value).withAlpha(1).argb());
        const std::optional<std::string> png = bitmap.encodePng();
        if (!png) {
            showError(tr("Could not copy the wallpaper."));
            return;
        }
        std::error_code ec;
        std::filesystem::create_directories(m_dir, ec);
        if (ec) {
            showError(tr("Could not save the login screen settings."));
            return;
        }
        const std::string target = m_dir + "/wallpaper-color.png";
        if (!cutefish::base::file::writeAtomically(target, *png)) {
            showError(tr("Could not copy the wallpaper."));
            return;
        }
        ::chmod(target.c_str(), 0644);
        const LoginProfile previous = m_profile;
        const std::string previousSource = m_wallpaperSource;
        const std::string previousColor = m_wallpaperColor;
        const std::string old = m_profile.wallpaper;
        m_profile.wallpaper = target;
        m_wallpaperSource.clear();
        m_wallpaperColor = color;
        if (!saveProfile()) {
            m_profile = previous;
            m_wallpaperSource = previousSource;
            m_wallpaperColor = previousColor;
            syncControls();
            return;
        }
        removeOldWallpaper(old, target);
        updateWallpaperSelection();
        refreshPreview();
    }

    // ── The other settings ──

    void setUse24h(bool checked)
    {
        if (checked == m_profile.use24h)
            return;
        const LoginProfile previous = m_profile;
        m_profile.use24h = checked;
        if (!saveProfile()) {
            m_profile = previous;
            syncControls();
            return;
        }
        refreshPreview();
    }

    void setLanguage(int index)
    {
        if (index < 0 || index >= int(m_languageCodes.size()))
            return;
        const std::string code = m_languageCodes[size_t(index)];
        if (code == m_profile.language)
            return;
        const LoginProfile previous = m_profile;
        m_profile.language = code;
        if (!saveProfile()) {
            m_profile = previous;
            syncControls();
            return;
        }
        refreshPreview();
    }

    void setFont(int index)
    {
        if (index < 0 || index >= int(kFontCodes.size()))
            return;
        const std::string font = kFontCodes[size_t(index)];
        if (font == m_profile.font)
            return;
        const LoginProfile previous = m_profile;
        m_profile.font = font;
        if (!saveProfile()) {
            m_profile = previous;
            syncControls();
            return;
        }
        refreshPreview();
    }

    void setWeight(double value)
    {
        const int weight = std::clamp(int(std::lround(value)), 100, 1000);
        if (weight == m_profile.weight)
            return;
        const LoginProfile previous = m_profile;
        m_profile.weight = weight;
        if (!saveProfile()) {
            m_profile = previous;
            syncControls();
            return;
        }
        m_weight->setValue(m_profile.weight);
        refreshPreview();
    }

    void setMaterial(int index)
    {
        if (index < 0 || index >= int(kMaterialCodes.size()))
            return;
        const std::string material = kMaterialCodes[size_t(index)];
        if (material == m_profile.material)
            return;
        const LoginProfile previous = m_profile;
        m_profile.material = material;
        if (!saveProfile()) {
            m_profile = previous;
            syncControls();
            return;
        }
        updateIntensityLabels();
        refreshPreview();
    }

    void setIntensity(double value)
    {
        const double intensity = std::clamp(std::round(value * 100) / 100, 0.0, 1.0);
        if (intensity == m_profile.intensity)
            return;
        const LoginProfile previous = m_profile;
        m_profile.intensity = intensity;
        if (!saveProfile()) {
            m_profile = previous;
            syncControls();
            return;
        }
        m_intensity->setValue(m_profile.intensity);
        refreshPreview();
    }

    void setTint(std::string text)
    {
        const std::string color = normalizeHexColor(std::move(text));
        if (color.empty()) {
            showError(tr("Use a color in the form #RRGGBB."));
            m_colorField->setText(m_profile.tint);
            return;
        }
        if (color == m_profile.tint) {
            m_colorField->setText(color);
            return;
        }
        const LoginProfile previous = m_profile;
        m_profile.tint = color;
        if (!saveProfile()) {
            m_profile = previous;
            syncControls();
            return;
        }
        m_swatches->setSelected(m_profile.tint);
        m_colorField->setText(m_profile.tint);
        refreshPreview();
    }

    void setDate(int index)
    {
        if (index < 0 || index >= int(kDateCodes.size()))
            return;
        const std::string date = kDateCodes[size_t(index)];
        if (date == m_profile.date)
            return;
        const LoginProfile previous = m_profile;
        m_profile.date = date;
        if (!saveProfile()) {
            m_profile = previous;
            syncControls();
            return;
        }
        refreshPreview();
    }

    std::string m_user;
    std::string m_defaultName;
    std::string m_dir;
    std::string m_path;
    LoginProfile m_profile;
    cutefish::base::json::Value m_root;
    std::string m_wallpaperSource;
    std::string m_wallpaperColor;
    bool m_avatarKeyPresent = false;
    bool m_avatarNone = false;

    std::vector<std::string> m_languageCodes = {"auto", "en", "ru", "es"};
    std::vector<std::string> m_languageLabels;

    Footnote* m_error = nullptr;
    LoginPreview* m_preview = nullptr;
    PictureRow* m_pictureRow = nullptr;
    TextField* m_nameField = nullptr;
    TextField* m_colorField = nullptr;
    SwitchRow* m_use24h = nullptr;
    RowComboBox* m_languageBox = nullptr;
    RowComboBox* m_fontBox = nullptr;
    RowComboBox* m_materialBox = nullptr;
    RowComboBox* m_dateBox = nullptr;
    SliderRow* m_weight = nullptr;
    SliderRow* m_intensity = nullptr;
    TintSwatches* m_swatches = nullptr;

    cutefish::appearance::Appearance m_appearance;
    cutefish::base::Subscription m_changed;
    cutefish::base::Subscription m_folderImagesChanged;
    WallpaperGrid* m_userWallpapers = nullptr;
    WallpaperGrid* m_systemWallpapers = nullptr;
    ColumnLayout* m_folderColumn = nullptr;
    std::vector<std::string> m_folders;
    std::vector<WallpaperGrid*> m_folderGrids;
    ColorSwatches* m_wallpaperColors = nullptr;
    std::unique_ptr<FileChooser> m_wallpaperChooser;
    std::unique_ptr<PictureChoiceDialog> m_pictureDialog;

    cutefish::base::Timer m_clockTimer;
};

} // namespace

static const PageRegistration registration("loginmanager", [](SettingsWindow& window) -> std::unique_ptr<Page> {
    return std::make_unique<LoginManagerPage>(window);
});

} // namespace settings
