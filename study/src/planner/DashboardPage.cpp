#include "DashboardPage.h"

#include <QDir>
#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayoutItem>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QVBoxLayout>

#include "CalendarWidget.h"
#include "PlannerStyle.h"
#include "../ui/SmoothScroll.h"
#include "../ui/Theme.h"

namespace {

void clearLayout(QLayout *layout)
{
    if (!layout)
        return;
    while (QLayoutItem *item = layout->takeAt(0)) {
        if (QWidget *w = item->widget()) {
            w->hide();
            w->deleteLater();
        }
        if (QLayout *child = item->layout()) {
            clearLayout(child);
            delete child;
        }
        delete item;
    }
}

void styleScrollArea(QScrollArea *area)
{
    area->setFrameShape(QFrame::NoFrame);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    area->viewport()->setAutoFillBackground(false);
    const bool dark = Theme::dark();
    const QString handle = dark ? QStringLiteral("rgba(220, 228, 240, 0.30)") : QStringLiteral("rgba(102, 112, 133, 0.28)");
    const QString handleHover = dark ? QStringLiteral("rgba(220, 228, 240, 0.46)") : QStringLiteral("rgba(102, 112, 133, 0.45)");
    area->setStyleSheet(QStringLiteral(R"QSS(
        QScrollArea { background: transparent; border: none; }
        QScrollArea > QWidget > QWidget { background: transparent; }
        QScrollBar:vertical { background: transparent; width: 9px; margin: 2px 2px 2px 0; }
        QScrollBar::handle:vertical { background: %1; border-radius: 3px; min-height: 28px; }
        QScrollBar::handle:vertical:hover { background: %2; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
    )QSS").arg(handle, handleHover));
    if (QScrollBar *bar = area->verticalScrollBar())
        bar->setSingleStep(36);
}

QLabel *emptyLabel(const QString &text)
{
    auto *label = new QLabel(text);
    label->setObjectName(QStringLiteral("dashEmpty"));
    label->setFont(plannerui::uiFont(12, 500));
    label->setWordWrap(true);
    label->setContentsMargins(10, 8, 10, 10);
    return label;
}

class UpcomingExamCard final : public QAbstractButton
{
public:
    explicit UpcomingExamCard(const StudyEvent &event, QWidget *parent = nullptr)
        : QAbstractButton(parent)
        , m_event(event)
    {
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::StrongFocus);
        setAttribute(Qt::WA_Hover, true);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setAccessibleName(QStringLiteral("%1, %2").arg(event.title, plannerui::countdownText(event.date, QDate::currentDate())));
    }

    QSize sizeHint() const override { return {260, 82}; }
    QSize minimumSizeHint() const override { return {200, 82}; }

protected:
    void enterEvent(QEnterEvent *event) override
    {
        m_hovered = true;
        update();
        QAbstractButton::enterEvent(event);
    }
    void leaveEvent(QEvent *event) override
    {
        m_hovered = false;
        update();
        QAbstractButton::leaveEvent(event);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::TextAntialiasing, true);

        const QRectF r = QRectF(rect()).adjusted(1.0, 1.0, -1.0, -1.0);
        const bool down = isDown();
        const bool hot = m_hovered && !down;

        // A soft plate inside the white card so rows read as tactile items.
        const QColor ac = plannerui::accent();
        if (hot || down) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(ac.red(), ac.green(), ac.blue(), hot ? 22 : 34));
            p.drawRoundedRect(r.translated(0, 1.0), 12.0, 12.0);
        }
        if (plannerui::dark()) {
            p.setPen(QPen(hot ? QColor(ac.red(), ac.green(), ac.blue(), 150) : plannerui::hairline(), 1.0));
            p.setBrush(down ? QColor(0x2E, 0x3A, 0x50) : hot ? QColor(0x2C, 0x34, 0x42) : QColor(0x26, 0x2C, 0x37, 235));
        } else {
            p.setPen(QPen(hot ? QColor(ac.red(), ac.green(), ac.blue(), 105) : QColor(0xE1, 0xE8, 0xF3), 1.0));
            p.setBrush(down ? QColor(0xEE, 0xF4, 0xFE) : hot ? QColor(0xF5, 0xF9, 0xFF, 240) : QColor(0xF8, 0xFA, 0xFD, 225));
        }
        p.drawRoundedRect(r, 12.0, 12.0);

        const QDate today = QDate::currentDate();
        const qint64 days = today.daysTo(m_event.date);
        const QColor kind = StudyStore::kindColor(m_event.kind);

        // Date tile.
        const QRectF badge(r.left() + 12.0, r.top() + 12.0, 54.0, 54.0);
        QColor badgeFill = kind;
        badgeFill.setAlpha(27);
        p.setPen(QPen(QColor(kind.red(), kind.green(), kind.blue(), 58), 1.0));
        p.setBrush(badgeFill);
        p.drawRoundedRect(badge, 12.0, 12.0);

        const QLocale locale(QLocale::English, QLocale::UnitedKingdom);
        p.setFont(plannerui::uiFont(10, 600));
        p.setPen(kind.darker(118));
        p.drawText(QRectF(badge.left(), badge.top() + 7.0, badge.width(), 13.0), Qt::AlignCenter,
                   locale.toString(m_event.date, QStringLiteral("MMM")));
        p.setFont(plannerui::uiFont(20, 700));
        p.setPen(plannerui::ink());
        p.drawText(QRectF(badge.left(), badge.top() + 21.0, badge.width(), 26.0), Qt::AlignCenter,
                   QString::number(m_event.date.day()));

        // Countdown pill on the right.
        const QString count = plannerui::countdownText(m_event.date, today);
        const QFont countFont = plannerui::uiFont(11, 600);
        const QFontMetrics cfm(countFont);
        const qreal pillW = cfm.horizontalAdvance(count) + 20.0;
        const QRectF pill(r.right() - 13.0 - pillW, r.top() + 27.0, pillW, 25.0);
        const bool isToday = days <= 0;
        p.setPen(Qt::NoPen);
        p.setBrush(isToday ? plannerui::accent() : plannerui::accentSoft());
        p.drawRoundedRect(pill, pill.height() / 2.0, pill.height() / 2.0);
        p.setFont(countFont);
        p.setPen(isToday ? QColor(Qt::white) : plannerui::accent());
        p.drawText(pill, Qt::AlignCenter, count);

        // Title and meta.
        const qreal textLeft = badge.right() + 12.0;
        const qreal textRight = pill.left() - 10.0;
        const qreal textW = qMax(30.0, textRight - textLeft);

        p.setFont(plannerui::uiFont(14, 600));
        p.setPen(plannerui::ink());
        const QString title = QFontMetrics(p.font()).elidedText(m_event.title, Qt::ElideRight, int(textW));
        p.drawText(QRectF(textLeft, r.top() + 14.0, textW, 20.0), Qt::AlignLeft | Qt::AlignVCenter, title);

        QStringList meta;
        if (m_event.startTime.isValid()) {
            QString time = m_event.startTime.toString(QStringLiteral("HH:mm"));
            if (m_event.endTime.isValid())
                time += QStringLiteral("–") + m_event.endTime.toString(QStringLiteral("HH:mm"));
            meta << time;
        }
        if (!m_event.subject.trimmed().isEmpty())
            meta << m_event.subject.trimmed();
        if (!m_event.location.trimmed().isEmpty())
            meta << m_event.location.trimmed();
        if (meta.isEmpty())
            meta << StudyStore::kindLabel(m_event.kind);
        p.setFont(plannerui::uiFont(11, 500));
        p.setPen(plannerui::muted());
        const QString metaText = QFontMetrics(p.font()).elidedText(meta.join(QStringLiteral("  ·  ")), Qt::ElideRight, int(textW));
        p.drawText(QRectF(textLeft, r.top() + 36.0, textW, 16.0), Qt::AlignLeft | Qt::AlignVCenter, metaText);

        if (m_event.notes.trimmed().size() > 0 && r.height() >= 80) {
            p.setFont(plannerui::uiFont(10, 500));
            p.setPen(plannerui::faint());
            const QString note = QFontMetrics(p.font()).elidedText(m_event.notes.simplified(), Qt::ElideRight,
                                                                      int(r.right() - 13.0 - textLeft));
            p.drawText(QRectF(textLeft, r.top() + 53.0, r.right() - 13.0 - textLeft, 14.0),
                       Qt::AlignLeft | Qt::AlignVCenter, note);
        }

        if (hasFocus()) {
            p.setPen(QPen(QColor(0x2F, 0x7C, 0xF6, 135), 1.7));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(r.adjusted(0.7, 0.7, -0.7, -0.7), 11.5, 11.5);
        }
    }

private:
    StudyEvent m_event;
    bool m_hovered = false;
};

} // namespace

DashboardPage::DashboardPage(StudyStore *store, QWidget *parent)
    : QWidget(parent)
    , m_store(store)
    , m_selectedDate(QDate::currentDate())
{
    setObjectName(QStringLiteral("dashboardPage"));
    setAttribute(Qt::WA_StyledBackground, false);
    setMinimumWidth(620);

    QString defaultName = qEnvironmentVariable("USER").trimmed();
    if (defaultName.isEmpty())
        defaultName = QDir::home().dirName();
    if (!defaultName.isEmpty() && defaultName != QStringLiteral("root") && defaultName != QStringLiteral("user"))
        defaultName = defaultName.left(1).toUpper() + defaultName.mid(1);
    else
        defaultName.clear();
    m_name = defaultName;

    buildUi();
    if (m_store) {
        connect(m_store, &StudyStore::eventsChanged, this, [this] {
            rebuildLists();
            updateSubtitle();
            updateSelectedDay();
        });
    }
    updateGreeting();
    updateSubtitle();
    rebuildLists();
    updateSelectedDay();
    const auto restyle = [this] {
        setStyleSheet(QStringLiteral(
            "QLabel#dashGreeting, QLabel#dashCardTitle { color: %1; background: transparent; }"
            "QLabel#dashSubtitle, QLabel#dashCardMeta, QLabel#dashEmpty { color: %2; background: transparent; }"
            "QLabel#dashHint { color: %3; background: transparent; }")
            .arg(Theme::css(Theme::ink()), Theme::css(Theme::muted()), Theme::css(Theme::faint())));
    };
    restyle();
    connect(Theme::notifier(), &ThemeNotifier::changed, this, restyle);
}

void DashboardPage::buildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto *scroll = new QScrollArea(this);
    styleScrollArea(scroll);
    scroll->setWidgetResizable(true);

    auto *content = new QWidget(scroll);
    content->setObjectName(QStringLiteral("dashboardContent"));
    content->setAttribute(Qt::WA_TranslucentBackground, true);
    scroll->setWidget(content);
    // Two-finger touchpad scrolling: pixel deltas, sped up 2.75x.
    new SmoothScrollFilter(scroll, 2.75, this);

    auto *page = new QVBoxLayout(content);
    page->setContentsMargins(28, 10, 26, 28);
    page->setSpacing(18);

    // Greeting and top actions.
    auto *header = new QHBoxLayout;
    header->setContentsMargins(2, 0, 2, 0);
    header->setSpacing(10);
    m_headerLayout = header;

    auto *greetCol = new QVBoxLayout;
    greetCol->setSpacing(5);
    m_greeting = new QLabel(content);
    m_greeting->setFont(plannerui::uiFont(28, 700));
    m_greeting->setObjectName(QStringLiteral("dashGreeting"));
    m_subtitle = new QLabel(content);
    m_subtitle->setFont(plannerui::uiFont(13, 500));
    m_subtitle->setObjectName(QStringLiteral("dashSubtitle"));
    m_subtitle->setTextInteractionFlags(Qt::TextSelectableByMouse);
    greetCol->addWidget(m_greeting);
    greetCol->addWidget(m_subtitle);
    header->addLayout(greetCol, 1);

    auto *newNote = new plannerui::SoftButton(QStringLiteral("New note"), plannerui::SoftButton::Kind::Secondary, content);
    newNote->setLeadingGlyph(QStringLiteral("+"));
    newNote->setToolTip(QStringLiteral("Create a Markdown note"));
    connect(newNote, &QAbstractButton::clicked, this, &DashboardPage::newNoteRequested);
    auto *openPdf = new plannerui::SoftButton(QStringLiteral("Open PDF"), plannerui::SoftButton::Kind::Secondary, content);
    openPdf->setToolTip(QStringLiteral("Annotate or organise a PDF"));
    connect(openPdf, &QAbstractButton::clicked, this, &DashboardPage::openPdfRequested);
    auto *addExam = new plannerui::SoftButton(QStringLiteral("Add exam"), plannerui::SoftButton::Kind::Primary, content);
    addExam->setLeadingGlyph(QStringLiteral("+"));
    addExam->setToolTip(QStringLiteral("Put an exam on the calendar"));
    connect(addExam, &QAbstractButton::clicked, this, &DashboardPage::addExamRequested);

    // Every top-row control shares one 32 px band at the top of the window.
    header->addWidget(newNote, 0, Qt::AlignTop);
    header->addWidget(openPdf, 0, Qt::AlignTop);
    header->addWidget(addExam, 0, Qt::AlignTop);
    page->addLayout(header);

    // Two columns: agenda and exams on the left, calendar and day details on the right.
    auto *body = new QHBoxLayout;
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(18);

    auto *leftCol = new QVBoxLayout;
    leftCol->setSpacing(18);

    auto *rightCol = new QVBoxLayout;
    rightCol->setSpacing(18);

    // Today card.
    auto *todayCard = new plannerui::GlassCard(content);
    todayCard->setCardPadding(18, 13);
    auto *todayLayout = new QVBoxLayout(todayCard);
    todayLayout->setContentsMargins(20, 15, 20, 19);
    todayLayout->setSpacing(8);
    auto *todayHead = new QHBoxLayout;
    todayHead->setContentsMargins(0, 0, 0, 0);
    auto *todayTitle = new QLabel(QStringLiteral("Today"), todayCard);
    todayTitle->setFont(plannerui::uiFont(16, 700));
    todayTitle->setObjectName(QStringLiteral("dashCardTitle"));
    auto *todayDate = new QLabel(QLocale(QLocale::English, QLocale::UnitedKingdom).toString(QDate::currentDate(),
                                                                                              QStringLiteral("ddd, d MMM")),
                                 todayCard);
    todayDate->setFont(plannerui::uiFont(11, 600));
    todayDate->setObjectName(QStringLiteral("dashCardMeta"));
    todayHead->addWidget(todayTitle);
    todayHead->addStretch(1);
    todayHead->addWidget(todayDate);
    todayLayout->addLayout(todayHead);
    m_todayList = new QVBoxLayout;
    m_todayList->setSpacing(2);
    m_todayList->setContentsMargins(0, 0, 0, 0);
    todayLayout->addLayout(m_todayList);
    leftCol->addWidget(todayCard, 0);

    // Next exams card.
    auto *examCard = new plannerui::GlassCard(content);
    examCard->setCardPadding(18, 13);
    auto *examLayout = new QVBoxLayout(examCard);
    examLayout->setContentsMargins(20, 15, 20, 19);
    examLayout->setSpacing(10);
    auto *examHead = new QHBoxLayout;
    examHead->setContentsMargins(0, 0, 0, 0);
    auto *examTitle = new QLabel(QStringLiteral("Next exams"), examCard);
    examTitle->setFont(plannerui::uiFont(16, 700));
    examTitle->setObjectName(QStringLiteral("dashCardTitle"));
    auto *openPlanner = new plannerui::SoftButton(QStringLiteral("Open planner"), plannerui::SoftButton::Kind::Ghost, examCard);
    openPlanner->setCompact(true);
    openPlanner->setToolTip(QStringLiteral("Open the full month planner"));
    connect(openPlanner, &QAbstractButton::clicked, this, &DashboardPage::openPlannerRequested);
    examHead->addWidget(examTitle);
    examHead->addStretch(1);
    examHead->addWidget(openPlanner);
    examLayout->addLayout(examHead);
    m_examList = new QVBoxLayout;
    m_examList->setSpacing(9);
    m_examList->setContentsMargins(0, 0, 0, 0);
    examLayout->addLayout(m_examList);
    leftCol->addWidget(examCard, 0);

    // Coming up card (deadlines, tasks, events in the next two weeks).
    auto *upcomingCard = new plannerui::GlassCard(content);
    upcomingCard->setCardPadding(18, 13);
    auto *upcomingLayout = new QVBoxLayout(upcomingCard);
    upcomingLayout->setContentsMargins(20, 15, 20, 19);
    upcomingLayout->setSpacing(7);
    auto *upcomingHead = new QHBoxLayout;
    upcomingHead->setContentsMargins(0, 0, 0, 0);
    auto *upcomingTitle = new QLabel(QStringLiteral("Coming up"), upcomingCard);
    upcomingTitle->setFont(plannerui::uiFont(16, 700));
    upcomingTitle->setObjectName(QStringLiteral("dashCardTitle"));
    auto *upcomingHint = new QLabel(QStringLiteral("next 14 days"), upcomingCard);
    upcomingHint->setFont(plannerui::uiFont(11, 500));
    upcomingHint->setObjectName(QStringLiteral("dashHint"));
    upcomingHead->addWidget(upcomingTitle);
    upcomingHead->addStretch(1);
    upcomingHead->addWidget(upcomingHint);
    upcomingLayout->addLayout(upcomingHead);
    m_upcomingList = new QVBoxLayout;
    m_upcomingList->setSpacing(2);
    m_upcomingList->setContentsMargins(0, 0, 0, 0);
    upcomingLayout->addLayout(m_upcomingList);
    leftCol->addWidget(upcomingCard, 0);
    leftCol->addStretch(1);

    // Calendar.
    m_calendar = new CalendarWidget(m_store, content);
    m_calendar->setCompact(true);
    m_calendar->setSelectedDate(m_selectedDate);
    m_calendar->setMinimumHeight(300);
    connect(m_calendar, &CalendarWidget::dateSelected, this, [this](const QDate &date) {
        m_selectedDate = date;
        updateSelectedDay();
    });
    connect(m_calendar, &CalendarWidget::eventActivated, this, &DashboardPage::openEventRequested);
    rightCol->addWidget(m_calendar, 0);

    // Selected day card.
    auto *selectedCard = new plannerui::GlassCard(content);
    selectedCard->setCardPadding(18, 13);
    auto *selectedLayout = new QVBoxLayout(selectedCard);
    selectedLayout->setContentsMargins(20, 15, 20, 19);
    selectedLayout->setSpacing(8);
    m_selectedHeading = new QLabel(selectedCard);
    m_selectedHeading->setFont(plannerui::uiFont(15, 700));
    m_selectedHeading->setObjectName(QStringLiteral("dashCardTitle"));
    selectedLayout->addWidget(m_selectedHeading);
    m_selectedList = new QVBoxLayout;
    m_selectedList->setSpacing(2);
    m_selectedList->setContentsMargins(0, 0, 0, 0);
    selectedLayout->addLayout(m_selectedList);
    rightCol->addWidget(selectedCard, 0);
    rightCol->addStretch(1);

    body->addLayout(leftCol, 5);
    body->addLayout(rightCol, 4);
    page->addLayout(body);
    page->addStretch(1);

    root->addWidget(scroll);
}

void DashboardPage::setGreetingName(const QString &name)
{
    m_name = name.trimmed();
    if (!m_name.isEmpty())
        m_name = m_name.left(1).toUpper() + m_name.mid(1);
    updateGreeting();
}

void DashboardPage::updateGreeting()
{
    const QString base = plannerui::initialGreeting();
    if (m_name.isEmpty())
        m_greeting->setText(base);
    else
        m_greeting->setText(QStringLiteral("%1, %2").arg(base, m_name));
}

void DashboardPage::updateSubtitle()
{
    const QDate today = QDate::currentDate();
    QString text = plannerui::prettyDate(today);
    if (m_store) {
        for (const StudyEvent &e : m_store->events()) {
            if (e.kind != QStringLiteral("exam") || !e.date.isValid() || e.date < today)
                continue;
            const qint64 days = today.daysTo(e.date);
            const QString when = days == 0 ? QStringLiteral("Exam today")
                    : days == 1      ? QStringLiteral("Exam tomorrow")
                                     : QStringLiteral("Next exam in %1 days").arg(days);
            text += QStringLiteral("  ·  %1: %2").arg(when, e.title);
            break;
        }
    }
    m_subtitle->setText(text);
}

void DashboardPage::addEventRows(QVBoxLayout *layout, const QList<StudyEvent> &events, bool showDate, int maxCount,
                                 const QString &emptyText)
{
    int shown = 0;
    for (const StudyEvent &e : events) {
        if (maxCount >= 0 && shown >= maxCount)
            break;
        if (e.kind == QStringLiteral("task")) {
            auto *row = new QWidget;
            row->setAttribute(Qt::WA_TranslucentBackground, true);
            auto *h = new QHBoxLayout(row);
            h->setContentsMargins(4, 0, 0, 0);
            h->setSpacing(3);
            auto *check = new plannerui::CheckCircle(row);
            check->setChecked(e.done);
            check->setAccessibleName(QStringLiteral("Mark %1 as done").arg(e.title));
            connect(check, &QAbstractButton::toggled, this, [this, id = e.id](bool checked) {
                if (m_store)
                    m_store->setDone(id, checked);
            });
            auto *eventRow = new plannerui::EventRow(e, showDate, row);
            connect(eventRow, &QAbstractButton::clicked, this, [this, id = e.id] { emit openEventRequested(id); });
            h->addWidget(check, 0, Qt::AlignVCenter);
            h->addWidget(eventRow, 1);
            layout->addWidget(row);
        } else {
            auto *eventRow = new plannerui::EventRow(e, showDate);
            connect(eventRow, &QAbstractButton::clicked, this, [this, id = e.id] { emit openEventRequested(id); });
            layout->addWidget(eventRow);
        }
        ++shown;
    }
    if (shown == 0)
        layout->addWidget(emptyLabel(emptyText));
}

void DashboardPage::rebuildLists()
{
    if (!m_todayList || !m_examList || !m_upcomingList)
        return;
    clearLayout(m_todayList);
    clearLayout(m_examList);
    clearLayout(m_upcomingList);

    const QDate today = QDate::currentDate();
    QList<StudyEvent> all;
    if (m_store)
        all = m_store->events();

    QList<StudyEvent> todayEvents;
    QList<StudyEvent> exams;
    QList<StudyEvent> upcoming;
    for (const StudyEvent &e : all) {
        if (e.date == today)
            todayEvents.push_back(e);
        if (e.kind == QStringLiteral("exam") && e.date >= today && exams.size() < 3)
            exams.push_back(e);
        if (e.kind != QStringLiteral("exam") && e.date > today && e.date <= today.addDays(14)
            && !(e.kind == QStringLiteral("task") && e.done) && upcoming.size() < 5)
            upcoming.push_back(e);
    }

    addEventRows(m_todayList, todayEvents, false, -1,
                 QStringLiteral("Nothing planned for today. Add an exam or a task to get started."));

    if (exams.isEmpty()) {
        m_examList->addWidget(emptyLabel(QStringLiteral("No exams planned yet. Add your next exam and it will appear here on the calendar.")));
    } else {
        for (const StudyEvent &e : exams) {
            auto *card = new UpcomingExamCard(e);
            connect(card, &QAbstractButton::clicked, this, [this, id = e.id] { emit openEventRequested(id); });
            m_examList->addWidget(card);
        }
    }

    addEventRows(m_upcomingList, upcoming, true, -1,
                 QStringLiteral("No deadlines or tasks in the next two weeks."));
}

void DashboardPage::updateSelectedDay()
{
    if (!m_selectedHeading || !m_selectedList)
        return;
    const QDate today = QDate::currentDate();
    QString heading = plannerui::prettyDate(m_selectedDate);
    if (m_selectedDate == today)
        heading = QStringLiteral("Today · ") + heading;
    m_selectedHeading->setText(heading);
    clearLayout(m_selectedList);
    QList<StudyEvent> events;
    if (m_store)
        events = m_store->eventsForDate(m_selectedDate);
    addEventRows(m_selectedList, events, false, 6,
                 QStringLiteral("Nothing planned on this day."));
}

void DashboardPage::refresh()
{
    updateGreeting();
    updateSubtitle();
    rebuildLists();
    updateSelectedDay();
    if (m_calendar)
        m_calendar->refresh();
}

void DashboardPage::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    QLinearGradient g(0, 0, width(), height());
    if (Theme::dark()) {
        g.setColorAt(0.0, QColor(0x23, 0x29, 0x36));
        g.setColorAt(0.55, QColor(0x1B, 0x1F, 0x27));
        g.setColorAt(1.0, QColor(0x17, 0x1B, 0x22));
    } else {
        g.setColorAt(0.0, QColor(0xF4, 0xF8, 0xFD));
        g.setColorAt(0.55, QColor(0xEE, 0xF3, 0xFA));
        g.setColorAt(1.0, QColor(0xE7, 0xEE, 0xF9));
    }
    p.fillRect(rect(), g);
}
