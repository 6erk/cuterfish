// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/notification/notification_centre.h"

#include <algorithm>
#include <array>
#include <ctime>
#include <map>

#include "base/i18n.h"
#include "core/main_loop.h"
#include "shell/notification/notification_card.h"
#include "shell/notification/notification_controls.h"
#include "shell/notification/notification_models.h"
#include "shell/notification/notification_settings.h"
#include "shell/shell.h"
#include "shell/shell_data.h"
#include "shell/shell_host.h"
#include "shell/shell_window.h"
#include "toolkit/compositor_colors.h"
#include "ui/application.h"
#include "ui/embedded_window.h"
#include "ui/keys.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/scroll_view.h"
#include "ui/theme.h"

using cutefish::i18n::tr;

namespace cutefish::shell {

static ui::Color cardInkColor()
{
    return ui::color(toolkit::CompositorColor::NotificationBannerSurface);
}

static render::GlassParams floatingGlass()
{
    const bool dark = ui::Theme::current().darkMode;
    render::GlassParams glass = dark ? popupGlass(0.17, 0.17, 0.19, 0.6) : popupGlass(1, 1, 1, 0.6);
    glass.auraSpread = float(NotificationCentre::kAuraSpread);
    if (dark) {
        glass.auraTint[0] = 0.04f;
        glass.auraTint[1] = 0.04f;
        glass.auraTint[2] = 0.06f;
        glass.auraTint[3] = 0.14f;
    } else {
        glass.auraTint[0] = 1.0f;
        glass.auraTint[1] = 1.0f;
        glass.auraTint[2] = 1.0f;
        glass.auraTint[3] = 0.08f;
    }
    return glass;
}

static base::RectF viewWindowRect(const ui::View *view)
{
    const ui::RectF local = view->localRect();
    const ui::PointF origin = view->mapToWindow({0, 0});
    return base::RectF(origin.x, origin.y, local.width, local.height);
}

class NotificationCentre::EmptyCard : public ui::View
{
public:
    explicit EmptyCard(std::string text)
    {
        m_label = addChild<ui::Label>(std::move(text));
        m_label->setWeight(500);
        m_label->setElide(ui::Label::Elide::None);
    }

    void setText(std::string text)
    {
        m_label->setText(std::move(text));
        requestLayout();
    }

    ui::RectF visualRect() const override { return floatingGlassVisualRect(localRect(), 1.0); }

protected:
    void layout() override
    {
        m_label->setFontSize(ui::Theme::current().fontPointSize * 4 / 3);
        m_label->setColor(ui::color(toolkit::CompositorColor::NotificationCentreEmptyText));
        const ui::SizeF size = m_label->sizeHint();
        m_label->setGeometry({(geometry().width - size.width) / 2, (geometry().height - size.height) / 2,
                              size.width, size.height});
    }

    void paint(ui::Painter &painter) override
    {
        paintFloatingGlassChrome(painter, localRect(), kRadius, ui::themeCorners(), 1.0);
    }

private:
    ui::Label *m_label = nullptr;
};

static constexpr double kCalendarGap = 10.0;
static constexpr double kCalendarHeight = 250.0;

struct CalendarDate {
    int year = 1970;
    int month = 0;
    int day = 1;
};

static std::tm calendarTm(int year, int month, int day)
{
    std::tm tm {};
    tm.tm_year = year - 1900;
    tm.tm_mon = month;
    tm.tm_mday = day;
    tm.tm_hour = 12;
    tm.tm_isdst = -1;
    std::mktime(&tm);
    return tm;
}

static CalendarDate todayLocal()
{
    const std::time_t now = std::time(nullptr);
    std::tm tm {};
    if (const std::tm *local = std::localtime(&now))
        tm = *local;
    return {tm.tm_year + 1900, tm.tm_mon, tm.tm_mday};
}

static std::string formatCalendarTime(const char *format, const std::tm &tm)
{
    char buffer[96];
    const std::size_t written = std::strftime(buffer, sizeof(buffer), format, &tm);
    if (written > 0)
        return std::string(buffer, written);
    return {};
}

static std::string monthTitle(int year, int month)
{
    const std::tm tm = calendarTm(year, month, 1);
    std::string text = formatCalendarTime("%B %Y", tm);
    if (!text.empty())
        return text;
    static const char *const names[] = {"January", "February", "March", "April", "May", "June", "July",
                                        "August", "September", "October", "November", "December"};
    return std::string(names[std::clamp(month, 0, 11)]) + " " + std::to_string(year);
}

static std::string weekdayName(int mondayIndex)
{
    // 2024-01-01 was a Monday.
    const std::tm tm = calendarTm(2024, 0, 1 + mondayIndex);
    std::string text = formatCalendarTime("%a", tm);
    if (text.empty()) {
        static const char *const names[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
        text = names[std::clamp(mondayIndex, 0, 6)];
    }
    return text;
}

static ui::Color calendarInk(double alpha = 1.0)
{
    return ui::Theme::current().darkMode ? rgba(1, 1, 1, alpha) : rgba(0.09, 0.11, 0.14, alpha);
}

static ui::Color calendarHoverTint(bool pressed)
{
    return ui::Theme::current().darkMode ? rgba(1, 1, 1, pressed ? 0.18 : 0.10)
                                        : rgba(0, 0, 0, pressed ? 0.12 : 0.06);
}

// The small month calendar at the top of the Notification Center, above the
// notification list. Weeks start on Monday; today wears the accent round.
class MiniCalendar final : public ui::View
{
public:
    static constexpr int kWeekdays = 7;
    static constexpr int kDays = 42;

    MiniCalendar()
    {
        setName("notification-calendar");
        setTracksHover(true);

        m_monthLabel = addChild<ui::Label>();
        m_monthLabel->setWeight(600);
        m_monthLabel->setElide(ui::Label::Elide::None);
        m_monthLabel->setTextAlignment(ui::Label::TextAlignment::Center);

        for (int i = 0; i < kWeekdays; ++i) {
            m_weekdayLabels[size_t(i)] = addChild<ui::Label>(weekdayName(i));
            m_weekdayLabels[size_t(i)]->setWeight(500);
            m_weekdayLabels[size_t(i)]->setElide(ui::Label::Elide::None);
            m_weekdayLabels[size_t(i)]->setTextAlignment(ui::Label::TextAlignment::Center);
        }
        for (ui::Label *&label : m_dayLabels) {
            label = addChild<ui::Label>();
            label->setWeight(500);
            label->setElide(ui::Label::Elide::None);
            label->setTextAlignment(ui::Label::TextAlignment::Center);
        }
        resetToToday();
    }

    void resetToToday()
    {
        const CalendarDate today = todayLocal();
        m_year = today.year;
        m_month = today.month;
        m_selected = true;
        m_selectedYear = today.year;
        m_selectedMonth = today.month;
        m_selectedDay = today.day;
        m_hoverIndex = -1;
        m_hoverButton = 0;
        refresh();
    }

    void retranslate()
    {
        for (int i = 0; i < kWeekdays; ++i)
            m_weekdayLabels[size_t(i)]->setText(weekdayName(i));
        refresh();
    }

    bool acceptsPointer() const override { return true; }
    ui::RectF visualRect() const override { return floatingGlassVisualRect(localRect(), 1.0); }

protected:
    void layout() override
    {
        const double px = ui::Theme::current().fontPointSize * 4 / 3;

        m_monthLabel->setFontSize(px);
        m_monthLabel->setColor(calendarInk(0.92));
        const ui::SizeF monthHint = m_monthLabel->sizeHint();
        const double side = kSidePad + kNavSize + 10.0;
        m_monthLabel->setGeometry({side, kHeaderTop + (kHeaderHeight - monthHint.height) / 2,
                                   std::max(0.0, geometry().width - 2 * side), monthHint.height});

        for (int i = 0; i < kWeekdays; ++i) {
            ui::Label *label = m_weekdayLabels[size_t(i)];
            label->setFontSize(px * 0.78);
            label->setColor(calendarInk(0.5));
            const ui::SizeF hint = label->sizeHint();
            const ui::RectF cell = weekdayRect(i);
            label->setGeometry({cell.x, cell.y + (cell.height - hint.height) / 2, cell.width, hint.height});
        }
        for (int i = 0; i < kDays; ++i) {
            ui::Label *label = m_dayLabels[size_t(i)];
            label->setFontSize(px * 0.94);
            const ui::SizeF hint = label->sizeHint();
            const ui::RectF cell = dayRect(i);
            label->setGeometry({cell.x, cell.y + (cell.height - hint.height) / 2, cell.width, hint.height});
        }
    }

    void paint(ui::Painter &painter) override
    {
        const ui::RectF bounds = localRect();
        if (bounds.width <= 0 || bounds.height <= 0)
            return;
        paintFloatingGlassChrome(painter, bounds, NotificationCentre::kRadius, ui::themeCorners(), 1.0);

        const double scale = painter.scale();
        const ui::Color ink = calendarInk(0.85);
        if (m_hoverButton == 1)
            painter.fillRoundedRect(prevRect(), 8, calendarHoverTint(false), ui::Corners::Circular);
        if (m_hoverButton == 2)
            painter.fillRoundedRect(nextRect(), 8, calendarHoverTint(false), ui::Corners::Circular);
        paintChevron(painter, prevRect(), true, ink, scale);
        paintChevron(painter, nextRect(), false, ink, scale);
        painter.drawHorizontalLine(gridLeft(), kWeekdayTop - 6, gridWidth(), calendarInk(0.10), 1);

        const ui::Color accent = ui::Theme::current().highlight;
        const CalendarDate today = todayLocal();
        for (int i = 0; i < kDays; ++i) {
            const CalendarDate &date = m_dates[size_t(i)];
            if (date.year != m_year || date.month != m_month)
                continue;
            const ui::RectF circle = dayCircleRect(i);
            const bool isToday = date.year == today.year && date.month == today.month && date.day == today.day;
            const bool isSelected = m_selected && date.year == m_selectedYear && date.month == m_selectedMonth
                    && date.day == m_selectedDay;
            if (isToday)
                painter.fillEllipse(circle, accent);
            else if (isSelected)
                painter.fillEllipse(circle, accent.withAlpha(0.18));
            else if (i == m_hoverIndex)
                painter.fillEllipse(circle, calendarHoverTint(false));
        }
    }

    void hoverChanged() override
    {
        m_hoverIndex = -1;
        m_hoverButton = 0;
        requestPaint();
    }

    void hoverMove(const ui::PointerEvent &event) override
    {
        int button = 0;
        if (prevRect().contains(event.position))
            button = 1;
        else if (nextRect().contains(event.position))
            button = 2;
        const int index = button == 0 ? dayAt(event.position) : -1;
        if (button != m_hoverButton || index != m_hoverIndex) {
            m_hoverButton = button;
            m_hoverIndex = index;
            requestPaint();
        }
    }

    void pointerPress(const ui::PointerEvent &event) override
    {
        if (event.button != ui::MouseButton::Left)
            return;
        if (prevRect().contains(event.position)) {
            shiftMonth(-1);
            return;
        }
        if (nextRect().contains(event.position)) {
            shiftMonth(1);
            return;
        }
        const int index = dayAt(event.position);
        if (index < 0)
            return;
        const CalendarDate date = m_dates[size_t(index)];
        m_selected = true;
        m_selectedYear = date.year;
        m_selectedMonth = date.month;
        m_selectedDay = date.day;
        if (date.year != m_year || date.month != m_month) {
            m_year = date.year;
            m_month = date.month;
            m_hoverIndex = -1;
        }
        refresh();
    }

private:
    static constexpr double kHeaderTop = 10.0;
    static constexpr double kHeaderHeight = 30.0;
    static constexpr double kNavSize = 28.0;
    static constexpr double kWeekdayTop = 44.0;
    static constexpr double kWeekdayHeight = 18.0;
    static constexpr double kGridTop = 66.0;
    static constexpr double kRowHeight = 29.0;
    static constexpr double kSidePad = 12.0;
    static constexpr double kDayDiameter = 28.0;

    double columnWidth() const { return (geometry().width - 2 * kSidePad) / kWeekdays; }
    double gridLeft() const { return kSidePad; }
    double gridWidth() const { return columnWidth() * kWeekdays; }

    ui::RectF prevRect() const
    {
        return {kSidePad, kHeaderTop + (kHeaderHeight - kNavSize) / 2, kNavSize, kNavSize};
    }

    ui::RectF nextRect() const
    {
        return {geometry().width - kSidePad - kNavSize, kHeaderTop + (kHeaderHeight - kNavSize) / 2, kNavSize,
                kNavSize};
    }

    ui::RectF weekdayRect(int index) const
    {
        const double cell = columnWidth();
        return {gridLeft() + index * cell, kWeekdayTop, cell, kWeekdayHeight};
    }

    ui::RectF dayRect(int index) const
    {
        const double cell = columnWidth();
        const int row = index / kWeekdays;
        const int column = index % kWeekdays;
        return {gridLeft() + column * cell, kGridTop + row * kRowHeight, cell, kRowHeight};
    }

    ui::RectF dayCircleRect(int index) const
    {
        const ui::RectF cell = dayRect(index);
        return {cell.x + (cell.width - kDayDiameter) / 2, cell.y + (cell.height - kDayDiameter) / 2, kDayDiameter,
                kDayDiameter};
    }

    int dayAt(ui::PointF point) const
    {
        if (point.y < kGridTop)
            return -1;
        const int row = int((point.y - kGridTop) / kRowHeight);
        if (row < 0 || row > 5)
            return -1;
        const double cell = columnWidth();
        const double relative = point.x - gridLeft();
        if (relative < 0 || relative >= cell * kWeekdays)
            return -1;
        return row * kWeekdays + int(relative / cell);
    }

    static void paintChevron(ui::Painter &painter, const ui::RectF &rect, bool left, ui::Color color, double scale)
    {
        const double cx = rect.x + rect.width / 2;
        const double cy = rect.y + rect.height / 2;
        // The tip of a left chevron "<" sits to the left of its open ends.
        const double dir = left ? 1.0 : -1.0;
        constexpr double halfWidth = 3.2;
        constexpr double halfHeight = 5.5;
        painter.drawLine({cx + dir * halfWidth, cy - halfHeight}, {cx - dir * halfWidth, cy}, color, 1.9 * scale);
        painter.drawLine({cx - dir * halfWidth, cy}, {cx + dir * halfWidth, cy + halfHeight}, color, 1.9 * scale);
    }

    void shiftMonth(int delta)
    {
        int month = m_month + delta;
        while (month < 0) {
            month += 12;
            --m_year;
        }
        while (month > 11) {
            month -= 12;
            ++m_year;
        }
        m_month = month;
        m_hoverIndex = -1;
        refresh();
    }

    void refresh()
    {
        m_monthLabel->setText(monthTitle(m_year, m_month));
        const std::tm first = calendarTm(m_year, m_month, 1);
        const int leading = (first.tm_wday + 6) % 7;
        const CalendarDate today = todayLocal();
        for (int i = 0; i < kDays; ++i) {
            const std::tm tm = calendarTm(m_year, m_month, 1 + i - leading);
            const CalendarDate date {tm.tm_year + 1900, tm.tm_mon, tm.tm_mday};
            m_dates[size_t(i)] = date;
            ui::Label *label = m_dayLabels[size_t(i)];
            label->setText(std::to_string(date.day));
            const bool inMonth = date.year == m_year && date.month == m_month;
            const bool isToday = inMonth && date.year == today.year && date.month == today.month && date.day == today.day;
            const bool isSelected = m_selected && inMonth && date.year == m_selectedYear
                    && date.month == m_selectedMonth && date.day == m_selectedDay;
            if (isToday)
                label->setColor(ui::Color {255, 255, 255, 255});
            else if (isSelected)
                label->setColor(ui::Theme::current().highlight.withAlpha(0.95));
            else if (!inMonth)
                label->setColor(calendarInk(0.32));
            else
                label->setColor(calendarInk(0.92));
        }
        requestLayout();
        requestPaint();
    }

    ui::Label *m_monthLabel = nullptr;
    std::array<ui::Label *, kWeekdays> m_weekdayLabels {};
    std::array<ui::Label *, kDays> m_dayLabels {};
    std::array<CalendarDate, kDays> m_dates {};
    int m_year = 1970;
    int m_month = 0;
    bool m_selected = false;
    int m_selectedYear = 1970;
    int m_selectedMonth = 0;
    int m_selectedDay = 1;
    int m_hoverIndex = -1;
    int m_hoverButton = 0;
};

class NotificationCentre::List : public ui::View
{
public:
    List(NotificationCentre *centre, ui::Window *window)
        : m_centre(centre)
        , m_bottom(window)
    {
        m_bottom.onChanged = [this] {
            if (parent())
                parent()->requestLayout();
            requestLayout();
            m_centre->invalidateBackdrop();
        };
    }

    void setTargetBottom(double bottom) { m_bottom.setTarget(bottom, m_centre->m_motion); }
    double bottom() const { return m_bottom.value(); }

    double heightForWidth(double) const override { return m_bottom.value() + kShadowPad; }
    ui::SizeF sizeHint() const override { return {0, heightForWidth(0)}; }

private:
    NotificationCentre *m_centre;
    Tween m_bottom;
};

class NotificationCentre::Content : public ui::View
{
public:
    explicit Content(NotificationCentre *centre)
        : m_centre(centre)
    {
    }

protected:
    void layout() override
    {
        const double width = geometry().width;
        const double top = kMargin;
        // Do Not Disturb toggle: right-aligned in the header.
        PillButton *dnd = m_centre->m_dnd;
        const double dndWidth = dnd->preferredWidth();
        const double dndX = kCardX + kCardWidth - dndWidth;
        dnd->setGeometry({dndX, top, dndWidth, kPillHeight});

        // The delete-all trash button sits on the left, next to Do Not Disturb.
        // It grows to the left when it opens into its Clear pill.
        ClearButton *clear = m_centre->m_clear;
        const double clearWidth = clear->currentWidth();
        const double clearX = dndX - 8.0 - clearWidth;
        clear->setGeometry({clearX, top, clearWidth, clear->buttonHeight()});

        GlassPill *title = m_centre->m_titlePill;
        const double maxTitleWidth = std::max(0.0, clearX - 8.0 - kCardX);
        title->setGeometry({kCardX, top, title->preferredWidth(maxTitleWidth), kPillHeight});

        // The month calendar sits under the header pills, and the list under it.
        const double calendarTop = top + kPillHeight + kCalendarGap;
        if (m_centre->m_calendar)
            m_centre->m_calendar->setGeometry({kCardX, calendarTop, double(kCardWidth), kCalendarHeight});

        const double scrollTop = calendarTop + kCalendarHeight + kCalendarGap;
        const ui::RectF list {0, scrollTop, width, std::max(0.0, geometry().height - scrollTop)};
        m_centre->m_scroll->setGeometry(list);

        m_centre->m_empty->setGeometry({kCardX, scrollTop + 4.0, double(kCardWidth), kEmptyHeight});
        m_centre->invalidateBackdrop();
    }

    void paint(ui::Painter &) override
    {
        const uint64_t generation = ui::Theme::generation();
        if (generation != m_theme) {
            m_theme = generation;
            for (Row *row : m_centre->m_rows)
                row->card()->setSurfaceColor(cardInkColor());
        }
        m_centre->syncBackdrop();
    }

private:
    NotificationCentre *m_centre;
    uint64_t m_theme = 0;
};

NotificationCentre::NotificationCentre(Shell *shell, NotificationHistory &history, NotificationBanners &banners)
    : m_shell(shell)
    , m_history(history)
    , m_banners(banners)
    , m_motionTimer(core::mainLoop())
    , m_removalTimer(core::mainLoop())
    , m_timeTimer(core::mainLoop())
{
    m_motionTimer.setSingleShot(true);
    m_motionTimer.onTimeout = [this] { m_motion = false; };
    m_removalTimer.setSingleShot(true);
    m_removalTimer.setInterval(kRemovalDelay);
    m_removalTimer.onTimeout = [this] { commitRemovals(); };
    m_timeTimer.setInterval(std::chrono::minutes(1));
    m_timeTimer.onTimeout = [this] { m_history.updateTime(); };

    m_subscriptions.push_back(history.rowsInserted.connect([this](int first, int count) { insertRows(first, count); }));
    m_subscriptions.push_back(history.rowsRemoved.connect([this](int first, int count) { removeRows(first, count); }));
    m_subscriptions.push_back(history.rowMoved.connect([this](int from, int to) { moveRow(from, to); }));
    m_subscriptions.push_back(history.dataChanged.connect([this](int first, int last) { updateRows(first, last); }));
    m_subscriptions.push_back(history.modelReset.connect([this] { resetRows(); }));
    m_subscriptions.push_back(shell->windowManager()->outputsChanged.connect([this] {
        if (!m_open || !m_parent)
            return;
        const Placement placement = placementFor(m_parent, m_placedGeometry.topLeft());
        if (placement.geometry.size() != m_geometry.size()) {
            m_geometry = placement.geometry;
            m_window->resize({double(m_geometry.width()), double(m_geometry.height())});
        }
    }));
    m_subscriptions.push_back(ui::Application::instance()->languageChanged.connect([this] { retranslate(); }));
    m_subscriptions.push_back(banners.settings().doNotDisturbChanged.connect([this] { updateDndButton(); }));
}

NotificationCentre::~NotificationCentre()
{
    *m_alive = false;
    m_subscriptions.clear();
    if (m_open)
        m_banners.setBannersSuppressed(false);
    destroyWindow();
}

ShellWindow *NotificationCentre::shellWindow() const
{
    if (!m_window || !m_open)
        return nullptr;
    return m_shell->host()->windowFor(static_cast<ui::EmbeddedWindow *>(m_window.get()));
}

NotificationCentre::Placement NotificationCentre::placementFor(ShellWindow *parent, const base::Point &position) const
{
    Placement placement;
    placement.parent = parent;
    const Shell::Output *output = m_shell->output(parent ? parent->outputName() : std::string());
    if (!output)
        return placement;
    const base::Rect screen = output->bounds;
    const base::Rect area = m_shell->workArea(*output);
    int cardX = position.x();
    if (cardX + kCardWidth + kMargin > screen.x() + screen.width())
        cardX = screen.x() + screen.width() - kCardWidth - kMargin;
    cardX = std::max(cardX, screen.x() + kShadowPad);
    placement.geometry = base::Rect(cardX - kShadowPad, area.y(), kWidth, area.height());
    return placement;
}

void NotificationCentre::toggle(ShellWindow *parent, const base::Point &position)
{
    if (m_open)
        close();
    else
        open(parent, position);
}

void NotificationCentre::open(ShellWindow *parent, const base::Point &position)
{
    if (!parent || !parent->window() || !parent->isShown())
        return;
    const Placement placement = placementFor(parent, position);
    if (placement.geometry.isEmpty())
        return;
    if (m_open) {
        if (placement.parent == m_parent && placement.geometry == m_geometry)
            return;
        close();
    }
    // A popup's place is fixed when it is made: another place takes a new one.
    if (!m_window || placement.parent != m_parent || placement.geometry != m_geometry)
        build(placement);
    m_placedGeometry = base::Rect(position, base::Size(1, 1));

    m_open = true;
    m_banners.setBannersSuppressed(true);
    m_history.updateTime();
    m_scroll->setScrollPosition({0, 0});
    if (m_calendar)
        m_calendar->resetToToday();
    m_window->show();
    relayout();
    invalidateBackdrop();
    m_timeTimer.start();
    openChanged();
}

void NotificationCentre::close()
{
    if (!m_open)
        return;
    m_open = false;
    m_timeTimer.stop();
    if (m_window)
        m_window->hide();
    onHidden();
    m_banners.setBannersSuppressed(false);
    openChanged();
}

void NotificationCentre::onHidden()
{
    m_motion = false;
    m_motionTimer.stop();
    if (m_removalTimer.isActive()) {
        m_removalTimer.stop();
        commitRemovals();
    }
    disarmClears(std::nullopt);
    m_expanded.clear();
    for (Row *row : m_rows)
        row->setDetailed(false);
    relayout();
    pruneHeaders();
}

void NotificationCentre::updateDndButton()
{
    if (!m_dnd)
        return;
    const bool on = m_banners.settings().doNotDisturb();
    m_dnd->setText(on ? tr("Do Not Disturb: On") : tr("Do Not Disturb"));
    m_dnd->setActive(on);
    if (m_content)
        m_content->requestLayout();
    // Only safe once build() has created every child the layout pass reads.
    if (m_window && m_content && m_scroll && m_list && m_titlePill && m_clear && m_empty && m_calendar)
        relayout();
}

void NotificationCentre::retranslate()
{
    if (!m_window)
        return;
    m_titlePill->setText(tr("Notification Center"));
    if (m_calendar)
        m_calendar->retranslate();
    updateDndButton();
    m_empty->setText(tr("No Notifications"));
    for (GroupHeader *header : m_headers)
        header->retranslate();
    m_history.updateTime();
    m_content->requestLayout();
    relayout();
}

void NotificationCentre::destroyWindow()
{
    m_rows.clear();
    m_headers.clear();
    m_content = nullptr;
    m_titlePill = nullptr;
    m_calendar = nullptr;
    m_dnd = nullptr;
    m_clear = nullptr;
    m_scroll = nullptr;
    m_list = nullptr;
    m_empty = nullptr;
    m_window.reset();
    m_parent = nullptr;
}

void NotificationCentre::build(const Placement &placement)
{
    destroyWindow();
    m_parent = placement.parent;
    m_geometry = placement.geometry;

    const base::Rect parent = m_parent->geometry();
    ui::PopupPlacement popup;
    popup.anchorRect = {double(m_geometry.x() - parent.x()), double(m_geometry.y() - parent.y()), 1, 1};
    popup.anchor = ui::PopupAnchor::TopLeft;
    popup.gravity = ui::PopupAnchor::BottomRight;
    popup.flipX = popup.flipY = popup.slide = false;
    m_window = ui::Window::createPopup(m_parent->window(), popup, true);
    ui::Window *window = m_window.get();

    auto content = std::make_unique<Content>(this);
    m_content = content.get();
    m_titlePill = content->addChild<GlassPill>(tr("Notification Center"));
    m_dnd = content->addChild<PillButton>(tr("Do Not Disturb"));
    m_dnd->setFloatingGlass(true);
    m_dnd->onClicked = [this] {
        auto &settings = m_banners.settings();
        settings.setDoNotDisturb(!settings.doNotDisturb());
    };
    m_calendar = content->addChild<MiniCalendar>();
    m_clear = content->addChild<ClearButton>(window, ClearButton::Kind::Trash);
    m_clear->setFloatingGlass(true);
    m_clear->onClicked = [this] { dismissRows([](const Row &) { return true; }); };
    m_clear->onWidthChanged = [this] {
        m_content->requestLayout();
        invalidateBackdrop();
    };
    m_scroll = content->addChild<ui::ScrollView>();
    m_scroll->setElastic(false);
    m_scroll->onScrolled = [this] { invalidateBackdrop(); };
    m_list = m_scroll->setContent<List>(this, window);
    m_empty = content->addChild<EmptyCard>(tr("No Notifications"));
    m_window->setContentView(std::move(content));
    m_window->resize({double(m_geometry.width()), double(m_geometry.height())});

    m_window->onCloseRequested = [this] { close(); };
    m_window->addShortcut(0, ui::key::Escape, [this] { close(); });
    m_window->onPointerPressed = [this](ui::PointF position, ui::MouseButton button) {
        if (disarmClears(position))
            return;
        if (button == ui::MouseButton::Left && !hitsFloatingElement(position))
            close();
    };

    resetRows();
    updateDndButton();
}

// Whatever moves the glass also repaints the window, whose paint syncs it once
// per frame, in the commit that carries that frame.
void NotificationCentre::invalidateBackdrop()
{
    m_backdropDirty = true;
}

void NotificationCentre::syncBackdrop()
{
    ShellWindow *window = shellWindow();
    if (!window || !m_content)
        return;
    const render::GlassParams glass = floatingGlass();
    if (!m_backdropDirty && glass == m_backdropGlass)
        return;
    m_backdropDirty = false;
    m_backdropGlass = glass;

    std::vector<render::BackdropItem> items;
    if (m_liveCount == 0 && m_empty && m_empty->isVisible()) {
        const base::RectF rect = viewWindowRect(m_empty);
        if (!rect.isEmpty())
            items.push_back({rect, kRadius, 1.0f, false, {}});
    } else {
        const base::RectF scrollClip = viewWindowRect(m_scroll);
        if (!scrollClip.isEmpty()) {
            for (auto it = m_rows.rbegin(); it != m_rows.rend(); ++it)
                (*it)->appendBackdrop(items, scrollClip);
            for (const GroupHeader *header : m_headers)
                header->appendBackdrop(items, scrollClip);
        }
    }
    // The month calendar card shows above the list.
    if (m_calendar && m_calendar->isVisible()) {
        const base::RectF rect = viewWindowRect(m_calendar);
        if (!rect.isEmpty())
            items.push_back({rect, kRadius, 1.0f, false, {}});
    }
    // The header pills always show: title, Do Not Disturb toggle and Clear.
    if (m_titlePill && m_titlePill->isVisible()) {
        const base::RectF rect = viewWindowRect(m_titlePill);
        if (!rect.isEmpty())
            items.push_back({rect, rect.height() / 2.0, 1.0f, true, {}});
    }
    if (m_dnd && m_dnd->isVisible()) {
        const base::RectF rect = viewWindowRect(m_dnd);
        if (!rect.isEmpty())
            items.push_back({rect, rect.height() / 2.0, 1.0f, true, {}});
    }
    if (m_clear && m_clear->isVisible()) {
        const base::RectF rect = viewWindowRect(m_clear);
        if (!rect.isEmpty())
            items.push_back({rect, rect.height() / 2.0, 1.0f, true, {}});
    }

    window->setBackgroundBlurItems(items, glass);
}

NotificationCentre::Row *NotificationCentre::makeRow(int index)
{
    auto row = std::make_unique<Row>(this, m_window.get());
    row->setNotification(m_history.notifications()[size_t(index)], m_history.createdText(index));
    Row *view = row.get();
    m_list->addChild(std::move(row));
    view->place();
    return view;
}

void NotificationCentre::insertRows(int first, int count)
{
    if (!m_window)
        return;
    for (int index = first; index < first + count; ++index)
        m_rows.insert(m_rows.begin() + index, makeRow(index));
    scheduleLayout();
}

void NotificationCentre::removeRows(int first, int count)
{
    if (!m_window)
        return;
    for (int index = first; index < first + count && index < int(m_rows.size()); ++index)
        m_list->takeChild(m_rows[size_t(index)]);
    m_rows.erase(m_rows.begin() + first, m_rows.begin() + std::min(int(m_rows.size()), first + count));
    scheduleLayout();
}

void NotificationCentre::moveRow(int from, int to)
{
    if (!m_window || from < 0 || from >= int(m_rows.size()) || to < 0 || to >= int(m_rows.size()))
        return;
    Row *row = m_rows[size_t(from)];
    m_rows.erase(m_rows.begin() + from);
    m_rows.insert(m_rows.begin() + to, row);
    scheduleLayout();
}

void NotificationCentre::updateRows(int first, int last)
{
    if (!m_window)
        return;
    for (int index = first; index <= last && index < int(m_rows.size()); ++index)
        m_rows[size_t(index)]->setNotification(m_history.notifications()[size_t(index)],
                                               m_history.createdText(index));
}

void NotificationCentre::resetRows()
{
    if (!m_window)
        return;
    for (Row *row : m_rows)
        m_list->takeChild(row);
    m_rows.clear();
    for (int index = 0; index < m_history.count(); ++index)
        m_rows.push_back(makeRow(index));
    scheduleLayout();
}

void NotificationCentre::scheduleLayout()
{
    if (m_layoutScheduled)
        return;
    m_layoutScheduled = true;
    core::mainLoop()->post([this, alive = m_alive] {
        if (!*alive)
            return;
        m_layoutScheduled = false;
        relayout();
    });
}

void NotificationCentre::relayout()
{
    if (!m_window)
        return;
    if (m_inLayout) {
        m_layoutDirty = true;
        return;
    }
    m_inLayout = true;
    int passes = 0;
    do {
        m_layoutDirty = false;
        layoutPass();
    } while (m_layoutDirty && ++passes < 4);
    m_inLayout = false;
    invalidateBackdrop();
}

void NotificationCentre::layoutPass()
{
    std::map<std::string, int> live;
    std::map<std::string, int> present;
    for (Row *row : m_rows) {
        if (!row->dismissing)
            ++live[row->groupKey()];
        if (!row->gone)
            ++present[row->groupKey()];
    }

    const double viewTop = m_scroll->scrollPosition().y;
    const double viewBottom = viewTop + m_scroll->geometry().height;

    double y = kListTopPad;
    std::map<std::string, bool> leads;
    std::set<std::string> headers;
    int liveTotal = 0;

    for (size_t i = 0; i < m_rows.size(); ++i) {
        Row *row = m_rows[i];
        const std::string &key = row->groupKey();
        const int count = live.count(key) ? live[key] : 0;
        const bool expanded = count > 1 && isExpanded(key);

        if (!leads.count(key)) {
            leads[key] = false;
            if (isExpanded(key) && present[key] > 1) {
                GroupHeader *header = headerFor(key);
                header->setAppName(row->notification().appName);
                if (!header->isShown() && !header->isVisible())
                    header->placed = false;
                header->moveTo(y, m_motion && header->placed);
                header->placed = true;
                header->setShown(expanded);
                headers.insert(key);
                y += header->targetHeight();
            }
        }

        const bool lead = !row->dismissing && !leads[key];
        if (lead)
            leads[key] = true;

        if (!row->dismissing) {
            row->lead = lead;
            row->groupExpanded = expanded;
            row->stackCount = lead ? count - 1 : 0;
        }
        const bool animate = m_motion && row->placed && row->isSeenWithin(viewTop, viewBottom, y);
        row->apply(animate);
        row->moveTo(y, animate);
        row->placed = true;

        y += row->targetHeight();
        if (!row->gone)
            ++liveTotal;
    }

    for (GroupHeader *header : m_headers) {
        if (!headers.count(header->groupKey()))
            header->setShown(false);
    }

    for (auto it = m_rows.rbegin(); it != m_rows.rend(); ++it)
        m_list->raiseChild(*it);
    for (GroupHeader *header : m_headers)
        m_list->raiseChild(header);

    m_list->setTargetBottom(y);
    m_scroll->requestLayout();
    m_liveCount = liveTotal;
    const bool hasItems = liveTotal > 0;
    m_titlePill->setVisible(true);
    if (m_calendar)
        m_calendar->setVisible(true);
    if (m_dnd)
        m_dnd->setVisible(true);
    m_clear->setVisible(hasItems);
    if (!hasItems)
        m_clear->reset();
    m_scroll->setVisible(hasItems);
    m_empty->setVisible(!hasItems);
}

NotificationCentre::GroupHeader *NotificationCentre::headerFor(const std::string &key)
{
    for (GroupHeader *header : m_headers) {
        if (header->groupKey() == key)
            return header;
    }
    auto header = std::make_unique<GroupHeader>(this, m_window.get(), key);
    GroupHeader *view = header.get();
    m_list->addChild(std::move(header));
    m_headers.push_back(view);
    return view;
}

void NotificationCentre::pruneHeaders()
{
    for (auto it = m_headers.begin(); it != m_headers.end();) {
        if ((*it)->isShown()) {
            ++it;
            continue;
        }
        m_list->takeChild(*it);
        it = m_headers.erase(it);
    }
}

void NotificationCentre::setExpanded(const std::string &key, bool expanded)
{
    beginMotion();
    if (expanded)
        m_expanded.insert(key);
    else
        m_expanded.erase(key);
    relayout();
}

void NotificationCentre::beginMotion(std::chrono::milliseconds duration)
{
    m_motion = true;
    std::chrono::nanoseconds interval = duration;
    if (m_motionTimer.isActive())
        interval = std::max(interval, m_motionTimer.interval());
    m_motionTimer.start(interval);
}

void NotificationCentre::dismissRows(const std::function<bool(const Row &)> &predicate)
{
    beginMotion(kRemovalDelay + std::chrono::milliseconds(50));
    for (Row *row : m_rows) {
        if (!row->dismissing && predicate(*row)) {
            row->dismissing = true;
            row->apply(m_motion);
            row->startGoneTimer();
        }
    }
    relayout();
    m_removalTimer.start();
}

void NotificationCentre::dismissGroup(const std::string &key)
{
    dismissRows([&key](const Row &row) { return row.groupKey() == key; });
}

void NotificationCentre::toggleDetail(Row *row)
{
    beginMotion();
    row->setDetailed(!row->isDetailed());
    relayout();
}

void NotificationCentre::commitRemovals()
{
    std::vector<int> indexes;
    bool everything = true;
    for (size_t i = 0; i < m_rows.size(); ++i) {
        if (m_rows[i]->dismissing)
            indexes.push_back(int(i));
        else
            everything = false;
    }
    if (indexes.empty())
        return;
    if (everything)
        m_history.clearAll();
    else
        m_history.remove(indexes);

    std::set<std::string> groups;
    for (Row *row : m_rows) {
        if (isExpanded(row->groupKey()))
            groups.insert(row->groupKey());
    }
    m_expanded = std::move(groups);
}

bool NotificationCentre::disarmClears(std::optional<ui::PointF> windowPoint)
{
    if (!m_window)
        return false;
    const ui::PointF point = windowPoint.value_or(ui::PointF {-1e9, -1e9});
    bool disarmed = false;
    const bool clearWasArmed = m_clear->isArmed();
    m_clear->disarmUnless(point);
    disarmed = disarmed || (clearWasArmed && !m_clear->isArmed());
    for (Row *row : m_rows)
        disarmed = row->disarmUnless(point) || disarmed;
    for (GroupHeader *header : m_headers)
        disarmed = header->disarmUnless(point) || disarmed;
    return disarmed;
}

bool NotificationCentre::hitsFloatingElement(ui::PointF windowPoint) const
{
    if (m_calendar && m_calendar->isVisible()
        && m_calendar->localRect().contains(m_calendar->mapFromWindow(windowPoint)))
        return true;
    if (m_titlePill && m_titlePill->isVisible()
        && m_titlePill->localRect().contains(m_titlePill->mapFromWindow(windowPoint)))
        return true;
    if (m_dnd && m_dnd->isVisible()
        && m_dnd->localRect().contains(m_dnd->mapFromWindow(windowPoint)))
        return true;
    if (m_liveCount == 0)
        return m_empty && m_empty->isVisible()
                && m_empty->localRect().contains(m_empty->mapFromWindow(windowPoint));
    if (m_clear && m_clear->isVisible()
        && m_clear->localRect().contains(m_clear->mapFromWindow(windowPoint)))
        return true;
    if (m_scroll && m_scroll->geometry().contains(windowPoint)) {
        if (m_list->heightForWidth(kWidth) > m_scroll->geometry().height && windowPoint.x >= kCardX + kCardWidth)
            return true;
        for (const GroupHeader *header : m_headers) {
            if (header->containsWindowPoint(windowPoint))
                return true;
        }
        for (const Row *row : m_rows) {
            if (row->containsWindowPoint(windowPoint))
                return true;
        }
    }
    return false;
}

} // namespace cutefish::shell
