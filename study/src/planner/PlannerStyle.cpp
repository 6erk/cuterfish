#include "PlannerStyle.h"

#include <QDateTime>
#include <QEnterEvent>
#include <QEvent>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QLayout>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QStyleOptionFocusRect>

#include "StudyStore.h"

namespace plannerui {

QFont uiFont(int pixelSize, int weight)
{
    QFont f(QStringLiteral("Inter"));
    if (!QFontDatabase::families().contains(QStringLiteral("Inter")))
        f.setFamily(QStringLiteral("Noto Sans"));
    f.setPixelSize(pixelSize);
    f.setWeight(QFont::Weight(weight));
    f.setStyleStrategy(QFont::PreferAntialias);
    return f;
}

QString prettyDate(const QDate &date, bool withWeekday)
{
    if (!date.isValid())
        return {};
    QLocale locale(QLocale::English, QLocale::UnitedKingdom);
    return locale.toString(date, withWeekday ? QStringLiteral("dddd, d MMMM") : QStringLiteral("d MMMM yyyy"));
}

QString countdownText(const QDate &date, const QDate &today)
{
    if (!date.isValid())
        return {};
    const qint64 days = today.daysTo(date);
    if (days < 0)
        return QStringLiteral("%1 day%2 ago").arg(-days).arg(days == -1 ? QString() : QStringLiteral("s"));
    if (days == 0)
        return QStringLiteral("Today");
    if (days == 1)
        return QStringLiteral("Tomorrow");
    return QStringLiteral("in %1 days").arg(days);
}

QString initialGreeting()
{
    const int hour = QTime::currentTime().hour();
    if (hour < 12)
        return QStringLiteral("Good morning");
    if (hour < 18)
        return QStringLiteral("Good afternoon");
    return QStringLiteral("Good evening");
}

// ---------------------------------------------------------------------------
// SoftButton

SoftButton::SoftButton(const QString &text, Kind kind, QWidget *parent)
    : QAbstractButton(parent)
    , m_kind(kind)
{
    setText(text);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_Hover, true);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    if (text.isEmpty())
        setAccessibleName(QStringLiteral("Button"));
    else
        setAccessibleName(text);
}

void SoftButton::setKind(Kind kind)
{
    m_kind = kind;
    update();
}

void SoftButton::setLeadingGlyph(const QString &glyph)
{
    m_glyph = glyph;
    updateGeometry();
    update();
}

void SoftButton::setCompact(bool compact)
{
    m_compact = compact;
    updateGeometry();
    update();
}

QSize SoftButton::sizeHint() const
{
    const QFontMetrics fm(uiFont(m_compact ? 12 : 13, 600));
    int width = fm.horizontalAdvance(text()) + (m_compact ? 24 : 30);
    if (!m_glyph.isEmpty())
        width += fm.horizontalAdvance(m_glyph) + 7;
    return {qMax(width, m_compact ? 30 : 44), m_compact ? 30 : 32};
}

QSize SoftButton::minimumSizeHint() const
{
    return sizeHint();
}

void SoftButton::enterEvent(QEnterEvent *event)
{
    m_hovered = true;
    update();
    QAbstractButton::enterEvent(event);
}

void SoftButton::leaveEvent(QEvent *event)
{
    m_hovered = false;
    update();
    QAbstractButton::leaveEvent(event);
}

void SoftButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF base = QRectF(rect()).adjusted(1.0, 1.0, -1.0, -1.0);
    const qreal radius = 9.0;   // same corner as the shell buttons
    const bool on = isEnabled();
    const bool down = isDown();
    const bool hot = m_hovered && !down;

    QColor fill;
    QColor border = Qt::transparent;
    QColor textColor;
    const bool dark = Theme::dark();

    switch (m_kind) {
    case Kind::Primary:
        fill = down ? accentHover().darker(112) : hot ? accentHover() : accent();
        textColor = Qt::white;
        break;
    case Kind::Secondary:
        if (dark)
            fill = down ? QColor(0x3B, 0x44, 0x56) : hot ? QColor(0x36, 0x3E, 0x4E, 255) : QColor(0x2E, 0x35, 0x43, 225);
        else
            fill = down ? QColor(0xDF, 0xE7, 0xF4, 240) : hot ? QColor(255, 255, 255, 255)
                                                                : QColor(255, 255, 255, 205);
        border = hot ? QColor(accent().red(), accent().green(), accent().blue(), 130) : hairline();
        textColor = ink();
        break;
    case Kind::Ghost:
        fill = down ? QColor(0x2F, 0x7C, 0xF6, 32) : hot ? QColor(0x2F, 0x7C, 0xF6, 20) : Qt::transparent;
        textColor = accent();
        break;
    case Kind::Danger:
        fill = down ? QColor(0xB9, 0x43, 0x40) : hot ? danger().darker(105) : danger();
        textColor = Qt::white;
        break;
    }

    if (!on) {
        fill.setAlpha(fill.alpha() / 2);
        textColor.setAlpha(110);
        border.setAlpha(border.alpha() / 2);
    }

    const QRectF body = down ? base.adjusted(0.7, 1.2, -0.7, -0.2) : base;
    p.setPen(border.alpha() > 0 ? QPen(border, 1.0) : Qt::NoPen);
    p.setBrush(fill);
    p.drawRoundedRect(body, radius, radius);

    if (hasFocus() && on) {
        QPen ring(QColor(0x2F, 0x7C, 0xF6, 120), 2.0);
        p.setPen(ring);
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(base.adjusted(-0.5, -0.5, 0.5, 0.5).adjusted(1.2, 1.2, -1.2, -1.2), radius, radius);
    }

    p.setPen(textColor);
    p.setFont(uiFont(m_compact ? 12 : 13, 600));
    const QFontMetrics fm(p.font());
    const int gap = m_glyph.isEmpty() ? 0 : fm.horizontalAdvance(m_glyph) + 7;
    const int total = fm.horizontalAdvance(text()) + gap;
    int x = int(qRound(body.center().x() - total / 2.0));
    if (!m_glyph.isEmpty()) {
        p.drawText(QRect(x, int(body.top()), fm.horizontalAdvance(m_glyph) + 2, int(body.height())),
                   Qt::AlignVCenter | Qt::AlignLeft, m_glyph);
        x += gap;
    }
    p.drawText(QRect(x, int(body.top()), fm.horizontalAdvance(text()) + 2, int(body.height())),
               Qt::AlignVCenter | Qt::AlignLeft, text());
}

// ---------------------------------------------------------------------------
// GlassCard

GlassCard::GlassCard(QWidget *parent, int radius)
    : QWidget(parent)
    , m_radius(radius)
{
    setAttribute(Qt::WA_StyledBackground, false);
}

void GlassCard::setTint(const QColor &tint)
{
    m_tint = tint;
    m_customTint = true;
    update();
}

void GlassCard::setCardPadding(int horizontal, int vertical)
{
    if (layout())
        layout()->setContentsMargins(horizontal + 2, vertical + 2, horizontal + 2, vertical + 6);
}

void GlassCard::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    QRectF card = QRectF(rect()).adjusted(2.0, 2.0, -2.0, -5.0);
    if (card.width() <= 4 || card.height() <= 4)
        return;

    // Three soft shadow rings reaching down, cheap enough for a low-RAM laptop.
    const bool dark = Theme::dark();
    p.setPen(Qt::NoPen);
    for (int i = 3; i >= 1; --i) {
        p.setBrush(dark ? QColor(0, 0, 0, 22 + (3 - i) * 8) : QColor(0x28, 0x3F, 0x66, 7 + (3 - i) * 3));
        const qreal grow = i * 1.3;
        p.drawRoundedRect(card.adjusted(-grow * 0.4, 1.0 + i * 0.9, grow * 0.4, grow),
                          m_radius + grow * 0.5, m_radius + grow * 0.5);
    }

    QColor fill = m_customTint ? m_tint : (dark ? QColor(0x26, 0x2C, 0x37, 238) : QColor(255, 255, 255, 228));
    p.setBrush(fill);
    p.setPen(QPen(dark ? QColor(0x3A, 0x42, 0x52, 230) : QColor(0xD5, 0xDE, 0xEC, 190), 1.0));
    p.drawRoundedRect(card, m_radius, m_radius);

    // Hairline light along the top edge, like Cutefish's glass plates.
    QLinearGradient gloss(card.topLeft(), card.topRight());
    gloss.setColorAt(0.0, QColor(255, 255, 255, 0));
    gloss.setColorAt(0.5, QColor(255, 255, 255, dark ? 34 : 150));
    gloss.setColorAt(1.0, QColor(255, 255, 255, 0));
    p.setPen(QPen(QBrush(gloss), 1.0));
    p.drawLine(QPointF(card.left() + m_radius, card.top() + 1.0),
               QPointF(card.right() - m_radius, card.top() + 1.0));
}

// ---------------------------------------------------------------------------
// CheckCircle

CheckCircle::CheckCircle(QWidget *parent)
    : QAbstractButton(parent)
{
    setCheckable(true);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_Hover, true);
    setAccessibleName(QStringLiteral("Mark done"));
}

QSize CheckCircle::sizeHint() const
{
    return {22, 22};
}

QSize CheckCircle::minimumSizeHint() const
{
    return {22, 22};
}

bool CheckCircle::event(QEvent *e)
{
    if (e->type() == QEvent::HoverEnter) {
        m_hovered = true;
        update();
    } else if (e->type() == QEvent::HoverLeave) {
        m_hovered = false;
        update();
    }
    return QAbstractButton::event(e);
}

void CheckCircle::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r = QRectF(rect()).adjusted(2.0, 2.0, -2.0, -2.0);
    if (isChecked()) {
        p.setPen(Qt::NoPen);
        p.setBrush(accent());
        p.drawEllipse(r);
        QPen tick(Qt::white, 1.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(tick);
        p.setBrush(Qt::NoBrush);
        QPainterPath path;
        path.moveTo(r.left() + r.width() * 0.26, r.top() + r.height() * 0.52);
        path.lineTo(r.left() + r.width() * 0.44, r.top() + r.height() * 0.70);
        path.lineTo(r.left() + r.width() * 0.76, r.top() + r.height() * 0.33);
        p.drawPath(path);
    } else {
        const QColor line = m_hovered ? accent() : (Theme::dark() ? QColor(0x7A, 0x85, 0x98) : QColor(0xA9, 0xB6, 0xC9));
        p.setPen(QPen(line, m_hovered ? 1.7 : 1.4));
        p.setBrush(m_hovered ? QColor(0x2F, 0x7C, 0xF6, 18) : Qt::transparent);
        p.drawEllipse(r.adjusted(0.7, 0.7, -0.7, -0.7));
    }
    if (hasFocus()) {
        p.setPen(QPen(QColor(0x2F, 0x7C, 0xF6, 110), 2.0));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));
    }
}

// ---------------------------------------------------------------------------
// EventRow

EventRow::EventRow(const StudyEvent &event, bool showDate, QWidget *parent)
    : QAbstractButton(parent)
    , m_showDate(showDate)
{
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_Hover, true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setEvent(event);
}

void EventRow::setEvent(const StudyEvent &event)
{
    m_id = event.id;
    m_title = event.title;
    m_kind = event.kind;
    m_subject = event.subject;
    m_location = event.location;
    m_date = event.date;
    m_start = event.startTime;
    m_end = event.endTime;
    m_done = event.done;
    setAccessibleName(event.title);
    updateGeometry();
    update();
}

QSize EventRow::sizeHint() const
{
    return {240, 48};
}

QSize EventRow::minimumSizeHint() const
{
    return {180, 48};
}

void EventRow::enterEvent(QEnterEvent *event)
{
    m_hovered = true;
    update();
    QAbstractButton::enterEvent(event);
}

void EventRow::leaveEvent(QEvent *event)
{
    m_hovered = false;
    update();
    QAbstractButton::leaveEvent(event);
}

void EventRow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    if (m_hovered || isDown()) {
        p.setPen(QPen(QColor(0x2F, 0x7C, 0xF6, isDown() ? 90 : 52), 1.0));
        p.setBrush(QColor(0x2F, 0x7C, 0xF6, isDown() ? 24 : 14));
        p.drawRoundedRect(r, 10, 10);
    }
    if (hasFocus()) {
        p.setPen(QPen(QColor(0x2F, 0x7C, 0xF6, 130), 1.6));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r.adjusted(0.8, 0.8, -0.8, -0.8), 9, 9);
    }

    const QColor kind = StudyStore::kindColor(m_kind);
    const qreal left = 12.0;
    const qreal top = r.top() + 8.0;

    // Small round kind swatch.
    p.setPen(Qt::NoPen);
    p.setBrush(kind);
    p.drawEllipse(QRectF(left, top + 4.0, 8.0, 8.0));

    const qreal textLeft = left + 18.0;
    const qreal right = r.right() - 10.0;

    QFont titleFont = uiFont(13, 600);
    QFont metaFont = uiFont(11, 500);
    QFont timeFont = uiFont(11, 600);
    const QFontMetrics tfm(titleFont);
    const QFontMetrics mfm(metaFont);
    const QFontMetrics timeFm(timeFont);

    const QString timeText = [&] {
        if (!m_start.isValid()) {
            if (m_showDate)
                return QLocale(QLocale::English).toString(m_date, QStringLiteral("d MMM"));
            return QStringLiteral("All day");
        }
        const QString start = m_start.toString(QStringLiteral("HH:mm"));
        const QString end = m_end.isValid() ? QStringLiteral("–") + m_end.toString(QStringLiteral("HH:mm")) : QString();
        return (m_showDate ? QLocale(QLocale::English).toString(m_date, QStringLiteral("d MMM")) + QStringLiteral(" · ") : QString())
                + start + end;
    }();
    const qreal timeWidth = timeFm.horizontalAdvance(timeText) + 8.0;

    // Time sits right aligned; title takes the room before it.
    p.setFont(timeFont);
    p.setPen(plannerui::muted());
    p.drawText(QRectF(right - timeWidth, r.top() + 9.0, timeWidth, 16.0), Qt::AlignRight | Qt::AlignVCenter,
               timeText);

    const qreal titleWidth = qMax(20.0, right - timeWidth - 8.0 - textLeft);
    p.setFont(titleFont);
    QColor titleColor = m_done ? faint() : ink();
    p.setPen(titleColor);
    const QString elidedTitle = tfm.elidedText(m_title, Qt::ElideRight, int(titleWidth));
    p.drawText(QRectF(textLeft, r.top() + 8.0, titleWidth, 18.0), Qt::AlignLeft | Qt::AlignVCenter, elidedTitle);
    if (m_done) {
        const qreal strikeY = r.top() + 17.5;
        const qreal w = qMin<qreal>(titleWidth, tfm.horizontalAdvance(elidedTitle));
        p.setPen(QPen(faint(), 1.0));
        p.drawLine(QPointF(textLeft, strikeY), QPointF(textLeft + w, strikeY));
    }

    QString meta;
    if (!m_subject.trimmed().isEmpty())
        meta = m_subject.trimmed();
    if (!m_location.trimmed().isEmpty())
        meta += (meta.isEmpty() ? QString() : QStringLiteral(" · ")) + m_location.trimmed();
    if (!meta.isEmpty()) {
        p.setFont(metaFont);
        p.setPen(m_done ? faint() : muted());
        const QString elidedMeta = mfm.elidedText(meta, Qt::ElideRight, int(titleWidth));
        p.drawText(QRectF(textLeft, r.top() + 25.0, titleWidth, 15.0), Qt::AlignLeft | Qt::AlignVCenter,
                   elidedMeta);
    }
}

} // namespace plannerui
