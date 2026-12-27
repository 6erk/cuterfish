#include "PlannerPage.h"

#include <QAbstractButton>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayoutItem>
#include <QLinearGradient>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QVBoxLayout>

#include "CalendarWidget.h"
#include "EventDialog.h"
#include "PlannerStyle.h"
#include "../ui/SmoothScroll.h"
#include "../ui/Theme.h"

namespace {

void clearPlannerLayout(QLayout *layout)
{
    if (!layout)
        return;
    while (QLayoutItem *item = layout->takeAt(0)) {
        if (QWidget *w = item->widget()) {
            w->hide();
            w->deleteLater();
        }
        if (QLayout *child = item->layout()) {
            clearPlannerLayout(child);
            delete child;
        }
        delete item;
    }
}

void stylePlannerScroll(QScrollArea *area)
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

QLabel *plannerEmptyLabel(const QString &text)
{
    auto *label = new QLabel(text);
    label->setObjectName(QStringLiteral("plannerEmpty"));
    label->setFont(plannerui::uiFont(12, 500));
    label->setWordWrap(true);
    label->setContentsMargins(10, 8, 10, 10);
    return label;
}

} // namespace

PlannerPage::PlannerPage(StudyStore *store, QWidget *parent)
    : QWidget(parent)
    , m_store(store)
    , m_selectedDate(QDate::currentDate())
{
    setObjectName(QStringLiteral("plannerPage"));
    setAttribute(Qt::WA_StyledBackground, false);
    // Calendar (min 430) + side column (min 286) + gaps and margins.
    setMinimumWidth(790);

    m_statusTimer = new QTimer(this);
    m_statusTimer->setSingleShot(true);
    m_statusTimer->setInterval(5000);
    connect(m_statusTimer, &QTimer::timeout, this, [this] {
        if (m_status)
            m_status->clear();
    });

    buildUi();
    if (m_store) {
        connect(m_store, &StudyStore::eventsChanged, this, [this] { refresh(); });
    }
    refresh();
    const auto restyle = [this] {
        setStyleSheet(QStringLiteral(
            "QLabel#plannerTitle, QLabel#plannerCardTitle { color: %1; background: transparent; }"
            "QLabel#plannerSubtitle, QLabel#plannerEmpty { color: %2; background: transparent; }")
            .arg(Theme::css(Theme::ink()), Theme::css(Theme::muted())));
    };
    restyle();
    connect(Theme::notifier(), &ThemeNotifier::changed, this, restyle);
}

void PlannerPage::buildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(26, 10, 26, 22);
    root->setSpacing(14);

    // Header.
    auto *header = new QHBoxLayout;
    header->setContentsMargins(2, 0, 2, 0);
    header->setSpacing(10);
    m_headerLayout = header;
    auto *titleCol = new QVBoxLayout;
    titleCol->setSpacing(4);
    auto *title = new QLabel(QStringLiteral("Planner"), this);
    title->setFont(plannerui::uiFont(26, 700));
    title->setObjectName(QStringLiteral("plannerTitle"));
    auto *subtitle = new QLabel(QStringLiteral("Exams, deadlines and tasks in one calm place"), this);
    subtitle->setFont(plannerui::uiFont(12, 500));
    subtitle->setObjectName(QStringLiteral("plannerSubtitle"));
    titleCol->addWidget(title);
    titleCol->addWidget(subtitle);
    header->addLayout(titleCol, 1);

    m_status = new QLabel(this);
    m_status->setFont(plannerui::uiFont(11, 600));
    m_status->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(Theme::css(Theme::success())));
    m_status->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    header->addWidget(m_status, 0, Qt::AlignTop);

    auto *exportButton = new plannerui::SoftButton(QStringLiteral("Export .ics"), plannerui::SoftButton::Kind::Secondary, this);
    exportButton->setToolTip(QStringLiteral("Save exams and tasks as a calendar file"));
    connect(exportButton, &QAbstractButton::clicked, this, &PlannerPage::exportIcs);
    header->addWidget(exportButton, 0, Qt::AlignTop);
    root->addLayout(header);

    // Calendar and side column.
    auto *body = new QHBoxLayout;
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(18);

    m_calendar = new CalendarWidget(m_store, this);
    m_calendar->setCompact(false);
    m_calendar->setSelectedDate(m_selectedDate);
    m_calendar->setMinimumSize(430, 410);
    connect(m_calendar, &CalendarWidget::dateSelected, this, [this](const QDate &date) {
        m_selectedDate = date;
        updateSelectedDay();
    });
    connect(m_calendar, &CalendarWidget::eventActivated, this, [this](int id) { editEvent(id); });
    body->addWidget(m_calendar, 3);

    auto *rightScroll = new QScrollArea(this);
    stylePlannerScroll(rightScroll);
    rightScroll->setWidgetResizable(true);
    rightScroll->setMinimumWidth(286);
    rightScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto *rightContent = new QWidget(rightScroll);
    rightContent->setAttribute(Qt::WA_TranslucentBackground, true);
    rightScroll->setWidget(rightContent);
    // Two-finger touchpad scrolling: pixel deltas, sped up 2.75x.
    new SmoothScrollFilter(rightScroll, 2.75, this);
    auto *rightCol = new QVBoxLayout(rightContent);
    rightCol->setContentsMargins(0, 0, 2, 4);
    rightCol->setSpacing(16);

    // Selected day card.
    auto *selectedCard = new plannerui::GlassCard(rightContent);
    selectedCard->setCardPadding(16, 13);
    auto *selectedLayout = new QVBoxLayout(selectedCard);
    selectedLayout->setContentsMargins(18, 15, 18, 19);
    selectedLayout->setSpacing(9);
    auto *selectedHead = new QHBoxLayout;
    selectedHead->setContentsMargins(0, 0, 0, 0);
    selectedHead->setSpacing(8);
    m_selectedHeading = new QLabel(selectedCard);
    m_selectedHeading->setFont(plannerui::uiFont(15, 700));
    m_selectedHeading->setObjectName(QStringLiteral("plannerCardTitle"));
    m_selectedHeading->setWordWrap(true);
    auto *addButton = new plannerui::SoftButton(QStringLiteral("Add"), plannerui::SoftButton::Kind::Primary, selectedCard);
    addButton->setCompact(true);
    addButton->setLeadingGlyph(QStringLiteral("+"));
    addButton->setToolTip(QStringLiteral("Add an exam, deadline, task or event on this day"));
    connect(addButton, &QAbstractButton::clicked, this, [this] { addEvent(QStringLiteral("exam")); });
    selectedHead->addWidget(m_selectedHeading, 1);
    selectedHead->addWidget(addButton, 0, Qt::AlignTop);
    selectedLayout->addLayout(selectedHead);
    m_selectedList = new QVBoxLayout;
    m_selectedList->setContentsMargins(0, 0, 0, 0);
    m_selectedList->setSpacing(2);
    selectedLayout->addLayout(m_selectedList);
    rightCol->addWidget(selectedCard, 0);

    // Upcoming exams card.
    auto *upcomingCard = new plannerui::GlassCard(rightContent);
    upcomingCard->setCardPadding(16, 13);
    auto *upcomingLayout = new QVBoxLayout(upcomingCard);
    upcomingLayout->setContentsMargins(18, 15, 18, 19);
    upcomingLayout->setSpacing(8);
    auto *upcomingHead = new QHBoxLayout;
    upcomingHead->setContentsMargins(0, 0, 0, 0);
    auto *upcomingTitle = new QLabel(QStringLiteral("Upcoming exams"), upcomingCard);
    upcomingTitle->setFont(plannerui::uiFont(15, 700));
    upcomingTitle->setObjectName(QStringLiteral("plannerCardTitle"));
    upcomingHead->addWidget(upcomingTitle);
    upcomingHead->addStretch(1);
    upcomingLayout->addLayout(upcomingHead);
    m_upcomingList = new QVBoxLayout;
    m_upcomingList->setContentsMargins(0, 0, 0, 0);
    m_upcomingList->setSpacing(2);
    upcomingLayout->addLayout(m_upcomingList);
    rightCol->addWidget(upcomingCard, 0);
    rightCol->addStretch(1);

    body->addWidget(rightScroll, 2);
    root->addLayout(body, 1);
}

void PlannerPage::refresh()
{
    if (m_calendar) {
        m_calendar->refresh();
    }
    updateSelectedDay();
    updateUpcoming();
}

void PlannerPage::updateSelectedDay()
{
    if (!m_selectedHeading || !m_selectedList)
        return;
    const QDate today = QDate::currentDate();
    QString heading = plannerui::prettyDate(m_selectedDate);
    if (m_selectedDate == today)
        heading = QStringLiteral("Today · ") + heading;
    m_selectedHeading->setText(heading);

    clearPlannerLayout(m_selectedList);
    QList<StudyEvent> events;
    if (m_store)
        events = m_store->eventsForDate(m_selectedDate);
    addRows(m_selectedList, events, false, -1,
            QStringLiteral("Nothing planned on this day. Use + Add to put an exam, deadline, task or event here."));
}

void PlannerPage::updateUpcoming()
{
    if (!m_upcomingList)
        return;
    clearPlannerLayout(m_upcomingList);
    QList<StudyEvent> exams;
    if (m_store) {
        const QDate today = QDate::currentDate();
        for (const StudyEvent &e : m_store->events()) {
            if (e.kind == QStringLiteral("exam") && e.date >= today)
                exams.push_back(e);
        }
    }
    addRows(m_upcomingList, exams, true, 6,
            QStringLiteral("No exams planned yet. Select a day and use + Add to add your first exam."));
}

void PlannerPage::addRows(QVBoxLayout *layout, const QList<StudyEvent> &events, bool showDate, int maxCount,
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
            connect(eventRow, &QAbstractButton::clicked, this, [this, id = e.id] { editEvent(id); });
            h->addWidget(check, 0, Qt::AlignVCenter);
            h->addWidget(eventRow, 1);
            layout->addWidget(row);
        } else {
            auto *eventRow = new plannerui::EventRow(e, showDate);
            connect(eventRow, &QAbstractButton::clicked, this, [this, id = e.id] { editEvent(id); });
            layout->addWidget(eventRow);
        }
        ++shown;
    }
    if (shown == 0)
        layout->addWidget(plannerEmptyLabel(emptyText));
}

void PlannerPage::addEvent(const QString &kind)
{
    if (!m_store)
        return;
    StudyEvent fresh;
    fresh.kind = kind;
    fresh.date = m_selectedDate.isValid() ? m_selectedDate : QDate::currentDate();
    const bool ok = EventDialog::edit(this, m_store, &fresh, kind, fresh.date);
    if (ok && fresh.id > 0) {
        m_selectedDate = fresh.date;
        if (m_calendar)
            m_calendar->setSelectedDate(fresh.date);
        emit eventCreated(fresh.id);
        showStatus(QStringLiteral("Added “%1”.").arg(fresh.title));
    }
    refresh();
}

void PlannerPage::editEvent(int id)
{
    if (!m_store || id < 0)
        return;
    StudyEvent found;
    bool has = false;
    for (const StudyEvent &e : m_store->events()) {
        if (e.id == id) {
            found = e;
            has = true;
            break;
        }
    }
    if (!has)
        return;
    const int originalId = found.id;
    const bool ok = EventDialog::edit(this, m_store, &found);
    if (ok) {
        if (found.id >= 0) {
            m_selectedDate = found.date.isValid() ? found.date : m_selectedDate;
            if (m_calendar)
                m_calendar->setSelectedDate(m_selectedDate);
            showStatus(QStringLiteral("Saved “%1”.").arg(found.title));
        } else if (originalId >= 0) {
            showStatus(QStringLiteral("Entry deleted."));
        }
    }
    refresh();
}

void PlannerPage::exportIcs()
{
    if (!m_store)
        return;
    const QString start = QDir::home().filePath(QStringLiteral("cutefish-calendar.ics"));
    QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Export calendar"), start,
                                                QStringLiteral("Calendar files (*.ics)"));
    if (path.isEmpty())
        return;
    if (!path.endsWith(QStringLiteral(".ics"), Qt::CaseInsensitive))
        path += QStringLiteral(".ics");
    if (m_store->exportIcs(path)) {
        showStatus(QStringLiteral("Calendar saved to %1").arg(QFileInfo(path).fileName()));
    } else {
        showStatus(QStringLiteral("Could not save the calendar file."), true);
    }
}

void PlannerPage::showStatus(const QString &message, bool error)
{
    if (!m_status)
        return;
    m_status->setStyleSheet(QStringLiteral("color: %1; background: transparent;")
                                    .arg(Theme::css(error ? Theme::danger() : Theme::success())));
    m_status->setText(message);
    if (m_statusTimer)
        m_statusTimer->start();
}

void PlannerPage::paintEvent(QPaintEvent *)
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
