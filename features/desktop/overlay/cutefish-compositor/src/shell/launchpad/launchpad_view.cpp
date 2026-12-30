// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/launchpad/launchpad_view.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <functional>
#include <map>
#include <set>
#include <sys/stat.h>
#include <utility>
#include <vector>

#include "base/desktop_entry.h"
#include "base/file.h"
#include "base/i18n.h"
#include "base/process.h"
#include "core/main_loop.h"
#include "shell/common/app_launcher.h"
#include "shell/common/application_badges.h"
#include "shell/common/file_theme_icon.h"
#include "shell/shell_data.h"
#include "shell/shell_host.h"
#include "shell/shell_window.h"
#include "shell/launchpad/launchpad.h"
#include "shell/launchpad/launchpad_cell.h"
#include "shell/launchpad/launchpad_folder_view.h"
#include "shell/launchpad/launchpad_page_indicator.h"
#include "shell/launchpad/launchpad_search_field.h"
#include "shell/launchpad/launchpad_wallpaper.h"
#include "ui/application.h"
#include "ui/drag.h"
#include "ui/embedded_window.h"
#include "ui/header_button.h"
#include "ui/icon.h"
#include "ui/keys.h"
#include "ui/label.h"
#include "ui/menu.h"
#include "ui/painter.h"
#include "ui/theme.h"
#include "ui/window.h"

namespace cutefish::shell {

using Clock = std::chrono::steady_clock;
using cutefish::i18n::tr;

static const ui::Color kWhite {255, 255, 255, 255};
static constexpr std::chrono::milliseconds kSlideDuration {300};
static constexpr std::chrono::milliseconds kSettleDuration {270};
static constexpr double kFlickThreshold = 10;
static constexpr double kFlickVelocity = 400;

static int jsRound(double value)
{
    return int(std::floor(value + 0.5));
}

static bool containsPoint(const ui::RectF &rect, const ui::PointF &point)
{
    return point.x >= rect.x && point.y >= rect.y && point.x < rect.x + rect.width
            && point.y < rect.y + rect.height;
}

static double jiggleFor(const std::string &id, double phase)
{
    const double offset = double(std::hash<std::string> {}(id) % 628) / 100.0;
    return std::sin(phase + offset) * 2.0;
}

// A half pixel rounds up and to the left.
static double centred(double start, double extent, double size)
{
    return start + jsRound(extent / 2 - jsRound(size / 2));
}

static int64_t badgeCount(const ApplicationBadges &badges, const LaunchpadModel &model, const std::string &id)
{
    if (!LaunchpadItem::isFolderId(id))
        return badges.count(id);
    int64_t count = 0;
    if (const LaunchpadItem *folder = model.item(id)) {
        for (const LaunchpadItem &child : folder->children)
            count += badges.count(child.id);
    }
    return count;
}

static std::string newFolderName(const LaunchpadModel &model)
{
    std::set<std::string> names;
    for (const LaunchpadItem &item : model.allItems()) {
        if (item.isFolder())
            names.insert(item.name);
    }
    const std::string base = tr("New Folder");
    std::string name = base;
    for (int number = 2; names.count(name); ++number)
        name = base + ' ' + std::to_string(number);
    return name;
}

enum InfoRow {
    kInfoType = 0,
    kInfoPackage,
    kInfoVersion,
    kInfoSource,
    kInfoInstalled,
    kInfoSize,
    kInfoLocation,
    kInfoRowCount,
};

static std::string trimmed(std::string text)
{
    const auto notSpace = [](unsigned char c) { return !std::isspace(c); };
    text.erase(text.begin(), std::find_if(text.begin(), text.end(), notSpace));
    text.erase(std::find_if(text.rbegin(), text.rend(), notSpace).base(), text.end());
    return text;
}

static std::map<std::string, std::string> parseColonFields(const std::string &text)
{
    std::map<std::string, std::string> fields;
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos)
            end = text.size();
        const std::string line = text.substr(start, end - start);
        start = end + 1;
        const size_t colon = line.find(':');
        if (colon == std::string::npos || colon == 0)
            continue;
        const std::string key = trimmed(line.substr(0, colon));
        if (key.empty())
            continue;
        fields[key] = trimmed(line.substr(colon + 1));
    }
    return fields;
}

static std::map<std::string, std::string> parseDesktopKeys(const std::string &path)
{
    std::map<std::string, std::string> keys;
    if (path.empty())
        return keys;
    const auto contents = base::file::read(path);
    if (!contents)
        return keys;
    bool inMain = false;
    const std::string &text = *contents;
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos)
            end = text.size();
        const std::string line = trimmed(text.substr(start, end - start));
        start = end + 1;
        if (line.empty() || line[0] == '#')
            continue;
        if (line.front() == '[') {
            inMain = line == "[Desktop Entry]";
            continue;
        }
        if (!inMain)
            continue;
        const size_t equals = line.find('=');
        if (equals == std::string::npos)
            continue;
        keys[trimmed(line.substr(0, equals))] = trimmed(line.substr(equals + 1));
    }
    return keys;
}

static std::string formatFileTime(const std::string &path)
{
    struct stat st {};
    if (path.empty() || ::stat(path.c_str(), &st) != 0)
        return {};
    std::tm tm {};
    localtime_r(&st.st_mtim.tv_sec, &tm);
    char buffer[64];
    std::strftime(buffer, sizeof(buffer), "%a %d %b %Y %H:%M", &tm);
    return buffer;
}

static std::string desktopStem(const std::string &path)
{
    std::string name = path;
    const size_t slash = name.find_last_of('/');
    if (slash != std::string::npos)
        name = name.substr(slash + 1);
    const std::string suffix = ".desktop";
    if (name.size() > suffix.size()
        && name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0)
        name.resize(name.size() - suffix.size());
    return name;
}

static std::string execCandidate(const std::vector<std::string> &command)
{
    for (const std::string &token : command) {
        if (token.empty() || token[0] == '-' || token.find('=') != std::string::npos)
            continue;
        std::string base = token;
        const size_t slash = base.find_last_of('/');
        if (slash != std::string::npos)
            base = base.substr(slash + 1);
        if (base == "env" || base == "sh" || base == "bash" || base == "dash" || base == "flatpak"
            || base == "snap" || base == "xdg-open" || base == "nohup" || base == "setsid"
            || base == "command")
            continue;
        return token;
    }
    return {};
}

static std::string flatpakInstallPath(const std::string &desktopPath, const std::string &appId)
{
    if (desktopPath.rfind("/var/lib/flatpak", 0) == 0)
        return "/var/lib/flatpak/app/" + appId + "/current/active";
    const char *home = std::getenv("HOME");
    if (home && desktopPath.rfind(std::string(home) + "/.local/share/flatpak", 0) == 0)
        return std::string(home) + "/.local/share/flatpak/app/" + appId + "/current/active";
    return desktopPath;
}

class LaunchpadView::Page final : public ui::View
{
public:
    Page() { setName("launchpad-page"); }
};

class LaunchpadView::Pages final : public ui::View
{
public:
    explicit Pages(LaunchpadView *view)
        : m_view(view)
    {
        setName("launchpad-pages");
    }

    bool acceptsPointer() const override { return true; }

protected:
    void pointerPress(const ui::PointerEvent &event) override
    {
        if (event.button == ui::MouseButton::Left)
            m_view->backgroundPressed(mapToWindow(event.position));
    }
    void pointerMove(const ui::PointerEvent &event) override
    {
        m_view->backgroundMoved(mapToWindow(event.position));
    }
    void pointerRelease(const ui::PointerEvent &event) override
    {
        if (event.button == ui::MouseButton::Left)
            m_view->backgroundReleased(mapToWindow(event.position));
    }

private:
    LaunchpadView *m_view;
};

class LaunchpadEditButton final : public ui::View
{
public:
    static constexpr double kHeight = 36;

    LaunchpadEditButton()
    {
        setName("launchpad-edit-button");
        m_label = addChild<ui::Label>();
        m_label->setColor(kWhite);
        m_label->setTextAlignment(ui::Label::TextAlignment::Center);
        retranslate();
        setVisible(false);
    }

    std::function<void()> onClicked;

    void retranslate()
    {
        m_label->setText(tr("Bulk Delete"));
        requestLayout();
    }

    double preferredWidth() const { return std::max(128.0, m_label->sizeHint().width + 32); }

    bool acceptsPointer() const override { return true; }

protected:
    void layout() override
    {
        const ui::SizeF hint = m_label->sizeHint();
        m_label->setGeometry({14, (geometry().height - hint.height) / 2, geometry().width - 28, hint.height});
    }

    void paint(ui::Painter &painter) override
    {
        const ui::Color fill = m_pressed ? ui::Color {255, 255, 255, 68} : ui::Color {255, 255, 255, 36};
        painter.drawSmoothRectangle(localRect().adjusted(0.5, 0.5, -0.5, -0.5), geometry().height / 2, fill, 1,
                                    ui::Color {255, 255, 255, 85});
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

class LaunchpadSelectionBar final : public ui::View
{
public:
    static constexpr double kHeight = 54;

    LaunchpadSelectionBar()
    {
        setName("launchpad-selection-bar");
        m_infoLabel = addChild<ui::Label>();
        m_infoLabel->setColor(kWhite);
        m_infoLabel->setTextAlignment(ui::Label::TextAlignment::Center);
        m_deleteLabel = addChild<ui::Label>();
        m_deleteLabel->setColor(kWhite);
        m_deleteLabel->setTextAlignment(ui::Label::TextAlignment::Center);
        retranslate();
        setVisible(false);
    }

    std::function<void()> onCancel;
    std::function<void()> onInfo;
    std::function<void()> onDelete;

    void setSelectedCount(size_t count)
    {
        if (m_count == count)
            return;
        m_count = count;
        updateLabel();
        requestPaint();
    }

    void retranslate()
    {
        updateLabel();
        requestLayout();
    }

    bool acceptsPointer() const override { return true; }

protected:
    ui::RectF cancelRect() const { return {6, (geometry().height - 44) / 2, 44, 44}; }
    ui::RectF deleteRect() const
    {
        return {geometry().width - 118, (geometry().height - 44) / 2, 112, 44};
    }
    ui::RectF infoRect() const
    {
        return {deleteRect().x - 8 - 82, (geometry().height - 44) / 2, 82, 44};
    }

    void updateLabel()
    {
        if (!m_deleteLabel || !m_infoLabel)
            return;
        m_infoLabel->setText(tr("Info"));
        m_infoLabel->setColor(ui::Color {255, 255, 255, m_count == 1 ? uint8_t(255) : uint8_t(130)});
        std::string text = tr("Delete");
        if (m_count > 0)
            text += " (" + std::to_string(m_count) + ")";
        m_deleteLabel->setText(text);
        m_deleteLabel->setColor(ui::Color {255, 255, 255, m_count > 0 ? uint8_t(255) : uint8_t(130)});
        requestLayout();
    }

    void layout() override
    {
        const ui::RectF pill = deleteRect();
        const ui::SizeF hint = m_deleteLabel->sizeHint();
        m_deleteLabel->setGeometry({pill.x + 8, pill.y + (pill.height - hint.height) / 2, pill.width - 16,
                                     hint.height});
        const ui::RectF info = infoRect();
        const ui::SizeF infoHint = m_infoLabel->sizeHint();
        m_infoLabel->setGeometry({info.x + 6, info.y + (info.height - infoHint.height) / 2, info.width - 12,
                                   infoHint.height});
    }

    void paint(ui::Painter &painter) override
    {
        const double scale = painter.scale();
        const ui::RectF cancel = cancelRect();
        painter.drawSmoothRectangle(cancel, cancel.width / 2, ui::Color {255, 255, 255, 30}, 1,
                                    ui::Color {255, 255, 255, 95});
        const double cx = cancel.x + cancel.width / 2;
        const double cy = cancel.y + cancel.height / 2;
        const double arm = 8;
        painter.drawLine({cx - arm, cy - arm}, {cx + arm, cy + arm}, kWhite, 2.2 * scale);
        painter.drawLine({cx + arm, cy - arm}, {cx - arm, cy + arm}, kWhite, 2.2 * scale);
        const ui::RectF info = infoRect();
        painter.drawSmoothRectangle(info, info.height / 2,
                                    ui::Color {255, 255, 255, m_count == 1 ? uint8_t(40) : uint8_t(18)}, 1,
                                    ui::Color {255, 255, 255, m_count == 1 ? uint8_t(120) : uint8_t(45)});
        const ui::RectF pill = deleteRect();
        painter.drawSmoothRectangle(pill, pill.height / 2,
                                    ui::Color {255, 59, 48, m_count > 0 ? uint8_t(255) : uint8_t(105)});
    }

    void pointerPress(const ui::PointerEvent &event) override
    {
        if (event.button != ui::MouseButton::Left)
            return;
        if (containsPoint(cancelRect(), event.position))
            m_action = 1;
        else if (containsPoint(infoRect(), event.position) && m_count == 1)
            m_action = 2;
        else if (containsPoint(deleteRect(), event.position) && m_count > 0)
            m_action = 3;
        else
            m_action = 0;
    }

    void pointerRelease(const ui::PointerEvent &event) override
    {
        const int action = std::exchange(m_action, 0);
        if (event.button != ui::MouseButton::Left || action == 0)
            return;
        if (action == 1 && containsPoint(cancelRect(), event.position) && onCancel)
            onCancel();
        else if (action == 2 && m_count == 1 && containsPoint(infoRect(), event.position) && onInfo)
            onInfo();
        else if (action == 3 && m_count > 0 && containsPoint(deleteRect(), event.position) && onDelete)
            onDelete();
    }

private:
    ui::Label *m_infoLabel = nullptr;
    ui::Label *m_deleteLabel = nullptr;
    size_t m_count = 0;
    int m_action = 0;
};

class LaunchpadConfirmOverlay final : public ui::View
{
public:
    LaunchpadConfirmOverlay()
    {
        setName("launchpad-confirm");
        m_title = addChild<ui::Label>();
        m_title->setColor(kWhite);
        m_title->setWrap(true);
        m_title->setMaximumLineCount(3);
        m_title->setTextAlignment(ui::Label::TextAlignment::Center);
        m_message = addChild<ui::Label>();
        m_message->setColor(ui::Color {255, 255, 255, 205});
        m_message->setWrap(true);
        m_message->setMaximumLineCount(7);
        m_message->setTextAlignment(ui::Label::TextAlignment::Center);
        m_cancelLabel = addChild<ui::Label>();
        m_cancelLabel->setColor(kWhite);
        m_cancelLabel->setTextAlignment(ui::Label::TextAlignment::Center);
        m_deleteLabel = addChild<ui::Label>();
        m_deleteLabel->setColor(kWhite);
        m_deleteLabel->setTextAlignment(ui::Label::TextAlignment::Center);
        retranslate();
        setVisible(false);
    }

    std::function<void()> onCancel;
    std::function<void()> onDelete;

    void retranslate()
    {
        m_cancelLabel->setText(tr("Cancel"));
        m_deleteLabel->setText(tr("Delete"));
        requestLayout();
    }

    void showMessage(std::string title, std::string message)
    {
        m_title->setText(std::move(title));
        m_message->setText(std::move(message));
        setVisible(true);
        if (geometry().width > 0)
            layout();
        requestLayout();
    }

    bool acceptsPointer() const override { return true; }

protected:
    int hitAction(ui::PointF point) const
    {
        if (containsPoint(m_cancelRect, point))
            return 1;
        if (containsPoint(m_deleteRect, point))
            return 2;
        if (!containsPoint(m_card, point))
            return 3;
        return 0;
    }

    void layout() override
    {
        const double width = geometry().width;
        const double height = geometry().height;
        const double cardWidth = std::clamp(std::min(380.0, width - 36), 240.0, 420.0);
        const double contentWidth = cardWidth - 48;
        const double titleHeight = m_title->heightForWidth(contentWidth);
        const double messageHeight = m_message->heightForWidth(contentWidth);
        const double buttonWidth = (contentWidth - 12) / 2;
        const double cardHeight = 24 + titleHeight + 10 + messageHeight + 24 + 44 + 24;
        const double x = std::floor((width - cardWidth) / 2);
        const double y = std::max(12.0, std::floor((height - cardHeight) / 2));
        m_card = {x, y, cardWidth, cardHeight};
        m_title->setGeometry({x + 24, y + 24, contentWidth, titleHeight});
        m_message->setGeometry({x + 24, y + 24 + titleHeight + 10, contentWidth, messageHeight});
        m_cancelRect = {x + 24, y + 24 + titleHeight + 10 + messageHeight + 24, buttonWidth, 44};
        m_deleteRect = {m_cancelRect.x + buttonWidth + 12, m_cancelRect.y, buttonWidth, 44};
        centreLabel(m_cancelLabel, m_cancelRect);
        centreLabel(m_deleteLabel, m_deleteRect);
    }

    void paint(ui::Painter &painter) override
    {
        painter.fillRect(localRect(), ui::Color {0, 0, 0, 130});
        painter.drawSmoothRectangle(m_card, 20, ui::Color {34, 34, 36, 245}, 1, ui::Color {255, 255, 255, 36});
        painter.drawSmoothRectangle(m_cancelRect, 12, ui::Color {255, 255, 255, 32}, 1,
                                    ui::Color {255, 255, 255, 48});
        painter.drawSmoothRectangle(m_deleteRect, 12, ui::Color {255, 59, 48, 255});
    }

    void pointerPress(const ui::PointerEvent &event) override
    {
        if (event.button != ui::MouseButton::Left)
            return;
        m_action = hitAction(event.position);
    }

    void pointerRelease(const ui::PointerEvent &event) override
    {
        const int action = std::exchange(m_action, 0);
        if (event.button != ui::MouseButton::Left || action == 0)
            return;
        if (hitAction(event.position) != action)
            return;
        if (action == 1 || action == 3) {
            if (onCancel)
                onCancel();
        } else if (action == 2) {
            if (onDelete)
                onDelete();
        }
    }

private:
    static void centreLabel(ui::Label *label, const ui::RectF &rect)
    {
        const ui::SizeF hint = label->sizeHint();
        label->setGeometry({rect.x + 8, rect.y + (rect.height - hint.height) / 2, rect.width - 16, hint.height});
    }

    ui::Label *m_title = nullptr;
    ui::Label *m_message = nullptr;
    ui::Label *m_cancelLabel = nullptr;
    ui::Label *m_deleteLabel = nullptr;
    ui::RectF m_card;
    ui::RectF m_cancelRect;
    ui::RectF m_deleteRect;
    int m_action = 0;
};

// The app info card floats on the same frosted glass as the file manager's
// Quick Look card ("Schreibtisch"): a glass lens that blurs the launchpad
// behind it, a faint tint and a hairline outline, with the round glass close
// button of Cutefish windows. The card lives in its own popup window (made in
// LaunchpadView) so the compositor can blur the launchpad through it;
// asynchronous lookups fill the rows in.
static constexpr double kCardRadius = 18;
static constexpr double kCardWidth = 440;
static constexpr double kMinCardWidth = 260;
static constexpr double kPad = 28;
static constexpr double kHeaderTop = 26;
static constexpr double kIconSize = 64;
static constexpr double kColumnGap = 14;
static constexpr double kRowGap = 10;
static constexpr double kDividerGap = 18;
static constexpr double kBottomPad = 26;
static constexpr double kCloseSize = 30;

class LaunchpadInfoCard final : public ui::View
{
public:
    LaunchpadInfoCard()
    {
        setName("launchpad-info");
        m_icon = addChild<FileThemeIcon>(std::string(), kIconSize);
        m_name = addChild<ui::Label>();
        m_name->setFontSize(17);
        m_name->setWeight(600);
        m_name->setWrap(true);
        m_name->setMaximumLineCount(3);
        for (int i = 0; i < kInfoRowCount; ++i) {
            m_rowLabels[i] = addChild<ui::Label>();
            m_rowLabels[i]->setFontSize(13);
            m_rowLabels[i]->setTextAlignment(ui::Label::TextAlignment::Right);
            m_rowValues[i] = addChild<ui::Label>();
            m_rowValues[i]->setFontSize(13);
            if (i == kInfoLocation) {
                m_rowValues[i]->setWrap(true);
                m_rowValues[i]->setWrapAnywhere(true);
            }
        }
        m_close = addChild<ui::HeaderButton>("close", kCloseSize);
        m_close->setWindowControl(true);
        m_close->onClicked = [this] {
            if (onClose)
                onClose();
        };
        applyTheme();
        retranslate();
    }

    std::function<void()> onClose;
    // The card wants another size for its content.
    std::function<void()> onSizeChanged;
    // The system switched between light and dark: the window's glass follows.
    std::function<void()> onThemeChanged;

    void reset(const std::string &name, const std::string &icon, const std::string &loading)
    {
        m_name->setText(name);
        if (m_icon->iconName() != icon)
            m_icon->setIconName(icon);
        for (int i = 0; i < kInfoRowCount; ++i) {
            m_rowValues[i]->setText(loading);
            m_rowValues[i]->setVisible(true);
            m_rowLabels[i]->setVisible(true);
        }
        applyTheme();
        requestLayout();
        if (onSizeChanged)
            onSizeChanged();
    }

    void setValue(int row, const std::string &value)
    {
        if (row < 0 || row >= kInfoRowCount)
            return;
        m_rowValues[row]->setText(value);
        const bool shown = !value.empty();
        m_rowValues[row]->setVisible(shown);
        m_rowLabels[row]->setVisible(shown);
        requestLayout();
        if (onSizeChanged)
            onSizeChanged();
    }

    void retranslate()
    {
        const char *labels[kInfoRowCount] = {
            tr("Type:"), tr("Package:"), tr("Version:"), tr("Source:"),
            tr("Installed:"), tr("Size:"), tr("Location:"),
        };
        for (int i = 0; i < kInfoRowCount; ++i)
            m_rowLabels[i]->setText(labels[i]);
        requestLayout();
    }

    // The size the card wants within `maxWidth` x `maxHeight`; the popup
    // window takes it, so the glass hugs the content like Quick Look's card.
    ui::SizeF preferredSize(double maxWidth, double maxHeight)
    {
        const double width = std::clamp(std::min(kCardWidth, maxWidth - 40), kMinCardWidth, kCardWidth);
        const double contentWidth = width - 2 * kPad;
        double labelWidth = 64;
        for (int i = 0; i < kInfoRowCount; ++i) {
            if (m_rowLabels[i]->isVisible())
                labelWidth = std::max(labelWidth, std::ceil(m_rowLabels[i]->sizeHint().width));
        }
        m_labelWidth = labelWidth;
        m_valueWidth = std::max(80.0, contentWidth - labelWidth - kColumnGap);
        // Keep the app name clear of the close button in the top right corner.
        m_nameWidth = std::max(60.0, m_valueWidth - 46);
        double rowsHeight = 0;
        int visibleRows = 0;
        for (int i = 0; i < kInfoRowCount; ++i) {
            if (!m_rowLabels[i]->isVisible() || !m_rowValues[i]->isVisible())
                continue;
            const double valueHeight = m_rowValues[i]->heightForWidth(m_valueWidth);
            const double rowHeight = std::max({16.0, m_rowLabels[i]->sizeHint().height, valueHeight});
            if (visibleRows > 0)
                rowsHeight += kRowGap;
            rowsHeight += rowHeight;
            ++visibleRows;
        }
        const double headerHeight = std::max(kIconSize, m_name->heightForWidth(m_nameWidth));
        double height = kHeaderTop + headerHeight + kDividerGap + rowsHeight + kBottomPad;
        if (height > maxHeight - 24)
            height = std::max(140.0, maxHeight - 24);
        return {width, height};
    }

    bool acceptsPointer() const override { return true; }

protected:
    // The labels follow the system light and dark mode; the glass of the
    // window follows through onThemeChanged.
    void applyTheme()
    {
        m_themeGeneration = ui::Theme::generation();
        const ui::Theme &theme = ui::Theme::current();
        const ui::Color text = theme.darkMode ? ui::Color {244, 244, 246, 255} : ui::Color {28, 28, 30, 255};
        const ui::Color secondary = theme.darkMode ? ui::Color {166, 166, 172, 255} : ui::Color {112, 112, 118, 255};
        m_name->setColor(text);
        for (int i = 0; i < kInfoRowCount; ++i) {
            m_rowLabels[i]->setColor(secondary);
            m_rowValues[i]->setColor(text);
        }
    }

    void layout() override
    {
        const double width = geometry().width;
        const double contentX = kPad;
        const double headerHeight = std::max(kIconSize, m_name->heightForWidth(m_nameWidth));
        m_close->setGeometry({width - 16 - kCloseSize, 16, kCloseSize, kCloseSize});
        const double iconY = kHeaderTop + (headerHeight - kIconSize) / 2;
        m_icon->setGeometry({contentX + m_labelWidth - kIconSize, iconY, kIconSize, kIconSize});
        const double nameHeight = m_name->heightForWidth(m_nameWidth);
        const double nameY = kHeaderTop + (headerHeight - nameHeight) / 2;
        m_name->setGeometry({contentX + m_labelWidth + kColumnGap, nameY, m_nameWidth, nameHeight});
        m_dividerY = std::floor(kHeaderTop + headerHeight + kDividerGap / 2) + 0.5;
        double rowY = kHeaderTop + headerHeight + kDividerGap;
        for (int i = 0; i < kInfoRowCount; ++i) {
            if (!m_rowLabels[i]->isVisible() || !m_rowValues[i]->isVisible())
                continue;
            const double labelHeight = m_rowLabels[i]->sizeHint().height;
            const double valueHeight = m_rowValues[i]->heightForWidth(m_valueWidth);
            const double rowHeight = std::max({16.0, labelHeight, valueHeight});
            m_rowLabels[i]->setGeometry({contentX, rowY + (rowHeight - labelHeight) / 2, m_labelWidth, labelHeight});
            m_rowValues[i]->setGeometry({contentX + m_labelWidth + kColumnGap, rowY, m_valueWidth, rowHeight});
            rowY += rowHeight + kRowGap;
        }
    }

    void paint(ui::Painter &painter) override
    {
        if (m_themeGeneration != ui::Theme::generation()) {
            applyTheme();
            if (onThemeChanged)
                onThemeChanged();
        }
        const bool dark = ui::Theme::current().darkMode;
        const double scale = painter.scale();
        // A hairline rim on the glass, as the Quick Look card has.
        const double inset = 0.5 / scale;
        painter.drawSmoothRectangle(localRect().adjusted(inset, inset, -inset, -inset), kCardRadius,
                                    ui::Color {0, 0, 0, 0}, 1,
                                    dark ? ui::Color {255, 255, 255, 34} : ui::Color {255, 255, 255, 130});
        painter.fillRect({kPad, m_dividerY, geometry().width - 2 * kPad, 1 / scale},
                         dark ? ui::Color {255, 255, 255, 26} : ui::Color {0, 0, 0, 22});
    }

private:
    FileThemeIcon *m_icon = nullptr;
    ui::Label *m_name = nullptr;
    ui::HeaderButton *m_close = nullptr;
    ui::Label *m_rowLabels[kInfoRowCount] = {};
    ui::Label *m_rowValues[kInfoRowCount] = {};
    double m_labelWidth = 64;
    double m_valueWidth = 300;
    double m_nameWidth = 260;
    double m_dividerY = 0;
    uint64_t m_themeGeneration = 0;
};

// Dims the launchpad behind the info card and closes the card on a press
// outside it (the card itself is a popup window above this view).
class LaunchpadInfoScrim final : public ui::View
{
public:
    LaunchpadInfoScrim()
    {
        setName("launchpad-info-scrim");
        setVisible(false);
    }

    std::function<void()> onClose;

    bool acceptsPointer() const override { return true; }

protected:
    // The scrim follows the system light and dark mode, like the card.
    void paint(ui::Painter &painter) override
    {
        const bool dark = ui::Theme::current().darkMode;
        painter.fillRect(localRect(), ui::Color {0, 0, 0, dark ? uint8_t(150) : uint8_t(128)});
    }

    void pointerPress(const ui::PointerEvent &event) override
    {
        if (event.button == ui::MouseButton::Left)
            m_pressed = true;
    }

    void pointerRelease(const ui::PointerEvent &event) override
    {
        const bool pressed = std::exchange(m_pressed, false);
        if (pressed && event.button == ui::MouseButton::Left && onClose)
            onClose();
    }

private:
    bool m_pressed = false;
};

LaunchpadView::LaunchpadView(Launchpad &launchpad, LaunchpadWallpaper &wallpaper, ApplicationBadges &badges,
                             ShellHost *host)
    : m_host(host)
    , m_launchpad(launchpad)
    , m_wallpaper(wallpaper)
    , m_badges(badges)
    , m_editTimer(core::mainLoop())
    , m_wheelReset(core::mainLoop())
    , m_searchTimer(core::mainLoop())
    , m_reorderTimer(core::mainLoop())
    , m_reorderAnimation(core::mainLoop())
    , m_edgeTimer(core::mainLoop())
    , m_preloadTimer(core::mainLoop())
{
    setName("launchpad");
    m_pagesView = addChild<Pages>(this);
    m_search = addChild<LaunchpadSearchField>();
    m_notFound = addChild<ui::Label>(tr("Not found"));
    m_notFound->setColor(kWhite);
    m_notFound->setVisible(false);
    m_indicator = addChild<LaunchpadPageIndicator>();
    m_indicator->onPick = [this](int page) { goToPage(page); };
    // Above everything else.
    m_folder = addChild<LaunchpadFolderView>(this, m_launchpad.applications(), m_badges, m_wallpaper);
    m_editButton = addChild<LaunchpadEditButton>();
    m_editButton->onClicked = [this] { enterEditMode(); };
    m_selectionBar = addChild<LaunchpadSelectionBar>();
    m_selectionBar->onCancel = [this] { exitEditMode(); };
    m_selectionBar->onInfo = [this] {
        if (m_checkedIds.size() == 1)
            showInfo(*m_checkedIds.begin());
    };
    m_selectionBar->onDelete = [this] {
        if (!m_checkedIds.empty())
            confirmDelete({m_checkedIds.begin(), m_checkedIds.end()});
    };
    m_confirm = addChild<LaunchpadConfirmOverlay>();
    m_confirm->onCancel = [this] { dismissConfirm(); };
    m_confirm->onDelete = [this] { acceptDelete(); };
    m_infoScrim = addChild<LaunchpadInfoScrim>();
    m_infoScrim->onClose = [this] { closeInfo(); };

    m_editTimer.setInterval(std::chrono::milliseconds(16));
    m_editTimer.onTimeout = [this] { updateEditJiggle(); };

    m_wheelReset.setSingleShot(true);
    m_wheelReset.setInterval(std::chrono::milliseconds(250));
    m_wheelReset.onTimeout = [this] { m_wheelAccumulated = 0; };
    m_searchTimer.setSingleShot(true);
    m_searchTimer.setInterval(std::chrono::milliseconds(150));
    m_searchTimer.onTimeout = [this] { applySearch(m_search->text()); };
    m_reorderTimer.setSingleShot(true);
    m_reorderTimer.setInterval(std::chrono::milliseconds(450));
    m_reorderTimer.onTimeout = [this] {
        if (m_hoveredId.empty() || !m_reorderPending)
            return;
        if (settling()) {
            m_reorderTimer.start();
            return;
        }
        m_reorderPending = false;
        if (m_folder->isOpen()) {
            if (const LaunchpadCell *hovered = m_folder->cell(m_hoveredId))
                requestMove(hovered->index());
            return;
        }
        const LaunchpadCell *hovered = cell(m_hoveredId);
        if (hovered)
            requestMove(hovered->page() * m_metrics.pageCount + hovered->index());
    };
    m_reorderAnimation.setSingleShot(true);
    m_reorderAnimation.setInterval(std::chrono::milliseconds(400));
    m_edgeTimer.setInterval(std::chrono::milliseconds(600));
    m_edgeTimer.onTimeout = [this] {
        if (m_folder->isOpen())
            m_folder->goToPage(m_folder->currentPage() + m_edge);
        else if (m_edge < 0)
            scrollPreviousPage();
        else if (m_edge > 0)
            scrollNextPage();
    };

    m_preloadTimer.setSingleShot(true);
    m_preloadTimer.setInterval(std::chrono::milliseconds(0));
    m_preloadTimer.onTimeout = [this] { preloadIcons(); };

    m_search->onTextChanged = [this] { searchTextChanged(); };
    m_search->onKey = [this](uint32_t key) { return searchKey(key); };

    LaunchpadModel &model = m_launchpad.applications();
    const auto changed = [this] { syncCells(); };
    m_subscriptions.push_back(model.rowsInserted.connect([changed](int, int) { changed(); }));
    m_subscriptions.push_back(model.rowsRemoved.connect([changed](int, int) { changed(); }));
    m_subscriptions.push_back(model.rowMoved.connect([changed](int, int) { changed(); }));
    m_subscriptions.push_back(model.dataChanged.connect([changed](int, int) { changed(); }));
    m_subscriptions.push_back(model.modelReset.connect(changed));
    m_subscriptions.push_back(m_wallpaper.changed.connect([this] {
        updateBackdrop();
        requestPaint();
    }));
    m_subscriptions.push_back(m_badges.changed.connect([this] {
        for (const auto &[id, cell] : m_cells)
            cell->setCount(badgeCount(m_badges, m_launchpad.applications(), id));
        m_folder->sync();
    }));
    m_subscriptions.push_back(ui::Application::instance()->languageChanged.connect([this] { retranslate(); }));
}

LaunchpadView::~LaunchpadView()
{
    *m_alive = false;
    m_subscriptions.clear();
    m_info = nullptr;
    m_infoScrim = nullptr;
    m_infoWindow.reset();
    m_menu.reset();
    m_scroller.reset();
}

LaunchpadMetrics LaunchpadView::computeMetrics() const
{
    return LaunchpadMetrics::compute(base::Size(int(std::lround(geometry().width)),
                                                int(std::lround(geometry().height))),
                                    m_margins);
}

void LaunchpadView::setMargins(const LaunchpadMetrics::Margins &margins)
{
    if (margins == m_margins)
        return;
    m_margins = margins;
    requestLayout();
}

void LaunchpadView::setShown(bool shown)
{
    if (shown == m_shown)
        return;
    m_shown = shown;
    m_search->setAnimated(shown);
    if (shown) {
        refreshEditUI();
        preloadIcons();
        setFocus();
        return;
    }
    // Reset while hidden, synchronously: a hidden window renders no frames,
    // so anything deferred would play on the next show.
    exitEditMode();
    m_pendingDelete.clear();
    if (m_confirm)
        m_confirm->setVisible(false);
    closeInfo();
    if (m_menu)
        m_menu->close();
    stopSwipe();
    m_slide.finish();
    m_searchTimer.stop();
    m_search->setText({});
    applySearch({});
    setSelectedIndex(-1);
    m_backgroundPressed = false;
    m_flicking = false;
    endDrag();
    m_folder->close();
    for (const auto &[id, cell] : m_cells)
        cell->finishMove();
    setFocus();
}

void LaunchpadView::enterEditMode()
{
    if (m_editMode)
        return;
    if (m_menu)
        m_menu->close();
    m_searchTimer.stop();
    m_search->setText({});
    applySearch({});
    closeFolder();
    m_editMode = true;
    m_checkedIds.clear();
    m_pendingDelete.clear();
    if (m_confirm)
        m_confirm->setVisible(false);
    closeInfo();
    setSelectedIndex(-1);
    m_editPhase = 0;
    for (const auto &[id, cell] : m_cells) {
        cell->setEditMode(true);
        cell->setChecked(false);
        cell->setJiggle(jiggleFor(id, m_editPhase));
    }
    m_selectionBar->setSelectedCount(0);
    refreshEditUI();
    m_editTimer.stop();
    m_editTimer.start();
    setFocus();
}

void LaunchpadView::exitEditMode()
{
    if (!m_editMode)
        return;
    m_editMode = false;
    m_editTimer.stop();
    m_editPhase = 0;
    // A folder opened in edit mode closes with it; its cells go back to the
    // normal view with the rest.
    closeFolder();
    m_checkedIds.clear();
    m_pendingDelete.clear();
    if (m_confirm)
        m_confirm->setVisible(false);
    for (const auto &[id, cell] : m_cells) {
        cell->setJiggle(0);
        cell->setEditMode(false);
        cell->setChecked(false);
    }
    m_selectionBar->setSelectedCount(0);
    refreshEditUI();
    setFocus();
}

void LaunchpadView::toggleCellCheck(LaunchpadCell *cell)
{
    if (!m_editMode || !cell || cell->isFolder())
        return;
    const std::string &id = cell->id();
    const auto it = m_checkedIds.find(id);
    if (it == m_checkedIds.end())
        m_checkedIds.insert(id);
    else
        m_checkedIds.erase(it);
    cell->setChecked(m_checkedIds.count(id) > 0);
    m_selectionBar->setSelectedCount(m_checkedIds.size());
}

void LaunchpadView::refreshEditUI()
{
    if (!m_editButton || !m_selectionBar)
        return;
    m_search->setVisible(!m_editMode);
    m_editButton->setVisible(!m_editMode && !isSearching());
    m_selectionBar->setVisible(m_editMode);
    m_indicator->setVisible(!m_editMode);
    requestLayout();
}

double LaunchpadView::editJiggle(const std::string &id) const
{
    return m_editMode ? jiggleFor(id, m_editPhase) : 0.0;
}

void LaunchpadView::updateEditJiggle()
{
    if (!m_editMode || !m_shown)
        return;
    m_editPhase += 0.18;
    for (const auto &[id, cell] : m_cells) {
        if (cell->isVisible())
            cell->setJiggle(jiggleFor(id, m_editPhase));
    }
    // Applications in a folder open for bulk delete jiggle with them.
    m_folder->updateEditJiggle();
}

void LaunchpadView::confirmDelete(std::vector<std::string> ids)
{
    if (!m_confirm)
        return;
    LaunchpadModel &model = m_launchpad.applications();
    std::vector<std::string> names;
    std::vector<std::string> kept;
    for (const std::string &id : ids) {
        const LaunchpadItem *item = model.item(id);
        if (!item || item->isFolder())
            continue;
        kept.push_back(id);
        names.push_back(item->name.empty() ? id : item->name);
    }
    if (kept.empty())
        return;
    std::string title;
    std::string message;
    if (kept.size() == 1) {
        title = std::string(tr("Delete")) + " \"" + names.front() + "\"?";
        message = tr("This app will be removed from your computer.");
    } else {
        title = cutefish::i18n::trn("Delete {n} app?", "Delete {n} apps?", kept.size());
        for (size_t i = 0; i < names.size(); ++i) {
            if (i > 0)
                message += ", ";
            message += names[i];
        }
        message += std::string("\n\n") + tr("These apps will be removed from your computer.");
    }
    m_pendingDelete = std::move(kept);
    m_confirm->retranslate();
    m_confirm->showMessage(std::move(title), std::move(message));
    m_confirm->setGeometry(localRect());
    raiseChild(m_confirm);
    setFocus();
}

void LaunchpadView::acceptDelete()
{
    const std::vector<std::string> ids = std::exchange(m_pendingDelete, std::vector<std::string> {});
    if (m_confirm)
        m_confirm->setVisible(false);
    if (m_editMode)
        exitEditMode();
    if (!ids.empty()) {
        // Feedback first: the icons and entries leave the grid before the
        // helper has finished. A failure brings them back.
        LaunchpadModel &model = m_launchpad.applications();
        model.beginRemoval(ids);
        syncCells();
        // One helper process for the whole batch: one passwordless root call
        // instead of a prompt per app.
        startUninstall(ids);
    }
    setFocus();
}

void LaunchpadView::startUninstall(const std::vector<std::string> &ids)
{
    if (ids.empty())
        return;
    if (m_uninstallProcess) {
        m_uninstallQueue.push_back(ids);
        return;
    }
    if (!core::mainLoop()) {
        finishUninstall(ids, -1, {});
        return;
    }
    auto process = std::make_unique<base::Process>(core::mainLoop());
    base::Process *raw = process.get();
    m_uninstallProcess = std::move(process);
    std::weak_ptr<bool> alive = m_alive;
    raw->onFinished = [this, alive, ids, raw](int exitCode, bool crashed) {
        const std::string output = raw->standardOutput();
        if (!core::mainLoop())
            return;
        core::mainLoop()->post([this, alive, ids, exitCode, crashed, output] {
            if (alive.expired())
                return;
            m_uninstallProcess.reset();
            finishUninstall(ids, crashed ? -1 : exitCode, output);
        });
    };
    if (!raw->start("/usr/local/bin/cutefish-uninstall-app", ids)) {
        m_uninstallProcess.reset();
        finishUninstall(ids, -1, {});
    }
}

void LaunchpadView::finishUninstall(const std::vector<std::string> &ids, int exitCode,
                                    const std::string &output)
{
    static const std::string prefix = "CUTEFISH-UNINSTALL-RESULT ";
    std::map<std::string, bool> results;
    size_t start = 0;
    while (start <= output.size()) {
        const size_t end = output.find('\n', start);
        std::string line = output.substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.rfind(prefix, 0) == 0) {
            const std::string rest = line.substr(prefix.size());
            const size_t space = rest.rfind(' ');
            if (space != std::string::npos) {
                const std::string id = rest.substr(0, space);
                if (std::find(ids.begin(), ids.end(), id) != ids.end())
                    results[id] = rest.substr(space + 1) == "ok";
            }
        }
        if (end == std::string::npos)
            break;
        start = end + 1;
    }
    std::vector<std::string> succeeded;
    std::vector<std::string> failed;
    for (const std::string &id : ids) {
        const auto it = results.find(id);
        const bool ok = it != results.end() ? it->second : exitCode == 0;
        (ok ? succeeded : failed).push_back(id);
    }
    LaunchpadModel &model = m_launchpad.applications();
    // Bring failures back before dropping the successes, so the grid keeps a
    // stable order.
    if (!failed.empty())
        model.cancelRemoval(failed);
    if (!succeeded.empty())
        model.finishRemoval(succeeded);
    if (!m_uninstallQueue.empty()) {
        std::vector<std::string> next = std::move(m_uninstallQueue.front());
        m_uninstallQueue.erase(m_uninstallQueue.begin());
        startUninstall(next);
    }
    setFocus();
}

void LaunchpadView::dismissConfirm()
{
    m_pendingDelete.clear();
    if (m_confirm)
        m_confirm->setVisible(false);
    setFocus();
    requestLayout();
}

void LaunchpadView::closeInfo()
{
    ++m_infoGeneration;
    m_infoProcess.reset();
    if (m_infoOpen) {
        m_infoOpen = false;
        if (m_infoWindow)
            m_infoWindow->hide();
        if (m_infoScrim) {
            m_infoScrim->setVisible(false);
            requestLayout();
        }
    }
    setFocus();
}

// The glass of the info card, as the file manager's Quick Look card
// ("Schreibtisch") has it: a strong frost, a soft bend and a faint tint, white
// in the light scheme and dark in the dark scheme.
static render::GlassParams infoCardGlass(bool dark)
{
    render::GlassParams glass = fishuiGlass();
    glass.blurSigma = glassFixed(4.4);
    glass.displacement = glassFixed(21.6);
    glass.chroma = glassFixed(0.03);
    glass.saturation = glassFixed(1.0);
    if (dark) {
        glass.tintRed = glassFixed(0.18);
        glass.tintGreen = glassFixed(0.18);
        glass.tintBlue = glassFixed(0.20);
    } else {
        glass.tintRed = glassFixed(1.0);
        glass.tintGreen = glassFixed(1.0);
        glass.tintBlue = glassFixed(1.0);
    }
    glass.tintAlpha = glassFixed(0.7);
    return glass;
}

// The info card's popup window takes the size the card wants for its content
// and sits centred in the launchpad.
void LaunchpadView::layoutInfoWindow()
{
    if (!m_infoWindow || !m_info)
        return;
    const double areaWidth = std::max(1.0, geometry().width);
    const double areaHeight = std::max(1.0, geometry().height);
    const ui::SizeF wanted = m_info->preferredSize(areaWidth, areaHeight);
    const double width = std::max(1.0, std::round(wanted.width));
    const double height = std::max(1.0, std::round(wanted.height));
    ui::PopupPlacement placement;
    placement.anchorRect = {std::floor((areaWidth - width) / 2),
                            std::max(12.0, std::floor((areaHeight - height) / 2)), 0, 0};
    placement.anchor = ui::PopupAnchor::TopLeft;
    placement.gravity = ui::PopupAnchor::BottomRight;
    placement.flipX = placement.flipY = placement.slide = false;
    if (m_infoWindow->size().width != width || m_infoWindow->size().height != height)
        m_infoWindow->resize({width, height});
    m_infoWindow->setPopupPlacement(placement);
    applyInfoGlass();
}

// Sets the popup's own glass: the compositor blurs the launchpad behind the
// card through it, so the icons and wallpaper show through, frosted, as the
// browser does behind Quick Look.
void LaunchpadView::applyInfoGlass()
{
    if (!m_host || !m_infoWindow)
        return;
    ShellWindow *popup = m_host->windowFor(static_cast<ui::EmbeddedWindow *>(m_infoWindow.get()));
    if (!popup)
        return;
    const ui::SizeF size = m_infoWindow->size();
    if (size.width <= 0 || size.height <= 0)
        return;
    const base::Rect rect(0, 0, std::max(1, int(std::lround(size.width))),
                          std::max(1, int(std::lround(size.height))));
    popup->setBackgroundBlur(rect, int(std::lround(kCardRadius)), infoCardGlass(ui::Theme::current().darkMode));
}

void LaunchpadView::startInfoProcess(
        std::vector<std::string> args,
        std::function<void(int exitCode, const std::string &output)> done)
{
    if (args.empty() || !core::mainLoop()) {
        if (done)
            done(-1, {});
        return;
    }
    const uint64_t generation = m_infoGeneration;
    auto output = std::make_shared<std::string>();
    auto process = std::make_unique<base::Process>(core::mainLoop());
    base::Process *raw = process.get();
    m_infoProcess = std::move(process);
    std::weak_ptr<bool> alive = m_alive;
    raw->onStandardOutput = [output](std::string_view chunk) { output->append(chunk); };
    raw->onFinished = [this, alive, generation, output, done](int exitCode, bool crashed) {
        if (!core::mainLoop())
            return;
        core::mainLoop()->post([this, alive, generation, exitCode, crashed, output, done] {
            if (alive.expired() || generation != m_infoGeneration)
                return;
            m_infoProcess.reset();
            if (done)
                done(crashed ? -1 : exitCode, *output);
        });
    };
    if (!raw->start(args.front(), {args.begin() + 1, args.end()})) {
        m_infoProcess.reset();
        if (generation == m_infoGeneration && done)
            done(-1, {});
    }
}

void LaunchpadView::showInfo(const std::string &id)
{
    const LaunchpadModel &model = m_launchpad.applications();
    const LaunchpadItem *item = model.item(id);
    if (!item || item->isFolder() || !window())
        return;
    if (m_menu)
        m_menu->close();
    ++m_infoGeneration;
    m_infoProcess.reset();
    if (!m_infoWindow) {
        ui::PopupPlacement placement;
        placement.anchor = ui::PopupAnchor::TopLeft;
        placement.gravity = ui::PopupAnchor::BottomRight;
        placement.flipX = placement.flipY = placement.slide = false;
        m_infoWindow = ui::Window::createPopup(window(), placement, false);
        m_infoWindow->setBackgroundColor(ui::Color {0, 0, 0, 0});
        auto card = std::make_unique<LaunchpadInfoCard>();
        m_info = card.get();
        m_info->onClose = [this] { closeInfo(); };
        m_info->onSizeChanged = [this] { layoutInfoWindow(); };
        m_info->onThemeChanged = [this] { applyInfoGlass(); };
        m_infoWindow->setContentView(std::move(card));
    }

    const std::string name = item->name.empty() ? id : item->name;
    const std::string icon = item->iconName.empty() ? std::string("application-x-executable") : item->iconName;
    m_info->reset(name, icon, tr("Checking…"));
    m_infoOpen = true;
    m_infoScrim->setVisible(true);
    raiseChild(m_infoScrim);
    requestLayout();
    layoutInfoWindow();
    m_infoWindow->show();
    applyInfoGlass();
    setFocus();

    const std::shared_ptr<const base::DesktopEntry> entry = model.desktopEntry(id);
    const std::string desktopPath = entry ? entry->path : std::string();
    const std::map<std::string, std::string> desktopKeys = parseDesktopKeys(desktopPath);
    std::string execProgram;
    if (entry)
        execProgram = execCandidate(entry->command());
    if (execProgram.empty() && desktopKeys.count("Exec"))
        execProgram = execCandidate(base::DesktopEntry::parseExec(desktopKeys.at("Exec")));

    const bool flatpak = desktopPath.find("/flatpak/") != std::string::npos
            || desktopKeys.count("X-Flatpak") > 0;
    const bool snap = desktopKeys.count("X-SnapInstanceName") > 0
            || desktopPath.find("/snapd/") != std::string::npos;
    const bool appImage = desktopKeys.count("X-AppImage-Version") > 0;
    const bool bundle = entry && entry->bundle;
    const std::string fallbackPackage = !desktopStem(desktopPath).empty() ? desktopStem(desktopPath) : id;
    const std::string fallbackVersion = desktopKeys.count("Version") ? desktopKeys.at("Version") : std::string();

    m_info->setValue(kInfoLocation, desktopPath.empty() ? id : desktopPath);

    if (flatpak) {
        const std::string appId = desktopKeys.count("X-Flatpak") ? desktopKeys.at("X-Flatpak")
                                                                  : desktopStem(desktopPath);
        std::string installed = formatFileTime(flatpakInstallPath(desktopPath, appId));
        if (installed.empty())
            installed = formatFileTime(desktopPath);
        m_info->setValue(kInfoType, tr("Flatpak app"));
        m_info->setValue(kInfoPackage, appId);
        m_info->setValue(kInfoSource, desktopPath.rfind("/var/lib/flatpak", 0) == 0
                                              ? tr("Flatpak (system)")
                                              : tr("Flatpak (user)"));
        m_info->setValue(kInfoInstalled, installed);
        m_info->setValue(kInfoSize, {});
        startInfoProcess({"sh", "-c",
                          "export LC_ALL=C LANG=C; flatpak info --show-version \"$1\" 2>/dev/null",
                          "sh", appId},
                         [this](int code, const std::string &out) {
                             const std::string version = trimmed(out);
                             m_info->setValue(kInfoVersion, code == 0 ? version : std::string());
                         });
        return;
    }

    if (snap) {
        const std::string package = desktopKeys.count("X-SnapInstanceName")
                ? desktopKeys.at("X-SnapInstanceName")
                : desktopStem(desktopPath);
        m_info->setValue(kInfoType, tr("Snap app"));
        m_info->setValue(kInfoPackage, package);
        m_info->setValue(kInfoVersion, fallbackVersion);
        m_info->setValue(kInfoSource, tr("Snap"));
        m_info->setValue(kInfoInstalled, formatFileTime(desktopPath));
        return;
    }

    if (appImage) {
        m_info->setValue(kInfoType, tr("AppImage"));
        m_info->setValue(kInfoPackage, fallbackPackage);
        m_info->setValue(kInfoVersion, desktopKeys.at("X-AppImage-Version"));
        m_info->setValue(kInfoSource, tr("AppImage (local file)"));
        m_info->setValue(kInfoInstalled, formatFileTime(desktopPath));
        return;
    }

    if (bundle) {
        m_info->setValue(kInfoType, tr("Application bundle"));
        m_info->setValue(kInfoPackage, id);
        m_info->setValue(kInfoSource, tr("Application bundle"));
        m_info->setValue(kInfoInstalled, formatFileTime(desktopPath));
        return;
    }

    m_info->setValue(kInfoType, tr("Application"));
    m_info->setValue(kInfoInstalled, formatFileTime(desktopPath));
    m_info->setValue(kInfoSize, {});
    if (desktopPath.empty() && execProgram.empty()) {
        m_info->setValue(kInfoPackage, fallbackPackage);
        m_info->setValue(kInfoVersion, fallbackVersion);
        m_info->setValue(kInfoSource, tr("Application"));
        return;
    }

    const std::string findPackage =
            "export LC_ALL=C LANG=C; "
            "for p in \"$@\"; do "
            "[ -n \"$p\" ] || continue; "
            "if [ ! -e \"$p\" ]; then p=$(command -v \"$p\" 2>/dev/null) || continue; fi; "
            "q=$(pacman -Qoq \"$p\" 2>/dev/null | head -n 1); "
            "if [ -n \"$q\" ]; then printf '%s' \"$q\"; exit 0; fi; "
            "done; exit 1";
    startInfoProcess({"sh", "-c", findPackage, "sh", desktopPath, execProgram},
                     [this, desktopPath, fallbackPackage, fallbackVersion](int code, const std::string &out) {
                         const std::string package = code == 0 ? trimmed(out) : std::string();
                         if (package.empty()) {
                             m_info->setValue(kInfoPackage, fallbackPackage);
                             m_info->setValue(kInfoVersion, fallbackVersion);
                             m_info->setValue(kInfoSource, desktopPath.empty() ? tr("Application")
                                                                                : tr("Local desktop entry"));
                             return;
                         }
                         m_info->setValue(kInfoPackage, package);
                         const std::string query =
                                 "export LC_ALL=C LANG=C; pacman -Qi \"$1\" 2>/dev/null; "
                                 "printf '\\n__SYNC__\\n'; pacman -Si \"$1\" 2>/dev/null";
                         startInfoProcess({"sh", "-c", query, "sh", package},
                                          [this, fallbackVersion](int, const std::string &infoOut) {
                                              const size_t split = infoOut.find("__SYNC__");
                                              const std::string localText = split == std::string::npos
                                                      ? infoOut
                                                      : infoOut.substr(0, split);
                                              const std::string syncText = split == std::string::npos
                                                      ? std::string()
                                                      : infoOut.substr(split + 8);
                                              const std::map<std::string, std::string> local =
                                                      parseColonFields(localText);
                                              const std::map<std::string, std::string> sync =
                                                      parseColonFields(syncText);
                                              if (local.empty() && sync.empty()) {
                                                  m_info->setValue(kInfoVersion, fallbackVersion);
                                                  m_info->setValue(kInfoSource, tr("Package (pacman)"));
                                                  return;
                                              }
                                              const auto field = [](const std::map<std::string, std::string> &fields,
                                                                    const char *key) {
                                                  const auto it = fields.find(key);
                                                  return it != fields.end() ? it->second : std::string();
                                              };
                                              const std::string version = field(local, "Version");
                                              const std::string repo = field(sync, "Repository");
                                              m_info->setValue(kInfoType, tr("Package (pacman)"));
                                              m_info->setValue(kInfoVersion, !version.empty() ? version : fallbackVersion);
                                              m_info->setValue(kInfoSource, !repo.empty()
                                                                      ? std::string(tr("Official repository")) + " (" + repo + ")"
                                                                      : std::string(tr("AUR or local package")));
                                              const std::string installDate = field(local, "Install Date");
                                              if (!installDate.empty())
                                                  m_info->setValue(kInfoInstalled, installDate);
                                              m_info->setValue(kInfoSize, field(local, "Installed Size"));
                                          });
                     });
}

bool LaunchpadView::acceptsFocus() const
{
    return !m_search->hasFieldFocus();
}

bool LaunchpadView::isSearching() const
{
    return !m_search->text().empty();
}

LaunchpadCell *LaunchpadView::cell(const std::string &id) const
{
    const auto it = m_cells.find(id);
    return it != m_cells.end() ? it->second : nullptr;
}

LaunchpadCell *LaunchpadView::anyCell(const std::string &id) const
{
    if (LaunchpadCell *cell = this->cell(id))
        return cell;
    return m_folder->cell(id);
}

LaunchpadCell *LaunchpadView::cellAt(int row) const
{
    const auto &rows = m_launchpad.applications().rows();
    if (row < 0 || row >= int(rows.size()))
        return nullptr;
    return cell(rows[size_t(row)].id);
}

ui::RectF LaunchpadView::cellRect(int row) const
{
    if (row < 0)
        return {};
    const base::Rect rect = m_metrics.cellRect(row % m_metrics.pageCount);
    const double offset = pageX(row / m_metrics.pageCount) - m_contentX;
    return {rect.x() + offset, double(rect.y()), double(rect.width()), double(rect.height())};
}

ui::Menu *LaunchpadView::menu() const
{
    return m_menu.get();
}

bool LaunchpadView::isMenuOpen() const
{
    return m_menu && m_menu->isOpen();
}

std::vector<ui::PointF> LaunchpadView::indicatorDots() const
{
    std::vector<ui::PointF> dots;
    const ui::RectF bounds = m_indicator->geometry();
    for (int i = 0; i < pageTotal(); ++i) {
        const ui::RectF dot = m_indicator->dotRect(i);
        dots.push_back({bounds.x + dot.x + dot.width / 2, bounds.y + dot.y + dot.height / 2});
    }
    return dots;
}

bool LaunchpadView::isNotFoundVisible() const
{
    return m_notFound->isVisible();
}

void LaunchpadView::layout()
{
    const LaunchpadMetrics metrics = computeMetrics();
    const bool changed = !(metrics == m_metrics);
    m_metrics = metrics;
    m_pagesView->setGeometry(localRect());

    const base::Rect row = m_metrics.searchRow;
    m_search->setMetrics(m_metrics);
    m_search->setGeometry({centred(row.x(), row.width(), m_metrics.searchFieldWidth),
                           centred(row.y(), row.height(), m_metrics.searchFieldHeight),
                           double(m_metrics.searchFieldWidth), double(m_metrics.searchFieldHeight)});
    m_search->setVisible(!m_editMode);
    m_editButton->setVisible(!m_editMode && !isSearching());
    const double editWidth = m_editButton->preferredWidth();
    m_editButton->setGeometry({double(row.right()) - editWidth - 8,
                               centred(row.y(), row.height(), LaunchpadEditButton::kHeight), editWidth,
                               LaunchpadEditButton::kHeight});

    m_notFound->setFontSize(m_metrics.notFoundPixelSize);
    const ui::SizeF notFound = m_notFound->sizeHint();
    const base::Rect grid = m_metrics.gridArea;
    m_notFound->setGeometry({centred(grid.x(), grid.width(), notFound.width),
                             centred(grid.y(), grid.height(), notFound.height),
                             notFound.width, notFound.height});

    if (changed)
        syncCells();
    else
        placePages();
    m_folder->setGeometry(localRect());
    m_folder->setMetrics(m_metrics);

    m_indicator->setDotSize(m_metrics.indicatorDotSize);
    const ui::SizeF indicator = m_indicator->implicitSize();
    const base::Rect dots = m_metrics.indicatorRow;
    m_indicator->setGeometry({centred(dots.x(), dots.width(), indicator.width),
                              centred(dots.y(), dots.height(), indicator.height),
                              indicator.width, indicator.height});
    m_indicator->setVisible(!m_editMode);
    const double barWidth = std::min(264.0, std::max(140.0, double(dots.width()) - 16));
    const double barY = std::clamp(centred(dots.y(), dots.height(), LaunchpadSelectionBar::kHeight), 0.0,
                                   std::max(0.0, geometry().height - LaunchpadSelectionBar::kHeight));
    m_selectionBar->setGeometry({centred(dots.x(), dots.width(), barWidth), barY, barWidth,
                                 LaunchpadSelectionBar::kHeight});
    m_selectionBar->setVisible(m_editMode);
    m_confirm->setGeometry(localRect());
    if (m_confirm->isVisible())
        raiseChild(m_confirm);
    m_infoScrim->setGeometry(localRect());
    if (m_infoScrim->isVisible())
        raiseChild(m_infoScrim);
    if (m_infoOpen)
        layoutInfoWindow();
}

void LaunchpadView::paint(ui::Painter &painter)
{
    m_wallpaper.paint(painter, localRect());
}

void LaunchpadView::updateBackdrop()
{
    const ui::Color backdrop = m_wallpaper.backdropColor();
    for (const auto &[id, cell] : m_cells)
        cell->setBackdrop(backdrop);
}

void LaunchpadView::retranslate()
{
    if (m_menu)
        m_menu->close();
    m_search->retranslate();
    m_notFound->setText(tr("Not found"));
    m_editButton->retranslate();
    m_selectionBar->retranslate();
    m_confirm->retranslate();
    if (m_info) {
        m_info->retranslate();
        layoutInfoWindow();
    }
    requestLayout();
}

void LaunchpadView::syncCells()
{
    m_preloadTimer.start();
    if (geometry().width <= 0 || geometry().height <= 0)
        return;
    const LaunchpadModel &model = m_launchpad.applications();
    const auto &rows = model.rows();
    const bool animate = animatesReorder();

    const int total = rows.empty() ? 0 : m_metrics.pagesFor(int(rows.size()));
    while (int(m_pages.size()) < total) {
        Page *page = m_pagesView->addChild<Page>();
        page->setGeometry(localRect());
        m_pages.push_back(page);
    }

    std::set<std::string> present;
    const ui::Color backdrop = m_wallpaper.backdropColor();
    for (size_t row = 0; row < rows.size(); ++row) {
        const LaunchpadItem &item = rows[row];
        present.insert(item.id);
        const int pageIndex = int(row) / m_metrics.pageCount;
        const int index = int(row) % m_metrics.pageCount;
        Page *page = m_pages[size_t(pageIndex)];
        LaunchpadCell *cell = this->cell(item.id);
        bool samePage = false;
        if (!cell) {
            cell = page->addChild<LaunchpadCell>(this, item.id);
            m_cells[item.id] = cell;
        } else if (cell->parent() != page) {
            cell->finishMove();
            std::unique_ptr<ui::View> moved = cell->parent()->takeChild(cell);
            page->addChild(std::move(moved));
        } else {
            samePage = cell->isVisible();
        }
        cell->setVisible(true);
        cell->setItem(item);
        cell->setCount(badgeCount(m_badges, model, item.id));
        cell->setMetrics(m_metrics);
        cell->setBackdrop(backdrop);
        cell->setSlot(pageIndex, index);
        cell->setDragging(item.id == m_draggedId);
        cell->setEditMode(m_editMode);
        cell->setChecked(m_checkedIds.count(item.id) > 0);
        cell->setJiggle(m_editMode ? jiggleFor(item.id, m_editPhase) : 0);
        const base::Rect rect = m_metrics.cellRect(index);
        cell->moveTo({double(rect.x()), double(rect.y())}, animate && samePage);
    }

    // Cells of applications gone are destroyed on the next turn: one may be
    // handling the press that removed it.
    std::set<std::string> all;
    for (const LaunchpadItem &item : model.allItems())
        all.insert(item.id);
    for (auto it = m_cells.begin(); it != m_cells.end();) {
        if (present.count(it->first)) {
            ++it;
            continue;
        }
        LaunchpadCell *cell = it->second;
        if (all.count(it->first)) {
            cell->setVisible(false);
            ++it;
            continue;
        }
        retire(cell->parent()->takeChild(cell));
        it = m_cells.erase(it);
    }

    while (int(m_pages.size()) > total) {
        Page *page = m_pages.back();
        m_pages.pop_back();
        for (const auto &[id, cell] : m_cells) {
            if (cell->parent() == page && !m_pages.empty())
                m_pages.front()->addChild(page->takeChild(cell));
        }
        if (m_pages.empty()) {
            for (const auto &[id, cell] : m_cells) {
                if (cell->parent() == page)
                    m_pagesView->addChild(page->takeChild(cell));
            }
        }
        retire(m_pagesView->takeChild(page));
    }
    for (const auto &[id, cell] : m_cells) {
        if (cell->parent() == m_pagesView && !m_pages.empty())
            m_pages.front()->addChild(m_pagesView->takeChild(cell));
    }

    for (auto it = m_checkedIds.begin(); it != m_checkedIds.end();) {
        if (!present.count(*it))
            it = m_checkedIds.erase(it);
        else
            ++it;
    }
    m_selectionBar->setSelectedCount(m_checkedIds.size());
    syncPages();
    if (m_selectedIndex >= int(rows.size()))
        setSelectedIndex(int(rows.size()) - 1);
    else
        updateSelection();
    m_notFound->setVisible(isSearching() && rows.empty());
    m_folder->sync();
    requestPaint();
}

bool LaunchpadView::animatesReorder() const
{
    return m_shown && (!m_draggedId.empty() || m_reorderAnimation.isActive());
}

void LaunchpadView::syncPages()
{
    // An explicit -1 marks the index as cleared, so the view never picks
    // page 0 on its own.
    if (pageTotal() > 0 && m_currentPage < 0) {
        m_currentPage = 0;
        setContentX(pageX(0));
    } else {
        clampCurrentPage();
    }
    if (pageTotal() == 0)
        m_currentPage = -1;
    m_indicator->setDotSize(m_metrics.indicatorDotSize);
    m_indicator->setDots(pageTotal(), m_currentPage, m_shown);
    const ui::SizeF size = m_indicator->implicitSize();
    const base::Rect dots = m_metrics.indicatorRow;
    m_indicator->setGeometry({centred(dots.x(), dots.width(), size.width),
                              centred(dots.y(), dots.height(), size.height), size.width,
                              size.height});
    placePages();
}

void LaunchpadView::clampCurrentPage()
{
    if (pageTotal() == 0 || m_currentPage < pageTotal())
        return;
    m_slide.stop();
    m_currentPage = pageTotal() - 1;
    setContentX(pageX(m_currentPage));
}

double LaunchpadView::pageX(int page) const
{
    return page * geometry().width;
}

int LaunchpadView::nearestPage() const
{
    const double width = geometry().width;
    if (width <= 0 || pageTotal() == 0)
        return 0;
    return std::clamp(int(std::lround(m_contentX / width)), 0, pageTotal() - 1);
}

void LaunchpadView::setContentX(double x)
{
    if (x == m_contentX)
        return;
    m_contentX = x;
    placePages();
}

void LaunchpadView::placePages()
{
    const double width = geometry().width;
    for (size_t i = 0; i < m_pages.size(); ++i) {
        Page *page = m_pages[i];
        page->setGeometry(localRect());
        const double offset = std::round((pageX(int(i)) - m_contentX) * 64) / 64;
        page->setVisible(std::abs(offset) < width);
        page->setTransform({{offset, 0}, 1});
    }
}

void LaunchpadView::startSettle(std::chrono::milliseconds duration)
{
    m_settleUntil = Clock::now() + duration;
}

bool LaunchpadView::settling() const
{
    return m_swiping || Clock::now() < m_settleUntil;
}

void LaunchpadView::slideTo(int page)
{
    m_slide.start(m_shown ? window() : nullptr, m_contentX, pageX(page), kSlideDuration, easing::inOutQuad,
                  [this](double x) { setContentX(x); });
}

void LaunchpadView::goToPage(int page)
{
    stopSwipe();
    if (page < 0 || page >= pageTotal() || page == m_currentPage)
        return;
    m_currentPage = page;
    m_indicator->setDots(pageTotal(), m_currentPage, m_shown);
    startSettle(kSlideDuration);
    slideTo(page);
}

void LaunchpadView::scrollNextPage()
{
    goToPage(std::max(0, m_currentPage) + 1);
}

void LaunchpadView::scrollPreviousPage()
{
    goToPage(std::max(0, m_currentPage) - 1);
}

void LaunchpadView::jumpToPage(int page)
{
    stopSwipe();
    if (pageTotal() == 0)
        return;
    m_slide.stop();
    m_currentPage = std::clamp(page, 0, pageTotal() - 1);
    setContentX(pageX(m_currentPage));
    m_indicator->setDots(pageTotal(), m_currentPage, m_shown);
}

void LaunchpadView::stopSwipe()
{
    if (m_scroller)
        m_scroller->cancel(false);
    if (m_swiping)
        settleSwipe(nearestPage());
}

void LaunchpadView::settleSwipe(int page)
{
    m_slide.stop();
    setContentX(pageX(page));
    m_currentPage = pageTotal() > 0 ? page : -1;
    m_swiping = false;
    m_indicator->setDots(pageTotal(), m_currentPage, m_shown);
}

ui::Scroller::Axis LaunchpadView::horizontalAxis() const
{
    const double width = geometry().width;
    return {0, std::max(0, pageTotal() - 1) * width, width, pageTotal() > 0};
}

ui::Scroller::Axis LaunchpadView::verticalAxis() const
{
    return {};
}

ui::PointF LaunchpadView::position() const
{
    return {m_contentX, 0};
}

void LaunchpadView::applyPosition(ui::PointF position)
{
    setContentX(position.x);
}

void LaunchpadView::movingChanged(bool moving)
{
    if (moving) {
        m_slide.stop();
        m_swiping = true;
    } else if (m_swiping) {
        settleSwipe(nearestPage());
    }
}

void LaunchpadView::setSelectedIndex(int index)
{
    if (index == m_selectedIndex)
        return;
    m_selectedIndex = index;
    updateSelection();
}

void LaunchpadView::updateSelection()
{
    const auto &rows = m_launchpad.applications().rows();
    const std::string selected = m_selectedIndex >= 0 && m_selectedIndex < int(rows.size())
            ? rows[size_t(m_selectedIndex)].id
            : std::string();
    for (const auto &[id, cell] : m_cells)
        cell->setSelected(id == selected);
}

void LaunchpadView::moveSelection(LaunchpadDirection direction)
{
    if (m_folder->isOpen()) {
        m_folder->moveSelection(direction);
        return;
    }
    const int total = m_launchpad.applications().count();
    const int next = moveLaunchpadSelection(m_selectedIndex, m_currentPage, total, m_metrics.columns,
                                            m_metrics.pageCount, direction);
    if (next < 0)
        return;
    setSelectedIndex(next);
    goToPage(next / m_metrics.pageCount);
}

void LaunchpadView::launchSelected()
{
    flushSearch();
    if (m_folder->isOpen()) {
        m_folder->launchSelected();
        return;
    }
    LaunchpadModel &model = m_launchpad.applications();
    if (m_selectedIndex >= 0 && m_selectedIndex < model.count()
        && model.rows()[size_t(m_selectedIndex)].isFolder())
        openFolder(model.rows()[size_t(m_selectedIndex)].id);
    else if (m_selectedIndex >= 0)
        model.launchRow(m_selectedIndex);
    else if (isSearching() && model.count() > 0)
        model.launchRow(0);
}

void LaunchpadView::openFolder(const std::string &folder, bool editName)
{
    const LaunchpadItem *item = m_launchpad.applications().item(folder);
    if (isSearching() || !item || !item->isFolder())
        return;
    if (m_menu)
        m_menu->close();
    ui::RectF from;
    const auto &rows = m_launchpad.applications().rows();
    const auto row = std::find_if(rows.begin(), rows.end(),
                                  [&folder](const LaunchpadItem &item) { return item.id == folder; });
    if (const LaunchpadCell *cell = this->cell(folder); cell && row != rows.end()) {
        const ui::RectF slot = cellRect(int(row - rows.begin()));
        const ui::RectF icon = cell->iconRect();
        from = {slot.x + icon.x, slot.y + icon.y, icon.width, icon.height};
    }
    m_folder->open(folder, m_shown, from);
    if (editName)
        m_folder->editName();
    else
        setFocus();
}

void LaunchpadView::closeFolder()
{
    m_folder->close();
}

void LaunchpadView::applySearch(const std::string &text)
{
    if (!text.empty())
        closeFolder();
    if (!text.empty() && m_pageBeforeSearch < 0)
        m_pageBeforeSearch = std::max(0, m_currentPage);
    m_launchpad.applications().search(text);
    if (!text.empty()) {
        jumpToPage(0);
    } else if (m_pageBeforeSearch >= 0) {
        jumpToPage(m_pageBeforeSearch);
        m_pageBeforeSearch = -1;
    }
    setSelectedIndex(!text.empty() && m_launchpad.applications().count() > 0 ? 0 : -1);
    m_notFound->setVisible(!text.empty() && m_launchpad.applications().count() == 0);
    if (!m_editMode && m_editButton) {
        m_editButton->setVisible(!isSearching());
        requestLayout();
    }
}

void LaunchpadView::flushSearch()
{
    if (!m_searchTimer.isActive())
        return;
    m_searchTimer.stop();
    applySearch(m_search->text());
}

void LaunchpadView::searchTextChanged()
{
    m_notFound->setVisible(isSearching() && m_launchpad.applications().count() == 0);
    if (!m_editMode && m_editButton) {
        m_editButton->setVisible(!isSearching());
        requestLayout();
    }
    if (m_search->text().empty()) {
        m_searchTimer.stop();
        applySearch({});
    } else {
        m_searchTimer.start();
    }
}

bool LaunchpadView::searchKey(uint32_t key)
{
    switch (key) {
    case ui::key::Escape:
        if (m_folder->isOpen())
            m_folder->dismiss();
        else
            m_launchpad.hide();
        return true;
    case ui::key::Up:
        flushSearch();
        moveSelection(LaunchpadDirection::Up);
        return true;
    case ui::key::Down:
        flushSearch();
        moveSelection(LaunchpadDirection::Down);
        return true;
    case ui::key::Left:
    case ui::key::Right:
        flushSearch();
        if (m_launchpad.applications().count() == 0)
            return false;
        moveSelection(key == ui::key::Left ? LaunchpadDirection::Left : LaunchpadDirection::Right);
        return true;
    case ui::key::Return:
    case ui::key::KeypadEnter:
        launchSelected();
        return true;
    default:
        return false;
    }
}

bool LaunchpadView::keyPress(const ui::KeyEvent &event)
{
    const uint32_t modifiers = event.modifiers & ~uint32_t(ui::ShiftModifier);
    if (m_infoOpen) {
        if (event.key == ui::key::Escape)
            closeInfo();
        return true;
    }
    if (m_confirm && m_confirm->isVisible()) {
        if (event.key == ui::key::Escape)
            dismissConfirm();
        else if (event.key == ui::key::Return || event.key == ui::key::KeypadEnter)
            acceptDelete();
        return true;
    }
    if (m_editMode) {
        if (event.key == ui::key::Escape)
            exitEditMode();
        else if ((event.key == ui::key::Return || event.key == ui::key::KeypadEnter) && !m_checkedIds.empty())
            confirmDelete({m_checkedIds.begin(), m_checkedIds.end()});
        return true;
    }
    if (m_folder->isOpen() && event.key == ui::key::Tab && modifiers == 0) {
        if (m_folder->nameField()->hasFocus())
            setFocus();
        else
            m_folder->editName();
        return true;
    }
    switch (event.key) {
    case ui::key::Escape:
        return searchKey(event.key);
    case ui::key::Left:
        moveSelection(LaunchpadDirection::Left);
        return true;
    case ui::key::Right:
        moveSelection(LaunchpadDirection::Right);
        return true;
    case ui::key::Up:
        moveSelection(LaunchpadDirection::Up);
        return true;
    case ui::key::Down:
        moveSelection(LaunchpadDirection::Down);
        return true;
    case ui::key::Return:
    case ui::key::KeypadEnter:
        launchSelected();
        return true;
    default:
        break;
    }
    const uint32_t key = event.key;
    const bool letter = (key >= 'a' && key <= 'z') || (key >= 'A' && key <= 'Z');
    const bool digit = (key >= '0' && key <= '9') || (key >= 0xffb0 && key <= 0xffb9);
    if (modifiers == 0 && !event.text.empty() && (letter || digit)) {
        closeFolder();
        m_search->focusField();
        m_search->setText(event.text);
        return true;
    }
    return false;
}

bool LaunchpadView::scroll(const ui::ScrollEvent &event)
{
    if (event.precise || event.stop) {
        if (!m_scroller && window()) {
            m_scroller = std::make_unique<ui::Scroller>(window(), static_cast<ui::Scroller::Target *>(this));
            m_scroller->setPaged(true);
        }
        if (m_scroller && pageTotal() > 0)
            m_scroller->handleScroll(event);
        return true;
    }
    handleWheel(event);
    return true;
}

void LaunchpadView::handleWheel(const ui::ScrollEvent &event)
{
    if (m_editMode)
        return;
    const double delta = event.value120Y != 0 ? -event.value120Y : -event.value120X;
    if (delta == 0)
        return;
    m_wheelReset.start();
    if (settling()) {
        m_wheelAccumulated = 0;
        return;
    }
    if ((m_wheelAccumulated > 0) != (delta > 0))
        m_wheelAccumulated = 0;
    m_wheelAccumulated += delta;
    if (std::abs(m_wheelAccumulated) < 120)
        return;
    m_wheelAccumulated = 0;
    if (delta > 0)
        scrollPreviousPage();
    else
        scrollNextPage();
}

void LaunchpadView::backgroundPressed(ui::PointF position)
{
    if (m_editMode)
        return;
    m_backgroundPressed = true;
    m_flicking = false;
    m_pressPosition = position;
    m_pressContentX = m_contentX;
    m_flickSamples.clear();
}

void LaunchpadView::backgroundMoved(ui::PointF position)
{
    if (m_editMode || !m_backgroundPressed || pageTotal() == 0)
        return;
    const double dx = position.x - m_pressPosition.x;
    if (!m_flicking) {
        if (std::abs(dx) < kFlickThreshold)
            return;
        m_flicking = true;
        stopSwipe();
        m_slide.stop();
        m_swiping = true;
        m_pressContentX = m_contentX + dx;
    }
    double x = m_pressContentX - dx;
    const double maximum = pageX(pageTotal() - 1);
    if (x < 0)
        x /= 2;
    else if (x > maximum)
        x = maximum + (x - maximum) / 2;
    setContentX(x);
    const auto now = Clock::now();
    m_flickSamples.push_back({now, position.x});
    while (m_flickSamples.size() > 2 && now - m_flickSamples.front().first > std::chrono::milliseconds(100))
        m_flickSamples.erase(m_flickSamples.begin());
}

void LaunchpadView::backgroundReleased(ui::PointF position)
{
    if (m_editMode) {
        m_backgroundPressed = false;
        return;
    }
    if (!m_backgroundPressed)
        return;
    m_backgroundPressed = false;
    if (!m_flicking) {
        dismissRequested();
        return;
    }
    m_flicking = false;
    double velocity = 0;
    if (m_flickSamples.size() >= 2) {
        const auto &[t0, x0] = m_flickSamples.front();
        const double seconds = std::chrono::duration<double>(Clock::now() - t0).count();
        if (seconds > 0)
            velocity = (position.x - x0) / seconds;
    }
    int page = nearestPage();
    const int from = std::clamp(int(std::lround(m_pressContentX / std::max(1.0, geometry().width))), 0,
                                std::max(0, pageTotal() - 1));
    if (std::abs(velocity) > kFlickVelocity)
        page = std::clamp(velocity < 0 ? from + 1 : from - 1, 0, pageTotal() - 1);
    page = std::clamp(page, from - 1, from + 1);
    m_swiping = false;
    m_currentPage = page;
    m_indicator->setDots(pageTotal(), m_currentPage, m_shown);
    startSettle(kSlideDuration);
    slideTo(page);
}

void LaunchpadView::cellClicked(LaunchpadCell *cell, ui::MouseButton button, ui::PointF windowPosition)
{
    if (m_editMode) {
        if (button == ui::MouseButton::Left) {
            // Bulk delete goes into folders: a click on a folder opens it, and
            // the applications inside are checked for deletion like the rest.
            if (cell->isFolder())
                openFolder(cell->id());
            else
                toggleCellCheck(cell);
        }
        return;
    }
    if (button == ui::MouseButton::Left && cell->isFolder())
        openFolder(cell->id());
    else if (button == ui::MouseButton::Left)
        m_launchpad.applications().launch(cell->id());
    else if (button == ui::MouseButton::Right)
        openMenu(cell, windowPosition);
}

void LaunchpadView::openMenu(LaunchpadCell *cell, ui::PointF windowPosition)
{
    if (m_editMode)
        return;
    if (m_menu)
        m_menu->close();
    if (LaunchpadCell *previous = anyCell(m_menuId))
        previous->setMenuOpen(false);
    const std::string id = cell->id();
    m_menuId = id;
    auto menu = std::make_unique<ui::Menu>();
    Launchpad &launchpad = m_launchpad;
    LaunchpadModel &model = m_launchpad.applications();
    // The menu belongs to the view, so its actions may capture it.
    if (cell->isFolder()) {
        menu->addItem(tr("Open"), [this, id] { openFolder(id); });
        menu->addItem(tr("Rename"), [this, id] { openFolder(id, true); });
        menu->addItem(tr("Ungroup"), [&model, id] { model.ungroupFolder(id); });
    } else {
        menu->addItem(tr("Open"), [&launchpad, id] { launchpad.applications().launch(id); });
        if (!isSearching()) {
            const std::string current = model.folderOf(id);
            if (current.empty()) {
                menu->addItem(tr("New Folder"), [this, &model, id] {
                    const std::string created = model.createFolder(id, newFolderName(model));
                    if (!created.empty())
                        openFolder(created, true);
                });
            } else {
                menu->addItem(tr("Remove from Folder"), [&model, id] { model.removeFromFolder(id); });
            }
            ui::Menu *moveTo = nullptr;
            for (const LaunchpadItem &item : model.allItems()) {
                if (!item.isFolder() || item.id == current)
                    continue;
                if (!moveTo)
                    moveTo = menu->addSubmenu(tr("Move to Folder"));
                moveTo->addItem(item.name, [this, id, target = item.id] { merge(id, target); });
            }
        }
        menu->addItem(tr("Send to Desktop"), [&launchpad, id] { launchpad.applications().sendToDesktop(id); });
        const size_t sendToDock = menu->addItem(tr("Send to Dock"), [&launchpad, id] { launchpad.sendToDock(id); });
        const size_t removeFromDock =
                menu->addItem(tr("Remove from Dock"), [&launchpad, id] { launchpad.removeFromDock(id); });
        const bool pinned = m_launchpad.isPinnedInDock(id);
        menu->setItemVisible(sendToDock, !pinned);
        menu->setItemVisible(removeFromDock, pinned);
        menu->addSeparator();
        menu->addItem(tr("Info"), [this, id] { showInfo(id); });
        menu->addItem(tr("Delete App"), [this, id] { confirmDelete({id}); });
    }
    std::weak_ptr<bool> alive = m_alive;
    menu->onClosed = [this, alive, id] {
        if (alive.expired())
            return;
        if (LaunchpadCell *cell = anyCell(id))
            cell->setMenuOpen(false);
        if (m_menuId == id)
            m_menuId.clear();
    };
    if (m_availableGeometry)
        menu->setAvailableGeometry(*m_availableGeometry);
    m_menu = std::move(menu);
    m_menu->popup(window(), windowPosition);
    cell->setMenuOpen(m_menu->isOpen());
}

bool LaunchpadView::startCellDrag(LaunchpadCell *cell, ui::View *icon)
{
    // While a deletion runs the rows skip the hidden apps, so a reorder by
    // row would land in the wrong place.
    if (m_editMode || isSearching() || !m_draggedId.empty()
        || m_launchpad.applications().hasPendingRemoval())
        return false;
    ui::DragSource source;
    source.mimeTypes = {kDesktopIdMimeType};
    source.data = [id = cell->id()](const std::string &) { return id; };
    source.actions = ui::MoveAction;
    const double size = m_metrics.iconSize;
    source.hotSpot = {size / 2, size / 2};
    if (ui::Window *window = this->window()) {
        source.iconScale = window->scale();
        source.icon = cell->dragImage(source.iconScale);
    }
    std::weak_ptr<bool> alive = m_alive;
    source.onFinished = [this, alive](ui::DropAction action) {
        if (alive.expired())
            return;
        // A drop applies its pending move a loop turn later, after this.
        m_launchpad.applications().endReorder(action != ui::NoAction);
        endDrag();
    };
    if (!icon->startDrag(std::move(source)))
        return false;
    m_launchpad.applications().beginReorder();
    m_draggedId = cell->id();
    cell->setDragging(true);
    m_launchpad.setDragging(true);
    return true;
}

void LaunchpadView::endDrag()
{
    m_reorderTimer.stop();
    m_edgeTimer.stop();
    m_edge = 0;
    m_hoveredId.clear();
    m_reorderPending = false;
    setMergeTarget({});
    if (m_folder->isDetached())
        m_folder->close();
    if (m_draggedId.empty())
        return;
    const std::string id = std::exchange(m_draggedId, {});
    if (LaunchpadCell *cell = anyCell(id))
        cell->setDragging(false);
    m_launchpad.setDragging(false);
}

void LaunchpadView::requestMove(int to)
{
    // Captured now: the drag is over by the time a move asked for on drop
    // gets to run.
    m_pendingMoveId = m_draggedId;
    m_pendingMoveTo = to;
    m_pendingMoveFolder = m_folder->isOpen() ? m_folder->folder() : std::string();
    std::weak_ptr<bool> alive = m_alive;
    core::mainLoop()->post([this, alive] {
        if (!alive.expired())
            applyMove();
    });
}

void LaunchpadView::applyMove()
{
    const std::string id = std::exchange(m_pendingMoveId, {});
    const int to = std::exchange(m_pendingMoveTo, -1);
    const std::string folder = std::exchange(m_pendingMoveFolder, {});
    if (id.empty() || to < 0)
        return;
    LaunchpadModel &model = m_launchpad.applications();
    int from = -1;
    if (folder.empty()) {
        from = model.findById(id);
    } else if (const LaunchpadItem *item = model.item(folder)) {
        const auto &children = item->children;
        const auto found = std::find_if(children.begin(), children.end(),
                                        [&id](const LaunchpadItem &child) { return child.id == id; });
        if (found != children.end())
            from = int(found - children.begin());
    }
    if (from < 0 || from == to)
        return;
    startSettle(kSettleDuration);
    m_reorderAnimation.start();
    if (folder.empty())
        model.move(from, to);
    else
        model.moveInFolder(folder, from, to);
}

void LaunchpadView::requestMerge()
{
    const std::string id = m_draggedId;
    const std::string target = m_mergeTargetId;
    std::weak_ptr<bool> alive = m_alive;
    core::mainLoop()->post([this, alive, id, target] {
        if (!alive.expired())
            merge(id, target);
    });
}

void LaunchpadView::merge(const std::string &id, const std::string &target)
{
    LaunchpadModel &model = m_launchpad.applications();
    const LaunchpadItem *item = model.item(target);
    const bool created = item && !item->isFolder();
    const std::string folder = model.merge(id, target, newFolderName(model));
    // The model's signals have made the folder's cell by now.
    LaunchpadCell *cell = this->cell(folder);
    if (cell && m_shown)
        cell->playFolderAnimation(created);
}

bool LaunchpadView::canDrop(const ui::DropOffer &offer) const
{
    return offer.hasMimeType(kDesktopIdMimeType);
}

void LaunchpadView::dragEnter(const ui::DragEvent &event)
{
    updateDragTarget(event.position);
}

uint32_t LaunchpadView::dragUpdate(const ui::DragEvent &event)
{
    updateDragTarget(event.position);
    return ui::MoveAction;
}

void LaunchpadView::dragLeave()
{
    setMergeTarget({});
    m_reorderTimer.stop();
    m_reorderPending = false;
    m_hoveredId.clear();
    m_edgeTimer.stop();
    m_edge = 0;
}

uint32_t LaunchpadView::drop(const ui::DragEvent &event)
{
    updateDragTarget(event.position);
    m_reorderTimer.stop();
    m_edgeTimer.stop();
    m_edge = 0;
    if (!m_mergeTargetId.empty() && !m_draggedId.empty()) {
        requestMerge();
    } else if (m_reorderPending && !m_draggedId.empty()) {
        if (m_folder->isOpen()) {
            if (const LaunchpadCell *hovered = m_folder->cell(m_hoveredId))
                requestMove(hovered->index());
        } else if (const LaunchpadCell *hovered = cell(m_hoveredId)) {
            requestMove(hovered->page() * m_metrics.pageCount + hovered->index());
        }
    }
    setMergeTarget({});
    m_reorderPending = false;
    m_hoveredId.clear();
    return ui::MoveAction;
}

void LaunchpadView::setMergeTarget(const std::string &id)
{
    if (id == m_mergeTargetId)
        return;
    if (LaunchpadCell *previous = cell(m_mergeTargetId))
        previous->setMergeTarget(false);
    m_mergeTargetId = id;
    if (LaunchpadCell *target = cell(id))
        target->setMergeTarget(true);
}

void LaunchpadView::setHovered(const std::string &id)
{
    if (id == m_hoveredId)
        return;
    m_hoveredId = id;
    m_reorderPending = !id.empty();
    if (m_reorderPending)
        m_reorderTimer.start();
    else
        m_reorderTimer.stop();
}

bool LaunchpadView::updateFolderDragTarget(ui::PointF position)
{
    if (!m_folder->isOpen())
        return false;
    LaunchpadModel &model = m_launchpad.applications();
    const std::string folder = m_folder->folder();
    if (m_folder->panelRect().contains(position)) {
        const int edge = m_folder->edgeAt(position);
        if (edge != m_edge) {
            m_edge = edge;
            if (edge)
                m_edgeTimer.start();
            else
                m_edgeTimer.stop();
        }
        if (edge) {
            setHovered({});
            return true;
        }
        std::string hovered;
        const int index = m_folder->indexAt(position);
        const LaunchpadItem *item = model.item(folder);
        if (index >= 0 && item && size_t(index) < item->children.size())
            hovered = item->children[size_t(index)].id;
        setHovered(hovered);
        return true;
    }
    setHovered({});
    if (!m_draggedId.empty() && model.folderOf(m_draggedId) == folder) {
        m_folder->detach();
        model.removeFromFolder(m_draggedId);
    } else {
        m_folder->close();
    }
    return false;
}

void LaunchpadView::updateDragTarget(ui::PointF position)
{
    if (updateFolderDragTarget(position))
        return;

    int edge = 0;
    bool inEdge = false;
    if (m_shown && !isSearching() && pageTotal() > 1) {
        const double extra = m_metrics.gridArea.width() * (1 - LaunchpadMetrics::kContentWidthRatio) / 2;
        const double left = m_metrics.content.x() + extra;
        const double right = geometry().width - (m_metrics.content.x() + m_metrics.content.width()) + extra;
        if (position.x < left) {
            inEdge = true;
            edge = m_currentPage > 0 ? -1 : 0;
        } else if (position.x >= geometry().width - right) {
            inEdge = true;
            edge = m_currentPage < pageTotal() - 1 ? 1 : 0;
        }
    }
    if (edge != m_edge) {
        m_edge = edge;
        if (edge)
            m_edgeTimer.start();
        else
            m_edgeTimer.stop();
    }

    std::string hovered;
    std::string mergeTarget;
    if (!inEdge && !isSearching() && m_currentPage >= 0) {
        const base::Rect grid = m_metrics.pageGrid();
        const double x = position.x - (pageX(m_currentPage) - m_contentX);
        if (x >= grid.x() && position.y >= grid.y() && x < grid.x() + grid.width()
            && position.y < grid.y() + grid.height()) {
            const int column = int((x - grid.x()) / m_metrics.cellWidth);
            const int row = int((position.y - grid.y()) / m_metrics.cellHeight);
            const int index = m_currentPage * m_metrics.pageCount + row * m_metrics.columns + column;
            const auto &rows = m_launchpad.applications().rows();
            if (column < m_metrics.columns && row < m_metrics.rows && index < int(rows.size()))
                hovered = rows[size_t(index)].id;
            if (!hovered.empty() && hovered != m_draggedId && !m_draggedId.empty()
                && !LaunchpadItem::isFolderId(m_draggedId)) {
                const base::Rect slot = m_metrics.cellRect(index % m_metrics.pageCount);
                const ui::RectF icon = LaunchpadCell::iconRect(m_metrics);
                if (icon.contains({x - slot.x(), position.y - slot.y()})) {
                    mergeTarget = hovered;
                    hovered.clear();
                }
            }
        }
    }
    setMergeTarget(mergeTarget);
    setHovered(hovered);
}

void LaunchpadView::preloadIcons()
{
    m_preloadTimer.stop();
    ui::Window *window = this->window();
    if (!window || window->size().width <= 0)
        return;
    // Icons rasterise on the pool ahead of time: rasterising while a page
    // slides in stalls the slide.
    const LaunchpadMetrics metrics = LaunchpadMetrics::compute(
            base::Size(int(std::lround(window->size().width)), int(std::lround(window->size().height))),
            m_margins);
    std::vector<std::string> names;
    for (const LaunchpadItem &item : m_launchpad.applications().allItems()) {
        if (!item.isFolder())
            names.push_back(item.iconName.empty() ? "application-x-desktop" : item.iconName);
        for (const LaunchpadItem &child : item.children)
            names.push_back(child.iconName.empty() ? "application-x-desktop" : child.iconName);
    }
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    const std::string key = ui::Theme::current().iconTheme + "/" + std::to_string(metrics.iconSize) + "@"
            + std::to_string(window->scale());
    if (names.empty() || (names == m_preloadedNames && key == m_preloadedKey))
        return;
    m_preloadedNames = names;
    m_preloadedKey = key;
    std::weak_ptr<bool> alive = m_alive;
    FileThemeIcon::preload(std::move(names), metrics.iconSize, window->scale(), [this, alive] {
        if (!alive.expired())
            requestPaint();
    });
}

void LaunchpadView::retire(std::unique_ptr<ui::View> view)
{
    if (!view)
        return;
    m_retired.push_back(std::move(view));
    std::weak_ptr<bool> alive = m_alive;
    core::mainLoop()->post([this, alive] {
        if (!alive.expired())
            m_retired.clear();
    });
}

} // namespace cutefish::shell