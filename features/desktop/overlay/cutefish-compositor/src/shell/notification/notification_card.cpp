// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/notification/notification_card.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <system_error>

#include "base/event_loop.h"
#include "base/file.h"
#include "base/mime_database.h"
#include "core/main_loop.h"
#include "base/strings.h"
#include "base/url.h"
#include "shell/notification/notification_controls.h"
#include "shell/notification/notification_motion.h"
#include "ui/bitmap.h"
#include "ui/drag.h"
#include "ui/icon.h"
#include "ui/image_view.h"
#include "ui/painter.h"
#include "ui/theme.h"
#include "ui/window.h"
#include "toolkit/compositor_colors.h"

namespace cutefish::shell {

static constexpr const char *kFallbackIcon = "preferences-desktop-notification";
static constexpr int kBodyLines = 4;
static constexpr double kProgressHeight = 6 + 4;
static constexpr double kStartDragDistance = 8;

static double smallFontSize()
{
    return ui::Theme::current().fontPointSize * 0.85 * 4 / 3;
}

static std::string fileIconName(const std::string &path)
{
    const std::string name = std::filesystem::path(path).filename().string();
    const std::string type = base::mime::typeForFileName(name);
    return type.empty() ? std::string("text-x-generic") : base::mime::genericIconName(type);
}

static void appendUtf8(std::string &out, uint32_t code)
{
    if (code < 0x80) {
        out += char(code);
    } else if (code < 0x800) {
        out += char(0xc0 | (code >> 6));
        out += char(0x80 | (code & 0x3f));
    } else if (code < 0x10000) {
        out += char(0xe0 | (code >> 12));
        out += char(0x80 | ((code >> 6) & 0x3f));
        out += char(0x80 | (code & 0x3f));
    } else if (code < 0x110000) {
        out += char(0xf0 | (code >> 18));
        out += char(0x80 | ((code >> 12) & 0x3f));
        out += char(0x80 | ((code >> 6) & 0x3f));
        out += char(0x80 | (code & 0x3f));
    }
}

// Empty when absent.
static std::string attribute(const std::string &tag, const std::string &name)
{
    const std::string lower = base::strings::toAsciiLower(tag);
    size_t at = lower.find(name);
    while (at != std::string::npos) {
        size_t i = at + name.size();
        while (i < tag.size() && tag[i] == ' ')
            ++i;
        if (i < tag.size() && tag[i] == '=' && (at == 0 || !std::isalnum(static_cast<unsigned char>(lower[at - 1])))) {
            ++i;
            while (i < tag.size() && tag[i] == ' ')
                ++i;
            if (i < tag.size() && (tag[i] == '"' || tag[i] == '\'')) {
                const char quote = tag[i];
                const size_t end = tag.find(quote, i + 1);
                return tag.substr(i + 1, end == std::string::npos ? std::string::npos : end - i - 1);
            }
            const size_t end = tag.find_first_of(" \t", i);
            return tag.substr(i, end == std::string::npos ? std::string::npos : end - i);
        }
        at = lower.find(name, at + 1);
    }
    return {};
}

std::vector<ui::Label::Span> styledTextSpans(const std::string &markup, ui::Color linkColor)
{
    std::vector<ui::Label::Span> spans;
    int bold = 0;
    int italic = 0;
    int underline = 0;
    std::vector<std::string> links;
    std::string text;
    const auto flush = [&] {
        if (text.empty())
            return;
        ui::Label::Span span;
        span.text = std::move(text);
        span.weight = bold > 0 ? 700 : 0;
        span.italic = italic > 0;
        span.underline = underline > 0;
        if (!links.empty()) {
            span.color = linkColor;
            span.link = links.back();
        }
        spans.push_back(std::move(span));
        text.clear();
    };

    size_t i = 0;
    while (i < markup.size()) {
        const char c = markup[i];
        if (c == '<') {
            const size_t end = markup.find('>', i);
            if (end == std::string::npos) {
                text += markup.substr(i);
                break;
            }
            std::string tag = markup.substr(i + 1, end - i - 1);
            i = end + 1;
            const bool closing = !tag.empty() && tag[0] == '/';
            if (closing)
                tag.erase(0, 1);
            const size_t nameEnd = tag.find_first_of(" \t\n/");
            const std::string name = base::strings::toAsciiLower(tag.substr(0, nameEnd));
            if (name == "b" || name == "strong") {
                flush();
                bold += closing ? (bold > 0 ? -1 : 0) : 1;
            } else if (name == "i" || name == "em") {
                flush();
                italic += closing ? (italic > 0 ? -1 : 0) : 1;
            } else if (name == "u") {
                flush();
                underline += closing ? (underline > 0 ? -1 : 0) : 1;
            } else if (name == "a") {
                flush();
                if (closing) {
                    if (!links.empty())
                        links.pop_back();
                } else {
                    links.push_back(attribute(tag, "href"));
                }
            } else if (name == "br") {
                text += '\n';
            } else if (name == "p" && !closing && !(spans.empty() && text.empty())) {
                text += '\n';
            }
            continue;
        }
        if (c == '&') {
            const size_t end = markup.find(';', i);
            if (end != std::string::npos && end - i <= 10) {
                const std::string entity = markup.substr(i + 1, end - i - 1);
                bool known = true;
                if (entity == "lt")
                    text += '<';
                else if (entity == "gt")
                    text += '>';
                else if (entity == "amp")
                    text += '&';
                else if (entity == "quot")
                    text += '"';
                else if (entity == "apos")
                    text += '\'';
                else if (entity == "nbsp")
                    appendUtf8(text, 0xa0);
                else if (entity.size() > 1 && entity[0] == '#') {
                    const bool hex = entity[1] == 'x' || entity[1] == 'X';
                    char *last = nullptr;
                    const unsigned long code = std::strtoul(entity.c_str() + (hex ? 2 : 1), &last, hex ? 16 : 10);
                    if (last && *last == '\0' && code > 0)
                        appendUtf8(text, uint32_t(code));
                    else
                        known = false;
                } else {
                    known = false;
                }
                if (known) {
                    i = end + 1;
                    continue;
                }
            }
        }
        text += c;
        ++i;
    }
    flush();
    return spans;
}

class NotificationCard::ActionButton : public ui::View
{
public:
    ActionButton(NotificationCard *card, std::string key, std::string label)
        : m_card(card)
        , m_key(std::move(key))
    {
        m_label = addChild<ui::Label>(std::move(label));
        m_label->setWeight(500);
        m_label->setTextAlignment(ui::Label::TextAlignment::Center);
        m_label->setVerticallyCentered(true);
    }

    bool acceptsPointer() const override { return true; }

protected:
    void pointerEnter() override
    {
        m_hovered = true;
        requestPaint();
    }

    void pointerLeave() override
    {
        m_hovered = false;
        requestPaint();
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
        if (!m_pressed)
            return;
        m_pressed = false;
        requestPaint();
        if (localRect().contains(event.position) && m_card->onActionClicked)
            m_card->onActionClicked(m_key);
    }

    void layout() override
    {
        const double margin = ui::Theme::current().smallSpacing;
        m_label->setGeometry({margin, 0, std::max(0.0, geometry().width - 2 * margin), geometry().height});
    }

    void paint(ui::Painter &painter) override
    {
        const ui::RectF rect = localRect();
        painter.drawRoundedRect(rect, {rect.height / 2, 0, ui::Corners::Circular},
                                m_card->controlTint(m_pressed ? 2 : m_hovered ? 1 : 0));
    }

private:
    NotificationCard *m_card;
    std::string m_key;
    ui::Label *m_label = nullptr;
    bool m_hovered = false;
    bool m_pressed = false;
};

NotificationCard::NotificationCard(ui::Window *window)
    : m_surface(ui::Theme::current().background)
    , m_progress(std::make_unique<Tween>(window, std::chrono::milliseconds(200), outCubic))
{
    setTracksHover(true);

    m_themeIcon = addChild<ui::ThemeIcon>(kFallbackIcon, kIconSize);
    m_fileIcon = addChild<ui::ImageView>();
    m_fileIcon->setFillMode(ui::ImageView::FillMode::PreserveAspectCrop);
    m_fileIcon->setSourceSize({kIconSize, kIconSize});
    m_fileIcon->setCornerRadius(9);
    m_fileIcon->setRendering(ui::ImageView::Rendering::MaskedLayer);
    m_fileIcon->setVisible(false);

    m_appName = addChild<ui::Label>();
    m_appName->setWeight(500);
    m_when = addChild<ui::Label>();
    m_when->setElide(ui::Label::Elide::None);

    m_title = addChild<ui::Label>();
    m_title->setWeight(600);
    m_body = addChild<ui::Label>();
    m_body->setWrap(true);
    m_body->setMaximumLineCount(kBodyLines);
    m_more = addChild<ui::Label>();
    m_more->setWeight(500);

    m_thumbnail = addChild<ui::ImageView>();
    m_thumbnail->setFillMode(ui::ImageView::FillMode::PreserveAspectCrop);
    m_thumbnail->setSourceSize({kThumbnailSize, kThumbnailSize});
    m_thumbnail->setCornerRadius(9);
    m_thumbnail->setRendering(ui::ImageView::Rendering::MaskedLayer);
    m_thumbnail->setVisible(false);
    m_thumbnail->onStatusChanged = [this](ui::ImageView::Status status) {
        const bool failed = status == ui::ImageView::Status::Error;
        m_thumbnailReady = status == ui::ImageView::Status::Ready;
        if (failed != m_thumbnailFailed) {
            m_thumbnailFailed = failed;
            requestLayout();
            heightMayHaveChanged();
        }
        requestPaint();
    };

    m_fileTileIcon = addChild<ui::ThemeIcon>("video-x-generic", kFileTileIconSize);
    m_fileTileIcon->setVisible(false);

    m_close = addChild<ClearButton>(window, ClearButton::Kind::CardClose);
    m_close->setVisible(false);
    m_close->onClicked = [this] {
        if (onCloseClicked)
            onCloseClicked();
    };
    m_close->onWidthChanged = [this] {
        requestLayout();
        if (onCloseChanged)
            onCloseChanged();
    };
    m_close->onArmedChanged = [this] { updateClose(); };
    m_close->onHoverChanged = [this] { scheduleCloseUpdate(); };

    m_progress->onChanged = [this] { requestPaint(); };
    m_progress->snap(0);
}

NotificationCard::~NotificationCard()
{
    *m_alive = false;
}

void NotificationCard::setCloseHost(ui::View *host, ui::PointF origin)
{
    m_closeOrigin = origin;
    if (m_close->parent() != host)
        host->addChild(takeChild(m_close));
    placeClose();
}

void NotificationCard::setCloseOrigin(ui::PointF origin)
{
    if (origin.x == m_closeOrigin.x && origin.y == m_closeOrigin.y)
        return;
    m_closeOrigin = origin;
    placeClose();
}

void NotificationCard::placeClose()
{
    m_close->setGeometry({m_closeOrigin.x - kCloseOverhangX, m_closeOrigin.y - kCloseOverhangY,
                          m_close->currentWidth(), m_close->buttonHeight()});
}

void NotificationCard::setNotification(const Notification &notification)
{
    const Notification previous = m_notification;
    m_notification = notification;

    const std::string &icon = notification.appIcon;
    const bool file = !icon.empty() && icon.front() == '/';
    m_fileIcon->setVisible(file);
    m_themeIcon->setVisible(!file);
    if (file)
        m_fileIcon->setSource(icon);
    else
        m_themeIcon->setIconName(icon.empty() ? kFallbackIcon : icon);

    const std::string &titleText = !notification.summary.empty() ? notification.summary : notification.appName;
    m_title->setText(titleText);
    m_title->setVisible(!titleText.empty());
    m_appName->setText(notification.appName);
    m_appName->setVisible(showsSubtitle());
    updateBody();
    m_body->setVisible(!notification.body.empty());

    if (notification.image != previous.image || !m_thumbnail->isVisible()) {
        m_thumbnailFailed = false;
        m_thumbnailReady = false;
        m_thumbnail->setSource(notification.image);
    }
    const std::vector<std::string> files = dragFiles();
    m_fileTileIcon->setIconName(files.empty() ? "text-x-generic" : fileIconName(files.front()));

    const double fraction = std::clamp(notification.value, 0, 100) / 100.0;
    m_progress->setTarget(fraction, previous.value >= 0 && notification.value >= 0 && m_progress->window());

    const std::vector<Notification::Action> actions = notification.actionList();
    std::vector<std::pair<std::string, std::string>> wanted;
    for (const Notification::Action &action : actions) {
        if (int(wanted.size()) == kMaxActions)
            break;
        wanted.emplace_back(action.key, action.label);
    }
    for (ActionButton *button : m_actions)
        takeChild(button);
    m_actions.clear();
    for (auto &[key, label] : wanted)
        m_actions.push_back(addChild<ActionButton>(this, key, label));
    if (m_close->parent() == this)
        raiseChild(m_close);

    requestLayout();
    requestPaint();
    heightMayHaveChanged();
}

void NotificationCard::setTimeText(const std::string &text)
{
    if (text == m_timeText)
        return;
    m_timeText = text;
    requestLayout();
}

void NotificationCard::setMoreText(const std::string &text)
{
    if (text == m_moreText)
        return;
    m_moreText = text;
    m_more->setText(text);
    requestLayout();
    heightMayHaveChanged();
}

void NotificationCard::setDetailed(bool detailed)
{
    if (detailed == m_detailed)
        return;
    m_detailed = detailed;
    m_body->setMaximumLineCount(detailed ? 1000 : kBodyLines);
    requestLayout();
    heightMayHaveChanged();
}

void NotificationCard::setConfirmClose(bool confirm)
{
    m_close->setConfirm(confirm);
}

void NotificationCard::setSurfaceColor(ui::Color color)
{
    if (color == m_surface)
        return;
    m_surface = color;
    requestPaint();
    m_close->requestPaint();
    for (ActionButton *button : m_actions)
        button->requestPaint();
}

ui::Color NotificationCard::controlTint(int state) const
{
    return inkIsDark(m_surface) ? inkOn(m_surface, 0.14 + state * 0.07) : inkOn(m_surface, 0.06 + state * 0.04);
}

void NotificationCard::disarmUnless(ui::PointF windowPoint)
{
    m_close->disarmUnless(windowPoint);
}

std::vector<ui::RectF> NotificationCard::actionRects() const
{
    std::vector<ui::RectF> rects;
    for (const ActionButton *button : m_actions)
        rects.push_back(button->geometry());
    return rects;
}

ui::Color NotificationCard::secondaryTextColor() const
{
    return ui::color(toolkit::CompositorColor::NotificationSecondaryText);
}

bool NotificationCard::showsSubtitle() const
{
    return m_notification.appIcon.empty() && !m_notification.summary.empty()
            && !m_notification.appName.empty() && m_notification.appName != m_notification.summary;
}

bool NotificationCard::showsThumbnail() const
{
    return !m_notification.image.empty() && !m_thumbnailFailed;
}

bool NotificationCard::showsFileTile() const
{
    return !showsThumbnail() && !dragFiles().empty();
}

std::vector<std::string> NotificationCard::dragFiles() const
{
    std::vector<std::string> files;
    const auto add = [&files](const std::string &file) {
        if (!file.empty() && std::find(files.begin(), files.end(), file) == files.end())
            files.push_back(file);
    };
    for (const std::string &file : m_notification.files)
        add(file);
    add(m_notification.image);
    return files;
}

NotificationCard::Geometry NotificationCard::computeGeometry(double width) const
{
    Geometry g;
    g.textX = kPaddingH + kIconSize + kIconGap;
    g.textWidth = std::max(0.0, width - kPaddingH - g.textX);

    const bool preview = showsThumbnail() || showsFileTile();
    g.thumbnailX = width - kPaddingH - kThumbnailSize;
    g.bodyWidth = std::max(0.0, (preview ? g.thumbnailX - 10.0 : width - kPaddingH) - g.textX);

    double y = kPaddingV;
    bool first = true;
    const auto place = [&](double height, double gap = 2.0) {
        if (!first)
            y += gap;
        first = false;
        const double at = y;
        y += height;
        return at;
    };

    const bool hasTitle = !m_notification.summary.empty() || !m_notification.appName.empty();
    if (hasTitle) {
        g.titleHeight = m_title->sizeHint().height;
        g.titleY = place(g.titleHeight, 0.0);
    }
    if (showsSubtitle())
        g.appNameY = place(m_appName->sizeHint().height, 1.0);
    if (!m_notification.body.empty()) {
        g.bodyHeight = m_body->heightForWidth(g.bodyWidth);
        g.bodyY = place(g.bodyHeight, 2.0);
    }
    if (m_notification.value >= 0)
        g.progressY = place(kProgressHeight, 4.0);
    if (!m_moreText.empty())
        g.moreY = place(m_more->sizeHint().height, 5.0);

    g.thumbnailY = hasTitle ? g.titleY + g.titleHeight + 4.0 : kPaddingV;
    const double textBottom = y;
    const double blockBottom = std::max(textBottom, preview ? g.thumbnailY + kThumbnailSize : 0.0);
    const double blockHeight = blockBottom - kPaddingV;
    g.iconY = blockHeight <= 56.0 ? kPaddingV + std::max(0.0, (blockHeight - kIconSize) / 2.0) : kPaddingV + 2.0;
    g.contentBottom = std::max(blockBottom, kPaddingV + kIconSize);

    if (!m_actions.empty())
        g.actionsY = g.contentBottom + 10.0;
    g.height = g.contentBottom + (m_actions.empty() ? 0.0 : 10.0 + kActionHeight) + kPaddingV;
    return g;
}

double NotificationCard::implicitHeight(double width) const
{
    const double small = smallFontSize();
    m_appName->setFontSize(small);
    m_more->setFontSize(small);
    return computeGeometry(width).height;
}

void NotificationCard::updateBody()
{
    const uint64_t generation = ui::Theme::generation();
    if (m_bodyText == m_notification.body && m_bodyTheme == generation)
        return;
    m_bodyText = m_notification.body;
    m_bodyTheme = generation;
    std::vector<ui::Label::Span> spans = styledTextSpans(m_bodyText, ui::Theme::current().highlight);
    if (spans.size() == 1 && !spans.front().weight && !spans.front().color && !spans.front().italic
        && !spans.front().underline)
        m_body->setText(spans.front().text);
    else
        m_body->setSpans(std::move(spans));
}

void NotificationCard::heightMayHaveChanged()
{
    if (onImplicitHeightChanged)
        onImplicitHeightChanged();
}

void NotificationCard::updateClose()
{
    const bool showClose = isHoveredWithClose() || m_close->isArmed();
    m_close->setVisible(showClose);
    if (!showClose)
        m_close->reset();
    if (onCloseChanged)
        onCloseChanged();
}

bool NotificationCard::isHoveredWithClose() const
{
    return isHovered() || m_close->isHovered();
}

void NotificationCard::scheduleCloseUpdate()
{
    // Moving from the card onto the button drops the card's hover before the
    // button's arrives; settle after both.
    if (isHoveredWithClose()) {
        updateClose();
        if (onHoveredChanged)
            onHoveredChanged();
        return;
    }
    core::mainLoop()->post([this, alive = m_alive] {
        if (!*alive)
            return;
        updateClose();
        if (onHoveredChanged)
            onHoveredChanged();
    });
}

void NotificationCard::hoverChanged()
{
    scheduleCloseUpdate();
}

ui::RectF NotificationCard::thumbnailRect() const
{
    const Geometry g = computeGeometry(geometry().width);
    return {g.thumbnailX, g.thumbnailY, kThumbnailSize, kThumbnailSize};
}

void NotificationCard::pointerPress(const ui::PointerEvent &event)
{
    m_pressed = event.button == ui::MouseButton::Left;
    m_dragArmed = false;
    if (!m_pressed || !(showsThumbnail() || showsFileTile()) || !thumbnailRect().contains(event.position))
        return;
    std::error_code error;
    const std::vector<std::string> files = dragFiles();
    const bool hasFile = std::any_of(files.begin(), files.end(), [&error](const std::string &file) {
        return std::filesystem::is_regular_file(file, error);
    });
    if (!hasFile)
        return;
    m_pressPoint = event.position;
    m_dragArmed = true;
}

void NotificationCard::pointerMove(const ui::PointerEvent &event)
{
    if (!m_pressed || !m_dragArmed || m_dragging)
        return;
    const double dx = event.position.x - m_pressPoint.x;
    const double dy = event.position.y - m_pressPoint.y;
    if (dx * dx + dy * dy < kStartDragDistance * kStartDragDistance)
        return;
    m_dragArmed = false;
    startFileDrag();
}

void NotificationCard::startFileDrag()
{
    std::vector<std::string> files;
    for (const std::string &file : dragFiles()) {
        std::error_code error;
        if (std::filesystem::is_regular_file(file, error))
            files.push_back(file);
    }
    if (files.empty())
        return;

    const std::string &first = files.front();
    const std::string mime = base::mime::typeForFileName(std::filesystem::path(first).filename().string());
    const bool image = mime.starts_with("image/");
    ui::DragSource source;
    // Drop and other file targets take the files as URIs. A single image also
    // offers its own type, as image/png did for screenshots, for targets that
    // only understand image data. Other files are not read into memory for a
    // byte fallback: a recording can be very large.
    source.mimeTypes.push_back("text/uri-list");
    if (files.size() == 1 && image && mime != "text/uri-list")
        source.mimeTypes.push_back(mime);
    source.actions = ui::CopyAction;
    source.data = [files, mime, image](const std::string &mimeType) -> std::string {
        if (mimeType == "text/uri-list") {
            std::string list;
            for (const std::string &file : files)
                list += base::url::fromLocalFile(file) + "\r\n";
            return list;
        }
        if (files.size() == 1 && image && mimeType == mime) {
            if (const auto bytes = base::file::read(files.front()))
                return *bytes;
        }
        return {};
    };
    const double scale = window() && window()->scale() > 0 ? window()->scale() : 1.0;
    const int pixels = std::max(1, int(std::lround(kThumbnailSize * scale)));
    source.iconScale = scale;
    if (mime.starts_with("image/"))
        source.icon = ui::Bitmap::decodeFile(first, base::Size(pixels, pixels), ui::Bitmap::Scaling::Cover);
    if (source.icon.isNull())
        source.icon = ui::themeIconBitmap(fileIconName(first), int(kThumbnailSize), scale);
    const double width = source.icon.isNull() ? kThumbnailSize : double(source.icon.width()) / scale;
    const double height = source.icon.isNull() ? kThumbnailSize : double(source.icon.height()) / scale;
    source.hotSpot = {width / 2, height / 2};
    m_dragging = true;
    m_pressed = false;
    std::shared_ptr<bool> alive = m_alive;
    source.onFinished = [this, alive](ui::DropAction) {
        if (!*alive)
            return;
        m_dragArmed = false;
        m_dragging = false;
        m_pressed = false;
        requestPaint();
    };
    if (!startDrag(std::move(source))) {
        m_dragging = false;
        m_pressed = false;
        requestPaint();
    }
}

void NotificationCard::pointerRelease(const ui::PointerEvent &event)
{
    m_dragArmed = false;
    if (!m_pressed)
        return;
    m_pressed = false;
    if (!localRect().contains(event.position))
        return;
    if (m_body->isVisible()) {
        const ui::RectF body = m_body->geometry();
        const std::string link = m_body->linkAt({event.position.x - body.x, event.position.y - body.y});
        if (!link.empty()) {
            if (onLinkClicked)
                onLinkClicked(link);
            return;
        }
    }
    if (onClicked)
        onClicked();
}

void NotificationCard::layout()
{
    const double small = smallFontSize();
    const ui::Color secondary = secondaryTextColor();
    m_appName->setFontSize(small);
    m_appName->setColor(secondary);
    m_when->setFontSize(small);
    m_when->setColor(secondary);
    m_more->setFontSize(small);
    m_more->setColor(secondary);
    updateBody();

    const double width = geometry().width;
    const Geometry g = computeGeometry(width);

    placeClose();
    m_themeIcon->setGeometry({kPaddingH, g.iconY, kIconSize, kIconSize});
    m_fileIcon->setGeometry({kPaddingH, g.iconY, kIconSize, kIconSize});

    m_when->setText(m_timeText);
    const ui::SizeF when = m_when->sizeHint();
    m_when->setVisible(!m_timeText.empty());

    if (g.titleY >= 0) {
        const double trailingRight = !m_timeText.empty() ? width - kPaddingH - when.width - 8.0 : width - kPaddingH;
        const double titleWidth = std::max(0.0, trailingRight - g.textX);
        m_title->setGeometry({g.textX, g.titleY, titleWidth, g.titleHeight});
        if (!m_timeText.empty()) {
            m_when->setGeometry({width - kPaddingH - when.width,
                                 g.titleY + m_title->baselineOffset() - m_when->baselineOffset(),
                                 when.width, when.height});
        }
    }
    m_appName->setVisible(g.appNameY >= 0);
    if (g.appNameY >= 0)
        m_appName->setGeometry({g.textX, g.appNameY, g.bodyWidth, m_appName->sizeHint().height});
    if (g.bodyY >= 0)
        m_body->setGeometry({g.textX, g.bodyY, g.bodyWidth, g.bodyHeight});
    m_more->setVisible(g.moreY >= 0);
    if (g.moreY >= 0)
        m_more->setGeometry({g.textX, g.moreY, g.textWidth, m_more->sizeHint().height});

    m_thumbnail->setVisible(showsThumbnail());
    m_thumbnail->setGeometry({g.thumbnailX, g.thumbnailY, kThumbnailSize, kThumbnailSize});
    m_fileTileIcon->setVisible(showsFileTile());
    m_fileTileIcon->setGeometry({g.thumbnailX + (kThumbnailSize - kFileTileIconSize) / 2,
                                 g.thumbnailY + (kThumbnailSize - kFileTileIconSize) / 2,
                                 kFileTileIconSize, kFileTileIconSize});

    if (!m_actions.empty()) {
        const double rowWidth = width - kPaddingH * 2;
        const double count = double(m_actions.size());
        const double buttonWidth = (rowWidth - kActionSpacing * (count - 1)) / count;
        for (size_t i = 0; i < m_actions.size(); ++i) {
            m_actions[i]->setGeometry({kPaddingH + double(i) * (buttonWidth + kActionSpacing), g.actionsY,
                                       buttonWidth, kActionHeight});
        }
    }

    if (g.height != m_lastHeight) {
        m_lastHeight = g.height;
        heightMayHaveChanged();
    }
}

void NotificationCard::paint(ui::Painter &painter)
{
    const Geometry g = computeGeometry(geometry().width);

    if (showsFileTile() || (showsThumbnail() && !m_thumbnailReady)) {
        painter.drawRoundedRect({g.thumbnailX, g.thumbnailY, kThumbnailSize, kThumbnailSize},
                                {9, 0, ui::Corners::Circular}, controlTint(0));
    }

    if (g.progressY >= 0) {
        const ui::RectF track {g.textX, g.progressY + kProgressHeight - 4, g.bodyWidth, 4};
        painter.drawSmoothRectangle(track, 2, controlTint(0));
        const double fill = track.width * m_progress->value();
        if (fill > 0)
            painter.drawSmoothRectangle({track.x, track.y, fill, track.height}, 2, ui::Theme::current().highlight);
    }
}

} // namespace cutefish::shell
