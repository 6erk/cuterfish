#include "PenTray.h"

#include <QAction>
#include <QContextMenuEvent>
#include <QHelpEvent>
#include <QLinearGradient>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>

#include <algorithm>
#include <cmath>

namespace {

constexpr int kItemW = 32;
constexpr int kItemH = 44;
constexpr int kPadX = 4;
constexpr int kPadY = 2;
constexpr int kTrayH = kItemH + kPadY * 2;

const QColor kAccent(0x2F, 0x7C, 0xF6);

} // namespace

PenTray::PenTray(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("pdfPenTray"));
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);

    m_pens = {
        {Kind::Pen, QColor(QStringLiteral("#1B1F2A")), 1.4, QStringLiteral("Ink pen"),
         QStringLiteral("Ink pen. Click to pick it up. Right-click for thin, medium or thick.")},
        {Kind::Pen, QColor(QStringLiteral("#1A5FD0")), 1.4, QStringLiteral("Blue pen"),
         QStringLiteral("Blue pen. Click to pick it up. Right-click for thin, medium or thick.")},
        {Kind::Pen, QColor(QStringLiteral("#D93036")), 1.4, QStringLiteral("Red pen"),
         QStringLiteral("Red pen. Click to pick it up. Right-click for thin, medium or thick.")},
        {Kind::Highlighter, QColor(QStringLiteral("#FFE066")), 0.0, QStringLiteral("Yellow highlighter"),
         QStringLiteral("Yellow highlighter. Drag over text to highlight it. Drag over empty space for a free highlight.")},
        {Kind::Highlighter, QColor(QStringLiteral("#FF9CB5")), 0.0, QStringLiteral("Pink highlighter"),
         QStringLiteral("Pink highlighter. Drag over text to highlight it. Drag over empty space for a free highlight.")},
        {Kind::Eraser, QColor(QStringLiteral("#FF8FA8")), 11.0, QStringLiteral("Eraser"),
         QStringLiteral("Eraser. Rub over ink strokes and free highlights to remove them. Right-click for size.")},
    };
    // Size only after the pens exist: sizeHint() counts them.
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setFixedSize(sizeHint());
}

int PenTray::penIndex(Kind kind) const
{
    for (int i = 0; i < m_pens.size(); ++i) {
        if (m_pens.at(i).kind == kind)
            return i;
    }
    return -1;
}

QPoint PenTray::itemCenter(int index) const
{
    if (index < 0 || index >= m_pens.size())
        return {};
    return itemRect(index).center().toPoint();
}

void PenTray::setActiveIndex(int index)
{
    const int clamped = (index >= 0 && index < m_pens.size()) ? index : -1;
    if (m_active == clamped)
        return;
    m_active = clamped;
    update();
}

QSize PenTray::sizeHint() const
{
    return QSize(kPadX * 2 + kItemW * int(m_pens.size()), kTrayH);
}

QSize PenTray::minimumSizeHint() const
{
    return sizeHint();
}

QRectF PenTray::itemRect(int index) const
{
    return QRectF(kPadX + index * kItemW, kPadY, kItemW, kItemH);
}

int PenTray::indexAt(const QPointF &pos) const
{
    for (int i = 0; i < m_pens.size(); ++i) {
        if (itemRect(i).contains(pos))
            return i;
    }
    return -1;
}

void PenTray::paintPen(QPainter &p, const QRectF &item, const PenInfo &pen, double lift) const
{
    const QRectF r = item.translated(0, -lift);
    const double cx = r.center().x();
    const double top = r.top();
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);

    if (pen.kind == Kind::Pen) {
        // Barrel.
        const QRectF barrel(cx - 5.2, top + 9.0, 10.4, 24.0);
        QLinearGradient shade(barrel.topLeft(), barrel.topRight());
        shade.setColorAt(0.0, pen.color.lighter(122));
        shade.setColorAt(0.35, pen.color);
        shade.setColorAt(1.0, pen.color.darker(118));
        p.setPen(QPen(pen.color.darker(135), 0.7));
        p.setBrush(shade);
        p.drawRoundedRect(barrel, 3.4, 3.4);
        // Clip.
        p.setPen(Qt::NoPen);
        p.setBrush(pen.color.darker(150));
        p.drawRoundedRect(QRectF(cx + 2.6, top + 10.6, 1.9, 9.5), 0.9, 0.9);
        // Ferrule ring.
        p.setPen(QPen(QColor(0, 0, 0, 34), 0.6));
        p.setBrush(QColor(QStringLiteral("#EEF1F6")));
        p.drawRoundedRect(QRectF(cx - 4.7, top + 32.2, 9.4, 2.6), 1.0, 1.0);
        // Nib cone.
        QPainterPath nib;
        nib.moveTo(cx - 4.3, top + 34.8);
        nib.lineTo(cx + 4.3, top + 34.8);
        nib.lineTo(cx + 1.0, top + 42.4);
        nib.lineTo(cx - 1.0, top + 42.4);
        nib.closeSubpath();
        p.setPen(QPen(QColor(0, 0, 0, 44), 0.6));
        p.setBrush(QColor(QStringLiteral("#F7F9FC")));
        p.drawPath(nib);
        // Tip.
        QPainterPath tip;
        tip.moveTo(cx - 1.9, top + 39.2);
        tip.lineTo(cx + 1.9, top + 39.2);
        tip.lineTo(cx + 1.0, top + 42.3);
        tip.lineTo(cx - 1.0, top + 42.3);
        tip.closeSubpath();
        p.setPen(Qt::NoPen);
        p.setBrush(pen.color);
        p.drawPath(tip);
    } else if (pen.kind == Kind::Highlighter) {
        // Fat barrel.
        const QRectF barrel(cx - 7.0, top + 11.5, 14.0, 20.5);
        QLinearGradient shade(barrel.topLeft(), barrel.topRight());
        shade.setColorAt(0.0, pen.color.lighter(112));
        shade.setColorAt(0.4, pen.color);
        shade.setColorAt(1.0, pen.color.darker(108));
        p.setPen(QPen(pen.color.darker(120), 0.7));
        p.setBrush(shade);
        p.drawRoundedRect(barrel, 3.2, 3.2);
        // Cap band.
        p.setPen(Qt::NoPen);
        p.setBrush(pen.color.darker(112));
        p.save();
        p.setClipRect(QRectF(cx - 7.2, top + 11.3, 14.4, 5.6));
        p.drawRoundedRect(barrel, 3.2, 3.2);
        p.restore();
        p.setPen(QPen(QColor(255, 255, 255, 130), 0.8));
        p.drawLine(QPointF(cx - 6.4, top + 17.2), QPointF(cx + 6.4, top + 17.2));
        // Chisel tip.
        QPainterPath chisel;
        chisel.moveTo(cx - 6.2, top + 31.6);
        chisel.lineTo(cx + 6.2, top + 31.6);
        chisel.lineTo(cx + 4.2, top + 41.4);
        chisel.lineTo(cx - 3.2, top + 41.4);
        chisel.closeSubpath();
        p.setPen(QPen(pen.color.darker(125), 0.7));
        p.setBrush(pen.color);
        p.drawPath(chisel);
        // Darker marker edge.
        p.setPen(Qt::NoPen);
        p.setBrush(pen.color.darker(140));
        p.save();
        p.setClipPath(chisel);
        p.drawRect(QRectF(cx - 4.2, top + 39.4, 9.0, 2.4));
        p.restore();
    } else {
        // Eraser: a tilted two-tone block.
        p.save();
        p.translate(cx, top + 26.5);
        p.rotate(-24.0);
        QPainterPath block;
        block.addRoundedRect(QRectF(-10.5, -6.2, 21.0, 12.4), 3.6, 3.6);
        p.setPen(QPen(QColor(0, 0, 0, 46), 0.7));
        p.setBrush(QColor(QStringLiteral("#FFFFFF")));
        p.drawPath(block);
        p.save();
        p.setClipPath(block);
        p.setPen(Qt::NoPen);
        p.setBrush(pen.color);
        p.drawRect(QRectF(-11.0, -7.0, 11.0, 14.0));
        p.setBrush(pen.color.darker(112));
        p.drawRect(QRectF(-11.0, -7.0, 2.2, 14.0));
        p.restore();
        p.restore();
    }
    p.restore();
}

void PenTray::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const double base = isEnabled() ? 1.0 : 0.45;
    for (int i = 0; i < m_pens.size(); ++i) {
        const QRectF item = itemRect(i);
        const bool active = (i == m_active);
        const bool hover = (i == m_hover);
        if (active || hover) {
            const QRectF pill = item.adjusted(1.5, 0.5, -1.5, -1.0);
            p.setOpacity(base);
            p.setPen(active ? QPen(QColor(kAccent.red(), kAccent.green(), kAccent.blue(), 96), 1.0)
                            : Qt::NoPen);
            p.setBrush(QColor(kAccent.red(), kAccent.green(), kAccent.blue(), active ? 30 : 18));
            p.drawRoundedRect(pill, 10, 10);
        }
        p.save();
        p.setOpacity(base * (active ? 1.0 : (hover ? 0.95 : 0.80)));
        paintPen(p, item, m_pens.at(i), active ? 3.2 : (hover ? 1.4 : 0.0));
        p.restore();
        p.setOpacity(1.0);
        if (active) {
            // A small blue dot under the picked-up pen, like a tick in the tray.
            p.setPen(Qt::NoPen);
            p.setBrush(kAccent);
            p.drawEllipse(QPointF(item.center().x(), item.bottom() - 1.6), 1.5, 1.5);
        }
    }
}

void PenTray::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    const int idx = indexAt(event->position());
    if (idx < 0)
        return;
    setActiveIndex(idx);
    emit penPicked(idx);
    event->accept();
}

void PenTray::mouseMoveEvent(QMouseEvent *event)
{
    const int idx = indexAt(event->position());
    if (idx != m_hover) {
        m_hover = idx;
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void PenTray::leaveEvent(QEvent *event)
{
    if (m_hover != -1) {
        m_hover = -1;
        update();
    }
    QWidget::leaveEvent(event);
}

bool PenTray::event(QEvent *event)
{
    if (event->type() == QEvent::ToolTip) {
        auto *help = static_cast<QHelpEvent *>(event);
        const int idx = indexAt(help->pos());
        if (idx >= 0)
            QToolTip::showText(help->globalPos(), m_pens.at(idx).tip, this);
        else
            QToolTip::hideText();
        return true;
    }
    return QWidget::event(event);
}

void PenTray::contextMenuEvent(QContextMenuEvent *event)
{
    const int idx = indexAt(event->pos());
    if (idx < 0)
        return;
    PenInfo &pen = m_pens[idx];
    QMenu menu(this);
    if (pen.kind == Kind::Pen) {
        const struct { const char *name; double width; } sizes[] = {
            {"Thin", 0.7}, {"Medium", 1.4}, {"Thick", 2.6},
        };
        for (const auto &size : sizes) {
            QAction *action = menu.addAction(QString::fromLatin1(size.name));
            action->setCheckable(true);
            action->setChecked(std::abs(pen.width - size.width) < 0.01);
            action->setData(size.width);
        }
    } else if (pen.kind == Kind::Eraser) {
        const struct { const char *name; double width; } sizes[] = {
            {"Small eraser", 6.0}, {"Medium eraser", 11.0}, {"Large eraser", 18.0},
        };
        for (const auto &size : sizes) {
            QAction *action = menu.addAction(QString::fromLatin1(size.name));
            action->setCheckable(true);
            action->setChecked(std::abs(pen.width - size.width) < 0.01);
            action->setData(size.width);
        }
    } else {
        return;
    }
    QAction *chosen = menu.exec(event->globalPos());
    if (!chosen)
        return;
    pen.width = chosen->data().toDouble();
    update();
    emit penAdjusted(idx);
}
