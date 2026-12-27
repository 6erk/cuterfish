// Natural, smooth scrolling for a scroll area's viewport.
//
// Precision (touchpad) scrolling arrives in small pixel deltas. A swipe of the
// fingers (Wayland sets a scroll phase) eases the view to the new position and
// keeps it gliding for a moment after the fingers lift; a classic mouse wheel
// moves at once, one fixed step per notch. The direction is the natural one the
// compositor delivers (system "Natural scrolling" setting on: fingers up move
// the content up, further down the document). Ctrl+wheel is left alone for
// zooming.
#pragma once

#include <QAbstractScrollArea>
#include <QElapsedTimer>
#include <QEvent>
#include <QPointF>
#include <QScrollBar>
#include <QTimer>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

class SmoothScrollFilter : public QObject
{
public:
    explicit SmoothScrollFilter(QAbstractScrollArea *area, double touchpadFactor = 2.75, QObject *parent = nullptr)
        : QObject(parent ? parent : area), m_area(area), m_touchpadFactor(touchpadFactor)
    {
        if (m_area && m_area->viewport())
            m_area->viewport()->installEventFilter(this);
        m_timer.setInterval(int(kFrameMs));
        connect(&m_timer, &QTimer::timeout, this, [this] { step(); });
    }

    double touchpadFactor() const { return m_touchpadFactor; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (!m_area || event->type() != QEvent::Wheel)
            return QObject::eventFilter(watched, event);
        auto *wheel = static_cast<QWheelEvent *>(event);
        if (wheel->modifiers() & Qt::ControlModifier)
            return false;   // Ctrl+wheel stays with the widget (PDF zoom)

        const Qt::ScrollPhase phase = wheel->phase();
        if (phase == Qt::ScrollBegin) {
            // Fingers down (or a new wheel sequence).
            m_rest = QPointF();
            if (!m_timer.isActive())
                beginGesture();
            m_gliding = false;
            m_velocity = QPointF();
            m_clock.invalidate();
            wheel->accept();
            return true;
        }
        if (phase == Qt::ScrollEnd) {
            // Fingers lifted: glide out with the last speed.
            if (std::hypot(m_velocity.x(), m_velocity.y()) * kFrameMs >= kGlideMin)
                m_gliding = true;
            else
                m_velocity = QPointF();
            wheel->accept();
            return true;
        }

        QPointF delta;
        const QPoint pixel = wheel->pixelDelta();
        if (!pixel.isNull()) {
            // Touchpad / precise scrolling: pixel deltas, sped up.
            delta = QPointF(pixel.x() * m_touchpadFactor, pixel.y() * m_touchpadFactor);
        } else {
            const QPoint angle = wheel->angleDelta();
            if (angle.isNull())
                return false;
            // One mouse-wheel notch scrolls a fixed number of pixels.
            delta = QPointF(angle.x() / 120.0 * m_wheelStep, angle.y() / 120.0 * m_wheelStep);
        }
        delta += m_rest;
        const QPoint whole(int(std::trunc(delta.x())), int(std::trunc(delta.y())));
        m_rest = delta - QPointF(whole);

        QScrollBar *hbar = m_area->horizontalScrollBar();
        QScrollBar *vbar = m_area->verticalScrollBar();
        const bool canV = vbar && vbar->maximum() > vbar->minimum();
        const bool canH = hbar && hbar->maximum() > hbar->minimum();
        const bool shift = wheel->modifiers() & Qt::ShiftModifier;

        // How far the scroll bars move: the natural direction (a negative Qt
        // delta goes towards the end of the document).
        double barY = 0.0;
        double barX = 0.0;
        if (canV) {
            int dy = whole.y();
            if (shift && dy == 0)
                dy = whole.x();
            barY = -dy;
        } else if (canH && shift && whole.y() != 0) {
            barX = -whole.y();
        }
        if (canH && !shift && whole.x() != 0)
            barX = -whole.x();

        if (phase == Qt::NoScrollPhase) {
            // A mouse wheel: one fixed step per notch, at once.
            if (canV && barY != 0.0)
                vbar->setValue(vbar->value() + int(barY));
            if (canH && barX != 0.0)
                hbar->setValue(hbar->value() + int(barX));
            wheel->accept();
            return true;
        }

        // A finger scroll update: ease towards the new target and remember the
        // speed for the glide when the fingers lift.
        if (!m_timer.isActive())
            beginGesture();
        m_gliding = false;
        const qint64 elapsed = m_clock.isValid() ? m_clock.restart() : qint64(kFrameMs);
        if (!m_clock.isValid())
            m_clock.start();
        const double dt = std::clamp(double(elapsed), 4.0, 64.0);
        if (barY != 0.0) {
            m_target.setY(clampBar(vbar, m_target.y() + barY));
            m_velocity.setY(m_velocity.y() * 0.5 + (barY / dt) * 0.5);
        } else {
            m_velocity.setY(m_velocity.y() * 0.5);
        }
        if (barX != 0.0) {
            m_target.setX(clampBar(hbar, m_target.x() + barX));
            m_velocity.setX(m_velocity.x() * 0.5 + (barX / dt) * 0.5);
        } else {
            m_velocity.setX(m_velocity.x() * 0.5);
        }
        if (!m_timer.isActive())
            m_timer.start();
        wheel->accept();
        return true;
    }

private:
    static constexpr double kFrameMs = 16.0;
    static constexpr double kEase = 0.45;        // part of the rest per frame
    static constexpr double kGlideDecay = 0.90;  // speed kept per frame
    static constexpr double kGlideMin = 12.0;    // px per frame to start a glide
    static constexpr double kGlideStop = 0.6;    // px per frame to stop it

    static double barValue(QScrollBar *bar)
    {
        return bar && bar->maximum() > bar->minimum() ? double(bar->value()) : 0.0;
    }

    static double clampBar(QScrollBar *bar, double value)
    {
        if (!bar || bar->maximum() <= bar->minimum())
            return 0.0;
        return std::clamp(value, double(bar->minimum()), double(bar->maximum()));
    }

    void beginGesture()
    {
        m_render = QPointF(barValue(m_area->horizontalScrollBar()), barValue(m_area->verticalScrollBar()));
        m_target = m_render;
        m_gliding = false;
        m_velocity = QPointF();
        m_anchor = m_render;
        m_anchored = true;
    }

    void step()
    {
        QScrollBar *hbar = m_area ? m_area->horizontalScrollBar() : nullptr;
        QScrollBar *vbar = m_area ? m_area->verticalScrollBar() : nullptr;
        // Someone else moved a scroll bar (page jump, scroll bar drag): stop.
        if (m_anchored
            && (std::abs(barValue(vbar) - m_render.y()) > 1.5 || std::abs(barValue(hbar) - m_render.x()) > 1.5)) {
            m_timer.stop();
            m_gliding = false;
            m_velocity = QPointF();
            return;
        }
        if (m_gliding) {
            m_target.setX(clampBar(hbar, m_target.x() + m_velocity.x() * kFrameMs));
            m_target.setY(clampBar(vbar, m_target.y() + m_velocity.y() * kFrameMs));
            m_velocity *= kGlideDecay;
            if (std::hypot(m_velocity.x(), m_velocity.y()) * kFrameMs < kGlideStop) {
                m_velocity = QPointF();
                m_gliding = false;
            }
        }
        const QPointF remaining = m_target - m_render;
        m_render += remaining * kEase;
        bool settled = true;
        if (std::abs(m_target.x() - m_render.x()) > 0.4)
            settled = false;
        else
            m_render.setX(m_target.x());
        if (std::abs(m_target.y() - m_render.y()) > 0.4)
            settled = false;
        else
            m_render.setY(m_target.y());
        if (settled && !m_gliding) {
            m_render = m_target;
            applyBars(hbar, vbar);
            m_timer.stop();
            return;
        }
        applyBars(hbar, vbar);
    }

    void applyBars(QScrollBar *hbar, QScrollBar *vbar)
    {
        if (vbar && vbar->maximum() > vbar->minimum()) {
            const int value = int(std::lround(m_render.y()));
            if (vbar->value() != value)
                vbar->setValue(value);
        }
        if (hbar && hbar->maximum() > hbar->minimum()) {
            const int value = int(std::lround(m_render.x()));
            if (hbar->value() != value)
                hbar->setValue(value);
        }
        m_anchor = QPointF(barValue(hbar), barValue(vbar));
        m_anchored = true;
    }

    QAbstractScrollArea *m_area = nullptr;
    double m_touchpadFactor = 2.75;
    double m_wheelStep = 110.0;
    QPointF m_rest;
    QPointF m_target;     // where the view is heading
    QPointF m_render;     // where it is shown right now
    QPointF m_anchor;     // the scroll bar values we wrote last
    QPointF m_velocity;   // px per millisecond (glide seed)
    QTimer m_timer;
    QElapsedTimer m_clock;
    bool m_gliding = false;
    bool m_anchored = false;
};
