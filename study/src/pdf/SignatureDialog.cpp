#include "SignatureDialog.h"
#include "../ui/Theme.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

SignaturePad::SignaturePad(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(360, 170);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setCursor(Qt::CrossCursor);
}

void SignaturePad::clear()
{
    m_strokes.clear();
    m_drawing = false;
    m_strokes.squeeze();
    emit changed();
    update();
}

bool SignaturePad::isEmpty() const
{
    for (const auto &s : m_strokes) {
        if (!s.isEmpty())
            return false;
    }
    return true;
}

void SignaturePad::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r = rect().adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(QPen(QColor(QStringLiteral("#D5DEEC")), 1));
    p.setBrush(Qt::white);
    p.drawRoundedRect(r, 10, 10);

    // A subtle baseline and crosshair make the pad feel like paper.
    p.setPen(QPen(QColor(213, 222, 236, 150), 1, Qt::DashLine));
    const double baseline = height() * 0.72;
    p.drawLine(QPointF(26, baseline), QPointF(width() - 26, baseline));

    if (isEmpty()) {
        QFont f(QStringLiteral("Inter"));
        f.setPixelSize(13);
        p.setFont(f);
        p.setPen(QColor(QStringLiteral("#98A2B3")));
        p.drawText(rect().adjusted(20, 0, -20, -30), Qt::AlignCenter,
                   QStringLiteral("Sign here with the touchpad or mouse"));
    }

    QPen pen(QColor(QStringLiteral("#1B1F2A")), 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    for (const QVector<QPointF> &stroke : m_strokes) {
        if (stroke.size() < 2)
            continue;
        QPainterPath path(stroke.first());
        for (int i = 1; i < stroke.size(); ++i)
            path.lineTo(stroke[i]);
        p.drawPath(path);
    }
}

void SignaturePad::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    m_drawing = true;
    m_strokes.push_back(QVector<QPointF> {event->position()});
    emit changed();
    update();
}

void SignaturePad::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_drawing || m_strokes.isEmpty())
        return;
    const QPointF p = event->position();
    if (m_strokes.last().isEmpty()
        || std::hypot(p.x() - m_strokes.last().last().x(), p.y() - m_strokes.last().last().y()) >= 1.2) {
        m_strokes.last().push_back(p);
        emit changed();
        update();
    }
}

void SignaturePad::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    m_drawing = false;
    emit changed();
    update();
}

SignatureDialog::SignatureDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Draw signature"));
    setModal(true);
    setMinimumWidth(520);
    const bool dark = Theme::dark();
    setStyleSheet(QStringLiteral(
        "QDialog { background: %1; }"
        "QLabel#sigTitle { color: %2; font-size: 18px; font-weight: 600; }"
        "QLabel#sigHint { color: %3; font-size: 12px; }"
        "QPushButton { background: %4; color: %2; border: 1px solid %5; border-radius: 9px; padding: 8px 18px; font-weight: 500; }"
        "QPushButton:hover { background: %6; border-color: %7; }"
        "QPushButton:default { background: %8; color: white; border-color: %8; }"
        "QPushButton:default:hover { background: %9; }"
        "QPushButton:disabled { color: %10; background: %11; border-color: %5; }")
        .arg(Theme::css(Theme::window()), Theme::css(Theme::ink()), Theme::css(Theme::muted()), Theme::css(Theme::card()),
             Theme::css(Theme::hairline()), Theme::css(dark ? QColor(0x36, 0x3E, 0x4E) : QColor(0xF4, 0xF7, 0xFC)),
             dark ? QStringLiteral("#5E6A85") : QStringLiteral("#B9C8DE"), Theme::css(Theme::accent()),
             Theme::css(Theme::accentHover()), Theme::css(Theme::faint()), Theme::css(Theme::cardAlt())));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(22, 20, 22, 18);
    layout->setSpacing(10);

    auto *title = new QLabel(QStringLiteral("Draw your signature"), this);
    title->setObjectName(QStringLiteral("sigTitle"));
    layout->addWidget(title);

    m_pad = new SignaturePad(this);
    layout->addWidget(m_pad, 1);

    m_hint = new QLabel(QStringLiteral("The signature is stored only in this project."), this);
    m_hint->setObjectName(QStringLiteral("sigHint"));
    layout->addWidget(m_hint);

    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(8);
    auto *clear = new QPushButton(QStringLiteral("Clear"), this);
    auto *cancel = new QPushButton(QStringLiteral("Cancel"), this);
    m_use = new QPushButton(QStringLiteral("Use signature"), this);
    m_use->setDefault(true);
    buttons->addWidget(clear);
    buttons->addStretch(1);
    buttons->addWidget(cancel);
    buttons->addWidget(m_use);
    layout->addLayout(buttons);

    connect(clear, &QPushButton::clicked, m_pad, &SignaturePad::clear);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_use, &QPushButton::clicked, this, &SignatureDialog::accept);
    connect(m_pad, &SignaturePad::changed, this, [this] { updateState(); });
    updateState();
}

void SignatureDialog::updateState()
{
    m_use->setEnabled(!m_pad->isEmpty());
    m_hint->setText(m_pad->isEmpty()
                            ? QStringLiteral("Sign with the touchpad, mouse or pen. Clear starts again.")
                            : QStringLiteral("Looks good. Use signature, then click the page where it belongs."));
}

void SignatureDialog::accept()
{
    const auto strokes = m_pad->strokes();
    double minX = 1e9, minY = 1e9, maxX = -1e9, maxY = -1e9;
    bool any = false;
    for (const auto &s : strokes) {
        for (const QPointF &p : s) {
            minX = std::min(minX, p.x());
            minY = std::min(minY, p.y());
            maxX = std::max(maxX, p.x());
            maxY = std::max(maxY, p.y());
            any = true;
        }
    }
    if (!any || maxX - minX < 2.0) {
        updateState();
        return;
    }
    const double pad = std::max(3.0, (maxY - minY) * 0.08);
    minX -= pad;
    maxX += pad;
    minY -= pad;
    maxY += pad;
    const double w = std::max(1.0, maxX - minX);
    const double h = std::max(1.0, maxY - minY);
    QVector<QVector<QPointF>> normalized;
    for (const auto &s : strokes) {
        QVector<QPointF> line;
        for (const QPointF &p : s)
            line.push_back(QPointF((p.x() - minX) / w, (p.y() - minY) / h));
        if (!line.isEmpty())
            normalized.push_back(line);
    }
    m_normalized.clear();
    for (const auto &line : normalized) {
        QVector<QPointF> filtered;
        for (const QPointF &p : line) {
            if (filtered.isEmpty()
                || std::hypot(p.x() - filtered.last().x(), p.y() - filtered.last().y()) > 0.002)
                filtered.push_back(p);
        }
        if (filtered.size() >= 2)
            m_normalized.push_back(filtered);
    }
    if (m_normalized.isEmpty()) {
        updateState();
        return;
    }
    QDialog::accept();
}
