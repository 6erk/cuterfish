#include "CalendarWidget.h"

#include <QDateTime>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>

#include "PlannerStyle.h"

namespace {

constexpr int kGridDays = 42;

QString weekdayShort(int dayOfWeek)
{
    static const char *names[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
    return QString::fromLatin1(names[qBound(1, dayOfWeek, 7) - 1]);
}

bool sameMonth(const QDate &a, const QDate &b)
{
    return a.isValid() && b.isValid() && a.year() == b.year() && a.month() == b.month();
}

} // namespace

CalendarWidget::CalendarWidget(StudyStore *store, QWidget *parent)
    : QWidget(parent)
    , m_store(store)
{
    const QDate today = QDate::currentDate();
    m_month = QDate(today.year(), today.month(), 1);
    m_selected = today;
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_Hover, true);
    setCursor(Qt::ArrowCursor);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMinimumSize(minimumSizeHint());
    if (m_store)
        connect(m_store, &StudyStore::eventsChanged, this, [this] { refresh(); });
}

void CalendarWidget::setMonth(const QDate &anyDayInMonth)
{
    if (!anyDayInMonth.isValid())
        return;
    const QDate first(anyDayInMonth.year(), anyDayInMonth.month(), 1);
    if (first != m_month) {
        m_month = first;
        invalidate();
    }
}

void CalendarWidget::setCompact(bool compact)
{
    if (m_compact == compact)
        return;
    m_compact = compact;
    invalidate();
    updateGeometry();
    setMinimumSize(minimumSizeHint());
}

void CalendarWidget::setSelectedDate(const QDate &date)
{
    if (!date.isValid() || date == m_selected)
        return;
    m_selected = date;
    if (!sameMonth(date, m_month)) {
        m_month = QDate(date.year(), date.month(), 1);
        m_layoutDirty = true;
    }
    update();
}

void CalendarWidget::refresh()
{
    invalidate();
}

void CalendarWidget::invalidate()
{
    m_layoutDirty = true;
    update();
}

QSize CalendarWidget::sizeHint() const
{
    return m_compact ? QSize(318, 300) : QSize(660, 584);
}

QSize CalendarWidget::minimumSizeHint() const
{
    return m_compact ? QSize(250, 268) : QSize(430, 410);
}

void CalendarWidget::changeMonth(int delta)
{
    if (delta == 0)
        return;
    const int day = qBound(1, m_selected.day(), 28);
    m_month = m_month.addMonths(delta);
    QDate next = m_month.addDays(day - 1);
    if (next.month() != m_month.month())
        next = m_month.addDays(m_month.daysInMonth() - 1);
    if (sameMonth(QDate::currentDate(), m_month))
        next = QDate::currentDate();
    const bool changed = next != m_selected;
    m_selected = next;
    invalidate();
    if (changed)
        emit dateSelected(m_selected);
}

void CalendarWidget::activateDay(const QDate &date)
{
    if (!date.isValid())
        return;
    m_selected = date;
    if (!sameMonth(date, m_month))
        m_month = QDate(date.year(), date.month(), 1);
    invalidate();
    emit dateSelected(m_selected);
}

void CalendarWidget::rebuildLayout() const
{
    m_layoutDirty = false;
    m_cardRect = QRectF(rect()).adjusted(2.0, 2.0, -2.0, -5.0);
    if (m_cardRect.width() <= 8 || m_cardRect.height() <= 8)
        return;

    const qreal pad = m_compact ? 12.0 : 16.0;
    const QRectF content = m_cardRect.adjusted(pad, pad - 1.0, -pad, -pad + 1.0);
    const qreal headerHeight = m_compact ? 32.0 : 40.0;
    m_headerRect = QRectF(content.left(), content.top(), content.width(), headerHeight);

    const qreal actionSize = m_compact ? 26.0 : 30.0;
    const qreal arrowGap = m_compact ? 4.0 : 6.0;
    m_nextRect = QRectF(content.right() - actionSize, m_headerRect.center().y() - actionSize / 2.0,
                        actionSize, actionSize);
    m_prevRect = QRectF(m_nextRect.left() - arrowGap - actionSize, m_nextRect.top(), actionSize, actionSize);
    if (m_compact) {
        m_todayRect = QRectF();
    } else {
        const qreal todayWidth = 60.0;
        m_todayRect = QRectF(m_prevRect.left() - 10.0 - todayWidth, m_headerRect.center().y() - 14.0,
                             todayWidth, 28.0);
    }
    const qreal titleRight = (m_compact ? m_prevRect.left() : m_todayRect.left()) - 4.0;
    m_titleRect = QRectF(content.left(), m_headerRect.top(), qMax(10.0, titleRight - content.left()),
                         headerHeight);

    const qreal weekHeight = m_compact ? 20.0 : 26.0;
    const QRectF weekRect(content.left(), m_headerRect.bottom() + (m_compact ? 0.0 : 2.0), content.width(),
                          weekHeight);
    m_gridRect = QRectF(content.left(), weekRect.bottom() + (m_compact ? 2.0 : 4.0), content.width(),
                        qMax(10.0, content.bottom() - weekRect.bottom() - (m_compact ? 2.0 : 4.0)));

    m_cellRects.clear();
    m_cellDates.clear();
    m_pills.clear();
    m_eventsByDay.clear();
    m_cellRects.reserve(kGridDays);
    m_cellDates.reserve(kGridDays);
    m_pills.resize(kGridDays);

    const QDate first(m_month.year(), m_month.month(), 1);
    const int offset = (first.dayOfWeek() + 6) % 7; // Monday first.
    const QDate gridStart = first.addDays(-offset);
    const qreal cellW = m_gridRect.width() / 7.0;
    const qreal cellH = m_gridRect.height() / 6.0;

    for (int i = 0; i < kGridDays; ++i) {
        const int col = i % 7;
        const int row = i / 7;
        const QRectF cell(m_gridRect.left() + col * cellW, m_gridRect.top() + row * cellH, cellW, cellH);
        m_cellRects.push_back(cell);
        m_cellDates.push_back(gridStart.addDays(i));
    }

    if (m_store) {
        const QDate rangeStart = m_cellDates.first();
        const QDate rangeEnd = m_cellDates.last();
        for (const StudyEvent &e : m_store->eventsInRange(rangeStart, rangeEnd)) {
            if (e.kind == QStringLiteral("task") && e.done)
                continue;
            m_eventsByDay[e.date].push_back(e);
        }
    }

    if (m_compact)
        return;

    for (int i = 0; i < kGridDays; ++i) {
        const QDate date = m_cellDates.at(i);
        if (!sameMonth(date, m_month))
            continue;
        const auto it = m_eventsByDay.constFind(date);
        if (it == m_eventsByDay.constEnd())
            continue;
        const QRectF cell = m_cellRects.at(i);
        const qreal pillX = cell.left() + 5.0;
        const qreal pillW = qMax(10.0, cell.width() - 10.0);
        const qreal pillH = 17.0;
        qreal y = cell.top() + 30.0;
        const int maxPills = qBound(1, int((cell.height() - 30.0 - pillH) / (pillH + 3.0)) + 1, 3);
        const int count = qMin(it->size(), maxPills);
        for (int n = 0; n < count; ++n) {
            const StudyEvent &e = it->at(n);
            Pill pill;
            pill.rect = QRectF(pillX, y, pillW, pillH);
            pill.eventId = e.id;
            m_pills[i].push_back(pill);
            y += pillH + 3.0;
        }
    }
}

int CalendarWidget::cellAt(const QPointF &pos) const
{
    if (m_layoutDirty)
        rebuildLayout();
    for (int i = 0; i < m_cellRects.size(); ++i) {
        if (m_cellRects.at(i).contains(pos))
            return i;
    }
    return -1;
}

CalendarWidget::Action CalendarWidget::actionAt(const QPointF &pos) const
{
    if (m_layoutDirty)
        rebuildLayout();
    if (m_prevRect.contains(pos))
        return Action::Prev;
    if (m_nextRect.contains(pos))
        return Action::Next;
    if (m_todayRect.isValid() && !m_todayRect.isEmpty() && m_todayRect.contains(pos))
        return Action::Today;
    return Action::None;
}

void CalendarWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (m_layoutDirty)
        rebuildLayout();
    const QPointF pos = event->position();
    const Action action = actionAt(pos);
    const int cell = action == Action::None ? cellAt(pos) : -1;
    int eventId = -1;
    if (cell >= 0 && cell < m_pills.size()) {
        for (const Pill &pill : m_pills.at(cell)) {
            if (pill.rect.contains(pos)) {
                eventId = pill.eventId;
                break;
            }
        }
    }
    if (action != m_hoverAction || cell != m_hoverCell || eventId != m_hoverEventId) {
        m_hoverAction = action;
        m_hoverCell = cell;
        m_hoverEventId = eventId;
        update();
    }
    setCursor((action != Action::None || eventId >= 0) ? Qt::PointingHandCursor : Qt::ArrowCursor);
    QWidget::mouseMoveEvent(event);
}

void CalendarWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    if (m_layoutDirty)
        rebuildLayout();
    const QPointF pos = event->position();
    const Action action = actionAt(pos);
    if (action == Action::Prev) {
        changeMonth(-1);
        return;
    }
    if (action == Action::Next) {
        changeMonth(1);
        return;
    }
    if (action == Action::Today) {
        const QDate today = QDate::currentDate();
        m_month = QDate(today.year(), today.month(), 1);
        activateDay(today);
        return;
    }
    const int cell = cellAt(pos);
    if (cell < 0 || cell >= m_cellDates.size())
        return;
    if (cell < m_pills.size()) {
        for (const Pill &pill : m_pills.at(cell)) {
            if (pill.rect.contains(pos)) {
                emit eventActivated(pill.eventId);
                return;
            }
        }
    }
    activateDay(m_cellDates.at(cell));
    setFocus();
}

void CalendarWidget::leaveEvent(QEvent *event)
{
    if (m_hoverCell != -1 || m_hoverAction != Action::None || m_hoverEventId != -1) {
        m_hoverCell = -1;
        m_hoverAction = Action::None;
        m_hoverEventId = -1;
        update();
    }
    setCursor(Qt::ArrowCursor);
    QWidget::leaveEvent(event);
}

void CalendarWidget::resizeEvent(QResizeEvent *event)
{
    m_layoutDirty = true;
    QWidget::resizeEvent(event);
}

void CalendarWidget::keyPressEvent(QKeyEvent *event)
{
    switch (event->key()) {
    case Qt::Key_Left:
        activateDay(m_selected.addDays(-1));
        return;
    case Qt::Key_Right:
        activateDay(m_selected.addDays(1));
        return;
    case Qt::Key_Up:
        activateDay(m_selected.addDays(-7));
        return;
    case Qt::Key_Down:
        activateDay(m_selected.addDays(7));
        return;
    case Qt::Key_PageUp:
        changeMonth(-1);
        return;
    case Qt::Key_PageDown:
        changeMonth(1);
        return;
    case Qt::Key_Home:
        activateDay(QDate::currentDate());
        return;
    default:
        QWidget::keyPressEvent(event);
    }
}

void CalendarWidget::paintEvent(QPaintEvent *)
{
    if (m_layoutDirty)
        rebuildLayout();
    if (m_cardRect.width() <= 8 || m_cardRect.height() <= 8)
        return;

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    // Card with a soft layered lift (same recipe as the other planner cards).
    const bool dark = plannerui::dark();
    p.setPen(Qt::NoPen);
    for (int i = 3; i >= 1; --i) {
        p.setBrush(dark ? QColor(0, 0, 0, 22 + (3 - i) * 8) : QColor(0x28, 0x3F, 0x66, 7 + (3 - i) * 3));
        const qreal grow = i * 1.3;
        p.drawRoundedRect(m_cardRect.adjusted(-grow * 0.4, 1.0 + i * 0.9, grow * 0.4, grow), 16.0 + grow * 0.5,
                          16.0 + grow * 0.5);
    }
    p.setBrush(dark ? QColor(0x26, 0x2C, 0x37, 238) : QColor(255, 255, 255, 228));
    p.setPen(QPen(dark ? QColor(0x3A, 0x42, 0x52, 230) : QColor(0xD5, 0xDE, 0xEC, 190), 1.0));
    p.drawRoundedRect(m_cardRect, 16.0, 16.0);

    const bool focusVisible = hasFocus();
    const QDate today = QDate::currentDate();

    // Header title.
    const QLocale locale(QLocale::English, QLocale::UnitedKingdom);
    const QString title = locale.toString(m_month, QStringLiteral("MMMM yyyy"));
    p.setFont(plannerui::uiFont(m_compact ? 15 : 18, 700));
    p.setPen(plannerui::ink());
    const QFontMetrics titleFm(p.font());
    const QString elidedTitle = titleFm.elidedText(title, Qt::ElideRight, int(m_titleRect.width()));
    p.drawText(m_titleRect, Qt::AlignLeft | Qt::AlignVCenter, elidedTitle);

    // Header buttons.
    const auto drawCircleButton = [&](const QRectF &r, bool hovered, const QString &glyph) {
        if (!r.isValid() || r.isEmpty())
            return;
        const QColor fill = hovered ? QColor(plannerui::accent().red(), plannerui::accent().green(), plannerui::accent().blue(), 26)
                                    : (dark ? QColor(255, 255, 255, 18) : QColor(0xFF, 0xFF, 0xFF, 150));
        const QColor line = hovered ? QColor(plannerui::accent().red(), plannerui::accent().green(), plannerui::accent().blue(), 110)
                                    : (dark ? QColor(0x3A, 0x42, 0x52, 220) : QColor(0xD5, 0xDE, 0xEC, 220));
        p.setPen(QPen(line, 1.0));
        p.setBrush(fill);
        p.drawEllipse(r);
        p.setFont(plannerui::uiFont(m_compact ? 15 : 17, 600));
        p.setPen(hovered ? plannerui::accent() : plannerui::ink());
        // Draw a clean chevron instead of a font glyph so the shape is stable.
        QPainterPath chevron;
        const QPointF c = r.center();
        const qreal s = m_compact ? 3.2 : 3.8;
        const bool left = glyph == QStringLiteral("left");
        const bool down = glyph == QStringLiteral("down");
        if (down) {
            chevron.moveTo(c.x() - s * 1.2, c.y() - s * 0.45);
            chevron.lineTo(c.x(), c.y() + s * 0.75);
            chevron.lineTo(c.x() + s * 1.2, c.y() - s * 0.45);
        } else if (left) {
            chevron.moveTo(c.x() + s * 0.45, c.y() - s * 1.2);
            chevron.lineTo(c.x() - s * 0.75, c.y());
            chevron.lineTo(c.x() + s * 0.45, c.y() + s * 1.2);
        } else {
            chevron.moveTo(c.x() - s * 0.45, c.y() - s * 1.2);
            chevron.lineTo(c.x() + s * 0.75, c.y());
            chevron.lineTo(c.x() - s * 0.45, c.y() + s * 1.2);
        }
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(hovered ? plannerui::accent() : plannerui::ink(), 1.7, Qt::SolidLine, Qt::RoundCap,
                      Qt::RoundJoin));
        p.drawPath(chevron);
    };
    drawCircleButton(m_prevRect, m_hoverAction == Action::Prev, QStringLiteral("left"));
    drawCircleButton(m_nextRect, m_hoverAction == Action::Next, QStringLiteral("right"));
    if (!m_compact && !m_todayRect.isEmpty()) {
        const bool hot = m_hoverAction == Action::Today;
        p.setPen(QPen(hot ? QColor(plannerui::accent().red(), plannerui::accent().green(), plannerui::accent().blue(), 110)
                          : (dark ? QColor(0x3A, 0x42, 0x52, 220) : QColor(0xD5, 0xDE, 0xEC, 220)), 1.0));
        p.setBrush(hot ? QColor(plannerui::accent().red(), plannerui::accent().green(), plannerui::accent().blue(), 26)
                       : (dark ? QColor(255, 255, 255, 18) : QColor(255, 255, 255, 150)));
        p.drawRoundedRect(m_todayRect, m_todayRect.height() / 2.0, m_todayRect.height() / 2.0);
        p.setFont(plannerui::uiFont(12, 600));
        p.setPen(hot ? plannerui::accent() : plannerui::ink());
        p.drawText(m_todayRect, Qt::AlignCenter, QStringLiteral("Today"));
    }

    // Weekday strip.
    p.setFont(plannerui::uiFont(m_compact ? 10 : 11, 600));
    for (int col = 0; col < 7; ++col) {
        const QRectF cell = m_cellRects.at(col);
        const QRectF labelRect(cell.left(), m_headerRect.bottom() + (m_compact ? 0.0 : 2.0), cell.width(),
                               m_compact ? 20.0 : 26.0);
        p.setPen(col >= 5 ? plannerui::faint() : plannerui::muted());
        p.drawText(labelRect, Qt::AlignCenter, weekdayShort(col + 1));
    }

    // Separator between weekdays and the day grid.
    QColor sep = plannerui::hairline();
    sep.setAlpha(130);
    p.setPen(QPen(sep, 1.0));
    p.drawLine(QPointF(m_gridRect.left() + 2.0, m_gridRect.top() - (m_compact ? 1.0 : 2.5)),
               QPointF(m_gridRect.right() - 2.0, m_gridRect.top() - (m_compact ? 1.0 : 2.5)));

    for (int i = 0; i < m_cellRects.size(); ++i) {
        const QRectF cell = m_cellRects.at(i);
        const QDate date = m_cellDates.at(i);
        const bool inMonth = sameMonth(date, m_month);
        const bool selected = date == m_selected;
        const bool isToday = date == today;
        const bool hovered = i == m_hoverCell && m_hoverAction == Action::None;

        if (m_compact) {
            if (hovered && !selected) {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(0x2F, 0x7C, 0xF6, 14));
                const qreal side = qMin(cell.width() - 6.0, cell.height() - 4.0);
                p.drawRoundedRect(QRectF(cell.center().x() - side / 2.0, cell.top() + 2.0, side,
                                         qMin(side, 26.0)),
                                  9.0, 9.0);
            }
            const qreal numSide = 22.0;
            const QRectF numRect(cell.center().x() - numSide / 2.0, cell.top() + 2.0, numSide, numSide);
            if (selected) {
                p.setPen(Qt::NoPen);
                p.setBrush(plannerui::accent());
                p.drawEllipse(numRect);
            } else if (isToday) {
                p.setPen(QPen(plannerui::accent(), 1.5));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(numRect.adjusted(0.7, 0.7, -0.7, -0.7));
            }
            p.setFont(plannerui::uiFont(12, selected || isToday ? 700 : 500));
            p.setPen(selected ? QColor(Qt::white) : isToday ? plannerui::accent()
                                         : inMonth ? plannerui::ink() : plannerui::faint());
            p.drawText(numRect, Qt::AlignCenter, QString::number(date.day()));

            if (inMonth) {
                const auto it = m_eventsByDay.constFind(date);
                if (it != m_eventsByDay.constEnd() && !it->isEmpty()) {
                    const int total = it->size();
                    const int dots = qMin(total, 4);
                    const qreal dotSize = 4.5;
                    const qreal gap = 3.0;
                    const qreal totalW = dots * dotSize + (dots - 1) * gap;
                    qreal x = cell.center().x() - totalW / 2.0;
                    const qreal y = cell.bottom() - 7.5;
                    p.setPen(Qt::NoPen);
                    for (int d = 0; d < dots; ++d) {
                        p.setBrush(StudyStore::kindColor(it->at(d).kind));
                        p.drawEllipse(QRectF(x, y, dotSize, dotSize));
                        x += dotSize + gap;
                    }
                }
            }
            if (focusVisible && selected) {
                p.setPen(QPen(QColor(0x2F, 0x7C, 0xF6, 110), 1.6));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(QRectF(cell.center().x() - 15.0, cell.top() + 0.5, 30.0, 25.0));
            }
            continue;
        }

        // Full planner cell.
        const QRectF body = cell.adjusted(2.0, 2.0, -2.0, -2.0);
        if (inMonth && hovered && !selected) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0x2F, 0x7C, 0xF6, 11));
            p.drawRoundedRect(body, 9.0, 9.0);
        }
        if (inMonth && selected) {
            p.setPen(QPen(QColor(0x2F, 0x7C, 0xF6, 95), 1.0));
            p.setBrush(QColor(0x2F, 0x7C, 0xF6, 16));
            p.drawRoundedRect(body, 9.0, 9.0);
            if (focusVisible) {
                p.setPen(QPen(QColor(0x2F, 0x7C, 0xF6, 120), 1.6));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(body.adjusted(1.0, 1.0, -1.0, -1.0), 8.0, 8.0);
            }
        }

        const QRectF dayRect(cell.left() + 10.0, cell.top() + 5.0, 28.0, 20.0);
        if (isToday && inMonth) {
            const QRectF circle(cell.left() + 8.0, cell.top() + 4.0, 24.0, 24.0);
            p.setPen(Qt::NoPen);
            p.setBrush(plannerui::accent());
            p.drawEllipse(circle);
            p.setFont(plannerui::uiFont(12, 700));
            p.setPen(Qt::white);
            p.drawText(circle, Qt::AlignCenter, QString::number(date.day()));
        } else {
            p.setFont(plannerui::uiFont(13, selected ? 700 : 500));
            p.setPen(!inMonth ? plannerui::faint()
                             : selected ? plannerui::accent() : plannerui::ink());
            p.drawText(dayRect, Qt::AlignLeft | Qt::AlignVCenter, QString::number(date.day()));
        }

        if (!inMonth)
            continue;

        const auto it = m_eventsByDay.constFind(date);
        int total = 0;
        if (it != m_eventsByDay.constEnd()) {
            total = it->size();
            const QVector<Pill> &pills = m_pills.at(i);
            for (int n = 0; n < pills.size() && n < it->size(); ++n) {
                const StudyEvent &e = it->at(n);
                const Pill &pill = pills.at(n);
                const QColor kind = StudyStore::kindColor(e.kind);
                const bool pillHover = pill.eventId == m_hoverEventId;
                QColor fill = kind;
                fill.setAlpha(pillHover ? 62 : 34);
                p.setPen(QPen(QColor(kind.red(), kind.green(), kind.blue(), pillHover ? 120 : 55), 1.0));
                p.setBrush(fill);
                p.drawRoundedRect(pill.rect, 6.0, 6.0);

                // Colour dot + title, kept readable on the tinted plate.
                p.setPen(Qt::NoPen);
                p.setBrush(kind);
                p.drawEllipse(QRectF(pill.rect.left() + 5.0, pill.rect.center().y() - 2.5, 5.0, 5.0));
                p.setFont(plannerui::uiFont(10, 600));
                p.setPen(plannerui::ink());
                const QRectF textRect(pill.rect.left() + 13.0, pill.rect.top(), pill.rect.width() - 17.0,
                                      pill.rect.height());
                const QString label = QFontMetrics(p.font()).elidedText(e.title, Qt::ElideRight, int(textRect.width()));
                p.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, label);
            }
        }
        if (total > m_pills.at(i).size()) {
            p.setFont(plannerui::uiFont(10, 600));
            p.setPen(plannerui::muted());
            const QRectF moreRect(cell.left() + 8.0, cell.bottom() - 16.0, cell.width() - 14.0, 13.0);
            p.drawText(moreRect, Qt::AlignRight | Qt::AlignVCenter,
                       QStringLiteral("+%1 more").arg(total - m_pills.at(i).size()));
        }
    }
}
