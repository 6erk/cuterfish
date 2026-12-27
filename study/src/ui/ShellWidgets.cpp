#include "ShellWidgets.h"

#include "Theme.h"

#include <QEnterEvent>
#include <QHBoxLayout>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QVBoxLayout>

namespace {

constexpr int kControlHeight = 32;
constexpr int kNavRailWidth = 78;
constexpr int kNavRailCollapsedWidth = 44;

// One flat plate: no gloss, a hairline rim and a whisper of a shadow. This is
// what Cutefish buttons look like.
void paintPlate(QPainter *p, const QRectF &r, qreal radius, bool checked, bool hover, bool down, bool enabled)
{
    const bool dark = Theme::dark();
    if (!checked) {
        p->save();
        p->setPen(Qt::NoPen);
        p->setBrush(dark ? QColor(0, 0, 0, down ? 48 : 30) : QColor(16, 24, 40, down ? 8 : 16));
        p->drawRoundedRect(r.translated(0, 1.0), radius, radius);
        p->restore();
    }
    QPainterPath shape;
    shape.addRoundedRect(r, radius, radius);
    if (checked) {
        QLinearGradient fill(r.topLeft(), r.bottomLeft());
        fill.setColorAt(0.0, QColor(0x3C, 0x86, 0xF8));
        fill.setColorAt(1.0, QColor(0x2A, 0x71, 0xEC));
        p->fillPath(shape, fill);
        p->setPen(QPen(QColor(0x22, 0x63, 0xD6, dark ? 170 : 130), 1.0));
        p->drawPath(shape);
        return;
    }
    QColor body = dark ? QColor(58, 64, 78, 228) : QColor(255, 255, 255, 214);
    QColor rim = dark ? QColor(96, 106, 126, 255) : QColor(0xDA, 0xE2, 0xEE, 255);
    if (!enabled) {
        body = dark ? QColor(48, 53, 64, 150) : QColor(255, 255, 255, 130);
        rim = dark ? QColor(70, 77, 92, 200) : QColor(0xE4, 0xE9, 0xF1, 230);
    } else if (down) {
        body = dark ? QColor(45, 70, 112, 245) : QColor(0xD9, 0xE7, 0xFC);
        rim = dark ? QColor(76, 147, 255, 220) : QColor(0xAE, 0xCB, 0xF7);
    } else if (hover) {
        body = dark ? QColor(72, 80, 98, 238) : QColor(0xF6, 0xFA, 0xFF);
        rim = dark ? QColor(110, 160, 240, 230) : QColor(0xBC, 0xD3, 0xF8);
    }
    p->fillPath(shape, body);
    p->setPen(QPen(rim, 1.0));
    p->drawPath(shape);
}

} // namespace

// ---------------------------------------------------------------- GlassButton

GlassButton::GlassButton(Icon icon, const QString &text, QWidget *parent)
    : QAbstractButton(parent), m_icon(icon), m_text(text)
{
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_Hover, true);
    setFocusPolicy(Qt::StrongFocus);
    setCheckable(false);
    setAccessibleName(text);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setFixedHeight(kControlHeight);
}

void GlassButton::setIcon(Icon icon)
{
    m_icon = icon;
    updateGeometry();
    update();
}

void GlassButton::setText(const QString &text)
{
    m_text = text;
    setAccessibleName(text);
    updateGeometry();
    update();
}

QSize GlassButton::sizeHint() const
{
    if (m_text.isEmpty())
        return QSize(kControlHeight, kControlHeight);
    const QFontMetrics fm(Theme::font(12.5, QFont::DemiBold));
    return QSize(12 + 16 + 6 + fm.horizontalAdvance(m_text) + 12, kControlHeight);
}

QSize GlassButton::minimumSizeHint() const
{
    return sizeHint();
}

void GlassButton::enterEvent(QEnterEvent *event)
{
    QAbstractButton::enterEvent(event);
    update();
}

void GlassButton::leaveEvent(QEvent *event)
{
    QAbstractButton::leaveEvent(event);
    update();
}

void GlassButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const bool hover = underMouse() || hasFocus();
    const bool down = isDown();
    const bool checked = isChecked();
    paintPlate(&p, r, 9.0, checked, hover, down, isEnabled());

    const QColor fg = checked ? QColor(Qt::white)
                              : (isEnabled() ? (Theme::dark() ? QColor(0xE3, 0xE8, 0xF1) : QColor(0x2A, 0x34, 0x45))
                                             : (Theme::dark() ? QColor(0x6B, 0x74, 0x86) : QColor(0x9A, 0xA4, 0xB4)));
    const QFont f = Theme::font(12.5, QFont::DemiBold);
    p.setFont(f);
    const QFontMetrics fm(f);
    const qreal textW = m_text.isEmpty() ? 0.0 : fm.horizontalAdvance(m_text);
    const qreal contentW = m_text.isEmpty() ? 16.0 : 16 + 6 + textW;
    const int x = qRound(r.center().x() - contentW / 2.0);
    const int iconSide = m_text.isEmpty() ? 20 : 18;
    drawIcon(&p, QRect(x, qRound(r.center().y() - iconSide / 2.0), iconSide, iconSide), m_icon, fg, 1.75);
    if (!m_text.isEmpty()) {
        p.setPen(fg);
        p.drawText(QRectF(x + 16 + 6, r.top(), textW + 2, r.height()), Qt::AlignVCenter | Qt::AlignLeft, m_text);
    }
}

// ----------------------------------------------------------------- NavButton

NavButton::NavButton(Icon icon, const QString &label, const QString &tooltip, QWidget *parent)
    : QAbstractButton(parent), m_icon(icon), m_label(label)
{
    setToolTip(tooltip);
    setAccessibleName(label);
    setAccessibleDescription(tooltip);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_Hover, true);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void NavButton::setActive(bool active)
{
    if (m_active == active)
        return;
    m_active = active;
    update();
}

QSize NavButton::sizeHint() const
{
    return QSize(62, 56);
}

void NavButton::enterEvent(QEnterEvent *event)
{
    QAbstractButton::enterEvent(event);
    update();
}

void NavButton::leaveEvent(QEvent *event)
{
    QAbstractButton::leaveEvent(event);
    update();
}

void NavButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF pill = QRectF(rect()).adjusted(3.0, 2.0, -3.0, -2.0);
    const qreal radius = 13.0;
    const bool hover = underMouse() || hasFocus();

    QPainterPath shape;
    shape.addRoundedRect(pill, radius, radius);
    const bool dark = Theme::dark();
    if (m_active) {
        p.save();
        p.setPen(Qt::NoPen);
        p.setBrush(dark ? QColor(0, 0, 0, 64) : QColor(26, 118, 255, 46));
        p.drawRoundedRect(pill.translated(0, 2.0), radius, radius);
        p.restore();
        QLinearGradient fill(pill.topLeft(), pill.bottomLeft());
        fill.setColorAt(0.0, QColor(0x3B, 0x85, 0xF8));
        fill.setColorAt(1.0, QColor(0x2A, 0x71, 0xEC));
        p.fillPath(shape, fill);
    } else if (hover) {
        p.fillPath(shape, dark ? QColor(255, 255, 255, 28) : QColor(255, 255, 255, 165));
    }

    const QColor fg = m_active ? QColor(Qt::white) : (hover ? Theme::ink() : (dark ? QColor(0xC6, 0xCE, 0xDC) : QColor(0x46, 0x52, 0x68)));
    const int iconX = qRound(pill.center().x() - 11.0);
    drawIcon(&p, QRect(iconX, qRound(pill.top() + 8.0), 22, 22), m_icon, fg, 1.75);

    const QFont f = Theme::font(10.5, m_active ? QFont::DemiBold : QFont::Medium);
    p.setFont(f);
    p.setPen(fg);
    p.drawText(QRectF(pill.left() + 2.0, pill.bottom() - 20.0, pill.width() - 4.0, 16.0),
               Qt::AlignHCenter | Qt::AlignVCenter, m_label);
}

// ------------------------------------------------------------------- NavRail

NavRail::NavRail(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("appNavRail"));
    setFixedWidth(kNavRailWidth);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);

    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(8, 8, 8, 12);
    m_layout->setSpacing(4);
    auto *layout = m_layout;

    // The one sidebar toggle lives on the sidebar itself: at the top of the
    // rail. When the sidebar is hidden the rail folds to a slim strip that
    // still holds this button, so the toggle never joins another button row.
    m_toggle = new GlassButton(Icon::Sidebar, QString(), this);
    m_toggle->setObjectName(QStringLiteral("sidebarToggleButton"));
    m_toggle->setCheckable(true);
    m_toggle->setChecked(true);
    m_toggle->setToolTip(QStringLiteral("Hide sidebar (F8)"));
    m_toggle->setAccessibleName(QStringLiteral("Sidebar"));
    connect(m_toggle, &QAbstractButton::clicked, this, &NavRail::sidebarToggleRequested);
    layout->addWidget(m_toggle, 0, Qt::AlignHCenter);
    layout->addSpacing(6);

    auto addNav = [this, layout](Icon icon, const QString &label, const QString &tip, PageId id) {
        auto *button = new NavButton(icon, label, tip, this);
        connect(button, &QAbstractButton::clicked, this, [this, id] {
            setCurrent(id);
            emit pageRequested(id);
        });
        layout->addWidget(button, 0, Qt::AlignHCenter);
        return button;
    };

    m_home = addNav(Icon::Home, QStringLiteral("Home"),
                    QStringLiteral("Home dashboard — overview, exams and quick actions (Ctrl+1)"), Home);
    m_home->setObjectName(QStringLiteral("navHome"));
    m_notes = addNav(Icon::Notes, QStringLiteral("Notes"),
                     QStringLiteral("Notes with live LaTeX preview (Ctrl+2)"), Notes);
    m_notes->setObjectName(QStringLiteral("navNotes"));
    m_planner = addNav(Icon::Planner, QStringLiteral("Planner"),
                       QStringLiteral("Planner and exam calendar (Ctrl+3)"), Planner);
    m_planner->setObjectName(QStringLiteral("navPlanner"));
    m_pdf = addNav(Icon::Pdf, QStringLiteral("PDF"),
                   QStringLiteral("PDF annotations and page tools (Ctrl+4)"), Pdf);
    m_pdf->setObjectName(QStringLiteral("navPdf"));

    layout->addStretch(1);

    m_rule = new QWidget(this);
    m_rule->setFixedSize(34, 1);
    m_rule->setStyleSheet(QStringLiteral("background: rgba(107, 128, 160, 0.24); border: none;"));
    layout->addWidget(m_rule, 0, Qt::AlignHCenter);
    layout->addSpacing(6);

    m_calc = new NavButton(Icon::Calculator, QStringLiteral("Calc"),
                           QStringLiteral("Show or hide the Casio fx-991DE CW (F9)"), this);
    m_calc->setObjectName(QStringLiteral("navCalc"));
    connect(m_calc, &QAbstractButton::clicked, this, &NavRail::calculatorRequested);
    layout->addWidget(m_calc, 0, Qt::AlignHCenter);

    m_home->setActive(true);
}

void NavRail::setExpanded(bool expanded)
{
    if (m_expanded == expanded)
        return;
    m_expanded = expanded;
    setFixedWidth(expanded ? kNavRailWidth : kNavRailCollapsedWidth);
    if (m_layout)
        m_layout->setContentsMargins(expanded ? 8 : 6, 8, expanded ? 8 : 6, 12);
    for (QWidget *item : {static_cast<QWidget *>(m_home), static_cast<QWidget *>(m_notes),
                          static_cast<QWidget *>(m_planner), static_cast<QWidget *>(m_pdf), m_rule,
                          static_cast<QWidget *>(m_calc)}) {
        if (item)
            item->setVisible(expanded);
    }
    m_toggle->setChecked(expanded);
    m_toggle->setToolTip(expanded ? QStringLiteral("Hide sidebar (F8)") : QStringLiteral("Show sidebar (F8)"));
}

void NavRail::setCurrent(PageId page)
{
    m_current = page;
    m_home->setActive(page == Home);
    m_notes->setActive(page == Notes);
    m_planner->setActive(page == Planner);
    m_pdf->setActive(page == Pdf);
}

void NavRail::setCalculatorOn(bool on)
{
    m_calc->setActive(on);
}

void NavRail::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    // Cutefish sidebar grey-blue (dark in dark mode), flat.
    p.fillRect(rect(), Theme::dark() ? Theme::sidebar() : QColor(0xEC, 0xF0, 0xF6));
    p.setPen(QPen(Theme::dark() ? Theme::hairline() : QColor(0xD3, 0xDB, 0xE7), 1));
    p.drawLine(width() - 1, 0, width() - 1, height());
}

// --------------------------------------------------------------- ShellToggles

ShellToggles::ShellToggles(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("shellToggles"));
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    m_calcButton = new GlassButton(Icon::Calculator, QString(), this);
    m_calcButton->setObjectName(QStringLiteral("calculatorToggleButton"));
    m_calcButton->setCheckable(true);
    m_calcButton->setToolTip(QStringLiteral("Show or hide the Casio fx-991DE CW (F9)"));
    m_calcButton->setAccessibleName(QStringLiteral("Calculator"));
    connect(m_calcButton, &QAbstractButton::clicked, this, &ShellToggles::calculatorToggleRequested);
    layout->addWidget(m_calcButton);

    m_helperButton = new GlassButton(Icon::Sparkles, QString(), this);
    m_helperButton->setObjectName(QStringLiteral("helperToggleButton"));
    m_helperButton->setCheckable(true);
    m_helperButton->setToolTip(QStringLiteral("Show or hide the study helper Buffy (F10)"));
    m_helperButton->setAccessibleName(QStringLiteral("Buffy"));
    connect(m_helperButton, &QAbstractButton::clicked, this, &ShellToggles::helperToggleRequested);
    layout->addWidget(m_helperButton);
}

void ShellToggles::setState(bool calculatorVisible, bool helperVisible)
{
    m_calcButton->setChecked(calculatorVisible);
    m_helperButton->setChecked(helperVisible);
}

// --------------------------------------------------------------- WindowButtons

class WindowButtons::PlateButton : public QAbstractButton
{
public:
    PlateButton(Icon icon, const QString &tip, QWidget *parent)
        : QAbstractButton(parent), m_icon(icon)
    {
        setFixedSize(22, 22);
        setCursor(Qt::PointingHandCursor);
        setToolTip(tip);
        setAccessibleName(tip);
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_Hover, true);
    }

    void setIcon(Icon icon)
    {
        m_icon = icon;
        update();
    }

protected:
    void enterEvent(QEnterEvent *event) override
    {
        QAbstractButton::enterEvent(event);
        update();
    }
    void leaveEvent(QEvent *event) override
    {
        QAbstractButton::leaveEvent(event);
        update();
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QRectF r(0.0, 0.0, 22.0, 22.0);
        const bool hover = underMouse() || hasFocus();
        const bool down = isDown();

        // The shell plate: a light round disc with a faint shadow and rim
        // (smoked glass in dark mode).
        const bool dark = Theme::dark();
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, dark ? (down ? 70 : 60) : (down ? 18 : 30)));
        p.drawRoundedRect(r.translated(0.0, 1.0).adjusted(0.6, 0.6, -0.6, -0.6), 10.4, 10.4);

        QLinearGradient fill(r.topLeft(), r.bottomLeft());
        if (dark) {
            if (down) {
                fill.setColorAt(0.0, QColor(0x35, 0x3D, 0x4C));
                fill.setColorAt(1.0, QColor(0x2D, 0x34, 0x41));
            } else if (hover) {
                fill.setColorAt(0.0, QColor(0x52, 0x5B, 0x6E));
                fill.setColorAt(1.0, QColor(0x46, 0x4E, 0x60));
            } else {
                fill.setColorAt(0.0, QColor(0x46, 0x4E, 0x60));
                fill.setColorAt(1.0, QColor(0x3A, 0x41, 0x50));
            }
        } else if (down) {
            fill.setColorAt(0.0, QColor(0xD2, 0xDD, 0xED));
            fill.setColorAt(1.0, QColor(0xC7, 0xD5, 0xE9));
        } else if (hover) {
            fill.setColorAt(0.0, QColor(0xF1, 0xF5, 0xFB));
            fill.setColorAt(1.0, QColor(0xE1, 0xE9, 0xF5));
        } else {
            fill.setColorAt(0.0, QColor(0xFF, 0xFF, 0xFF));
            fill.setColorAt(1.0, QColor(0xEE, 0xF2, 0xF8));
        }
        p.setBrush(fill);
        p.setPen(QPen(dark ? QColor(0, 0, 0, hover || down ? 130 : 100) : QColor(0, 0, 0, hover || down ? 62 : 40), 0.8));
        p.drawEllipse(r.adjusted(0.4, 0.4, -0.4, -0.4));

        drawIcon(&p, QRect(4, 4, 14, 14), m_icon, dark ? QColor(0xE6, 0xEA, 0xF2) : QColor(0x36, 0x3E, 0x4D), 1.65);
    }

private:
    Icon m_icon;
};

WindowButtons::WindowButtons(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("windowButtons"));
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setFixedSize(sizeHint());

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);   // Cutefish window controls: 22 px plates, 6 px apart

    m_minimize = new PlateButton(Icon::Minimize, QStringLiteral("Minimize"), this);
    m_minimize->setObjectName(QStringLiteral("windowMinimizeButton"));
    m_maximize = new PlateButton(Icon::Maximize, QStringLiteral("Maximize"), this);
    m_maximize->setObjectName(QStringLiteral("windowMaximizeButton"));
    m_close = new PlateButton(Icon::Close, QStringLiteral("Close"), this);
    m_close->setObjectName(QStringLiteral("windowCloseButton"));
    layout->addWidget(m_minimize);
    layout->addWidget(m_maximize);
    layout->addWidget(m_close);

    connect(m_minimize, &QAbstractButton::clicked, this, &WindowButtons::minimizeRequested);
    connect(m_maximize, &QAbstractButton::clicked, this, &WindowButtons::maximizeRequested);
    connect(m_close, &QAbstractButton::clicked, this, &WindowButtons::closeRequested);
}

QSize WindowButtons::sizeHint() const
{
    return QSize(78, 22);
}

void WindowButtons::setMaximized(bool maximized)
{
    if (!m_maximize)
        return;
    m_maximize->setIcon(maximized ? Icon::Restore : Icon::Maximize);
    m_maximize->setToolTip(maximized ? QStringLiteral("Restore") : QStringLiteral("Maximize"));
    m_maximize->setAccessibleName(maximized ? QStringLiteral("Restore") : QStringLiteral("Maximize"));
}
