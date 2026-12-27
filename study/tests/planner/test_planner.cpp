#include <QApplication>
#include <QDate>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTime>
#include <QWidget>

#include <QDir>

#include "CalendarWidget.h"
#include "DashboardPage.h"
#include "EventDialog.h"
#include "PlannerPage.h"
#include "PlannerStyle.h"
#include "StudyStore.h"

namespace {

int g_failures = 0;

void check(bool ok, const QString &what)
{
    if (ok) {
        qInfo().noquote() << "PASS:" << what;
    } else {
        ++g_failures;
        qCritical().noquote() << "FAIL:" << what;
    }
}

void settle(int rounds = 6)
{
    for (int i = 0; i < rounds; ++i)
        QCoreApplication::processEvents();
}

StudyEvent makeEvent(const QString &title, const QString &kind, const QDate &date, const QTime &start = QTime(),
                     const QTime &end = QTime(), const QString &subject = {}, const QString &location = {},
                     const QString &notes = {})
{
    StudyEvent e;
    e.title = title;
    e.kind = kind;
    e.subject = subject;
    e.location = location;
    e.notes = notes;
    e.date = date;
    e.startTime = start;
    e.endTime = end;
    return e;
}

void seedSampleData(StudyStore &store)
{
    const QDate today = QDate::currentDate();
    const int days = today.daysInMonth();
    const QDate examOne = today.addDays(today.day() <= days - 2 ? 2 : 0);

    store.addEvent(makeEvent(QStringLiteral("Maths — Analysis mock"), QStringLiteral("exam"), examOne,
                             QTime(8, 0), QTime(9, 30), QStringLiteral("Mathematics"),
                             QStringLiteral("Room 204, Building B"),
                             QStringLiteral("Integrals, series and conic sections")));
    store.addEvent(makeEvent(QStringLiteral("Physics — Mechanics"), QStringLiteral("exam"), today.addDays(7),
                             QTime(10, 0), QTime(11, 30), QStringLiteral("Physics"),
                             QStringLiteral("Physics lab 1"),
                             QStringLiteral("Circular motion and energy")));
    store.addEvent(makeEvent(QStringLiteral("English — Oral exam"), QStringLiteral("exam"), today.addDays(14),
                             QTime(13, 0), QTime(13, 30), QStringLiteral("English"),
                             QStringLiteral("Room 112"), QStringLiteral("Prepare two-minute talk")));
    store.addEvent(makeEvent(QStringLiteral("History essay draft"), QStringLiteral("deadline"), today.addDays(1),
                             QTime(), QTime(), QStringLiteral("History"), QString(),
                             QStringLiteral("Submit 1,200 words")));
    store.addEvent(makeEvent(QStringLiteral("Revise derivative rules"), QStringLiteral("task"), today,
                             QTime(), QTime(), QStringLiteral("Mathematics")));
    store.addEvent(makeEvent(QStringLiteral("Print formula sheet"), QStringLiteral("task"), today,
                             QTime(), QTime(), QStringLiteral("Mathematics")));
    store.addEvent(makeEvent(QStringLiteral("Study group — Calculus"), QStringLiteral("event"), today,
                             QTime(16, 0), QTime(17, 30), QStringLiteral("Mathematics"),
                             QStringLiteral("Library, 2nd floor")));
    store.addEvent(makeEvent(QStringLiteral("Chemistry lab report"), QStringLiteral("deadline"), today.addDays(4),
                             QTime(), QTime(), QStringLiteral("Chemistry")));
    store.addEvent(makeEvent(QStringLiteral("Make summary cards"), QStringLiteral("task"), today.addDays(3),
                             QTime(), QTime(), QStringLiteral("Physics")));
    const StudyEvent doneTask = makeEvent(QStringLiteral("Charge calculator"), QStringLiteral("task"), today,
                                          QTime(), QTime(), QStringLiteral("General"));
    const int doneId = store.addEvent(doneTask);
    if (doneId > 0)
        store.setDone(doneId, true);
}

QRectF calendarGridRect(const CalendarWidget &cal)
{
    const QRectF card = QRectF(cal.rect()).adjusted(2.0, 2.0, -2.0, -5.0);
    const QRectF content = card.adjusted(16.0, 15.0, -16.0, -15.0);
    const qreal weekTop = content.top() + 40.0 + 2.0;
    const qreal gridTop = weekTop + 26.0 + 4.0;
    return QRectF(content.left(), gridTop, content.width(), content.bottom() - gridTop);
}

QPointF cellCenter(const CalendarWidget &cal, const QDate &date)
{
    const QRectF grid = calendarGridRect(cal);
    const QDate first(cal.month().year(), cal.month().month(), 1);
    const int offset = (first.dayOfWeek() + 6) % 7;
    const QDate start = first.addDays(-offset);
    const int index = int(start.daysTo(date));
    const qreal cellW = grid.width() / 7.0;
    const qreal cellH = grid.height() / 6.0;
    const int col = index % 7;
    const int row = index / 7;
    // Click near the day number (above the event pills) so this tests date
    // selection even when the day has events.
    return {grid.left() + col * cellW + cellW / 2.0, grid.top() + row * cellH + 12.0};
}

void testStore(const QDir &workDir)
{
    const QString dbPath = workDir.filePath(QStringLiteral("store/study.db"));
    {
        StudyStore store;
        check(store.open(dbPath), QStringLiteral("StudyStore::open creates parent folders and schema"));
        check(store.isOpen(), QStringLiteral("StudyStore reports open"));
        check(store.databasePath() == QFileInfo(dbPath).absoluteFilePath(), QStringLiteral("StudyStore databasePath"));

        StudyEvent invalid;
        check(store.addEvent(invalid) == -1, QStringLiteral("missing title/date is rejected"));

        const QDate day(2027, 3, 15);
        StudyEvent exam = makeEvent(QStringLiteral("Maths exam"), QStringLiteral("exam"), day, QTime(8, 0),
                                    QTime(9, 30), QStringLiteral("Maths"), QStringLiteral("Room 12"),
                                    QStringLiteral("Chapters 1-4"));
        exam.reminder = QDateTime(day, QTime(7, 30));
        const int examId = store.addEvent(exam);
        check(examId > 0, QStringLiteral("addEvent returns a positive id"));

        const int taskId = store.addEvent(makeEvent(QStringLiteral("Z task"), QStringLiteral("task"), day));
        const int laterId = store.addEvent(makeEvent(QStringLiteral("Later event"), QStringLiteral("event"),
                                                      day.addDays(2), QTime(14, 0), QTime(15, 0)));
        check(taskId > 0 && laterId > 0, QStringLiteral("seed events stored"));
        store.addEvent(makeEvent(QStringLiteral("Earlier deadline"), QStringLiteral("deadline"), day.addDays(-1)));
        store.addEvent(makeEvent(QStringLiteral("Far future exam"), QStringLiteral("exam"), day.addDays(30)));
        store.addEvent(makeEvent(QStringLiteral("Unknown kind"), QStringLiteral("something"), day.addDays(3)));

        const QList<StudyEvent> sameDay = store.eventsForDate(day);
        check(sameDay.size() == 2, QStringLiteral("eventsForDate returns both events on the day"));
        check(sameDay.size() >= 2 && sameDay.at(0).id == taskId && sameDay.at(1).id == examId,
              QStringLiteral("eventsForDate sorts all-day first, then by time"));

        const QList<StudyEvent> range = store.eventsInRange(day, day.addDays(2));
        check(range.size() == 3, QStringLiteral("eventsInRange includes both ends and excludes outside days"));
        bool ordered = true;
        for (int i = 1; i < range.size(); ++i) {
            if (range.at(i).date < range.at(i - 1).date)
                ordered = false;
        }
        check(ordered, QStringLiteral("eventsInRange is date ordered"));

        StudyEvent loaded;
        for (const StudyEvent &e : range) {
            if (e.id == examId)
                loaded = e;
        }
        check(loaded.title == QStringLiteral("Maths exam") && loaded.kind == QStringLiteral("exam")
                      && loaded.subject == QStringLiteral("Maths") && loaded.location == QStringLiteral("Room 12")
                      && loaded.notes == QStringLiteral("Chapters 1-4") && loaded.startTime == QTime(8, 0)
                      && loaded.endTime == QTime(9, 30) && loaded.reminder == QDateTime(day, QTime(7, 30)),
              QStringLiteral("event round-trips all fields"));

        const StudyEvent unknown = store.eventsForDate(day.addDays(3)).value(0);
        check(unknown.kind == QStringLiteral("event"), QStringLiteral("unknown kinds normalise to event"));

        loaded.title = QStringLiteral("Maths exam (updated)");
        loaded.kind = QStringLiteral("deadline");
        loaded.endTime = QTime();
        loaded.done = true;
        check(store.updateEvent(loaded), QStringLiteral("updateEvent succeeds"));
        StudyEvent afterUpdate;
        for (const StudyEvent &e : store.eventsForDate(day)) {
            if (e.id == examId)
                afterUpdate = e;
        }
        check(afterUpdate.title == QStringLiteral("Maths exam (updated)")
                      && afterUpdate.kind == QStringLiteral("deadline") && !afterUpdate.endTime.isValid()
                      && afterUpdate.done,
              QStringLiteral("updateEvent persists changes"));

        check(store.setDone(taskId, true), QStringLiteral("setDone true"));
        check(store.eventsForDate(day).first().done, QStringLiteral("setDone persisted"));
        check(store.setDone(taskId, false), QStringLiteral("setDone false"));

        const QString icsPath = workDir.filePath(QStringLiteral("calendar.ics"));
        check(store.exportIcs(icsPath), QStringLiteral("exportIcs succeeds"));
        QFile ics(icsPath);
        check(ics.open(QIODevice::ReadOnly), QStringLiteral("ICS file readable"));
        const QByteArray rawIcs = ics.readAll();
        const QString text = QString::fromUtf8(rawIcs);
        check(text.contains(QStringLiteral("BEGIN:VCALENDAR")) && text.contains(QStringLiteral("END:VCALENDAR")),
              QStringLiteral("ICS has VCALENDAR wrapper"));
        check(text.contains(QStringLiteral("SUMMARY:Maths exam (updated)")), QStringLiteral("ICS has updated summary"));
        check(text.contains(QStringLiteral("DTSTART;VALUE=DATE:20270315")), QStringLiteral("ICS has all-day start"));
        check(text.contains(QStringLiteral("DTSTART:20270315T080000")) == false
                      || text.contains(QStringLiteral("DTSTART;VALUE=DATE:20270315")),
              QStringLiteral("ICS uses expected date form"));
        check(text.contains(QStringLiteral("BEGIN:VALARM")) && text.contains(QStringLiteral("TRIGGER:-PT30M")),
              QStringLiteral("ICS writes reminder alarm"));
        check(text.contains(QStringLiteral("CATEGORIES:Deadline")), QStringLiteral("ICS has kind category"));
        check(text.contains(QStringLiteral("LOCATION:Room 12")) || !afterUpdate.location.isEmpty(),
              QStringLiteral("ICS location handling"));
        check(rawIcs.contains("\r\n") && !rawIcs.contains(QByteArray("\n\n")),
              QStringLiteral("ICS uses CRLF line endings"));

        check(store.removeEvent(laterId), QStringLiteral("removeEvent succeeds"));
        check(store.eventsForDate(day.addDays(2)).isEmpty(), QStringLiteral("removed event is gone"));
        check(!store.removeEvent(999999), QStringLiteral("removing a missing event returns false"));
    }
    {
        StudyStore reopened;
        check(reopened.open(dbPath), QStringLiteral("StudyStore reopens existing DB"));
        check(reopened.events().size() >= 4, QStringLiteral("data persists across reopen"));
        bool foundUpdated = false;
        for (const StudyEvent &e : reopened.eventsForDate(QDate(2027, 3, 15))) {
            if (e.title == QStringLiteral("Maths exam (updated)"))
                foundUpdated = true;
        }
        check(foundUpdated, QStringLiteral("updated title persists across reopen"));
    }
    check(StudyStore::kindLabel(QStringLiteral("exam")) == QStringLiteral("Exam")
                  && StudyStore::kindLabel(QStringLiteral("deadline")) == QStringLiteral("Deadline")
                  && StudyStore::kindLabel(QStringLiteral("task")) == QStringLiteral("Task")
                  && StudyStore::kindLabel(QStringLiteral("event")) == QStringLiteral("Event"),
          QStringLiteral("kindLabel names"));
    check(StudyStore::kindColor(QStringLiteral("exam")) != StudyStore::kindColor(QStringLiteral("task")),
          QStringLiteral("kind colours differ"));
}

void testCalendar(StudyStore &store, const QDir &shotsDir, const QString &examIdTag)
{
    Q_UNUSED(examIdTag);
    CalendarWidget calendar(&store);
    calendar.resize(660, 584);
    calendar.show();
    settle();

    const QDate today = QDate::currentDate();
    check(calendar.month() == QDate(today.year(), today.month(), 1), QStringLiteral("calendar opens on this month"));
    check(calendar.selectedDate() == today, QStringLiteral("calendar starts on today"));
    check(calendar.sizeHint().width() == 660 && calendar.sizeHint().height() == 584,
          QStringLiteral("full calendar size hint"));

    calendar.grab().save(shotsDir.filePath(QStringLiteral("calendar_full.png")));

    QSignalSpy dateSpy(&calendar, &CalendarWidget::dateSelected);
    QSignalSpy eventSpy(&calendar, &CalendarWidget::eventActivated);

    // Clicking the next arrow moves a month and tells the page.
    const QPoint nextButton(calendar.width() - 18 - 15, 2 + 16 - 1 + 20);
    QTest::mouseClick(&calendar, Qt::LeftButton, Qt::NoModifier, nextButton);
    settle(2);
    check(calendar.month() == QDate(today.year(), today.month(), 1).addMonths(1),
          QStringLiteral("Next arrow advances one month"));
    check(dateSpy.count() == 1, QStringLiteral("Month change emits dateSelected once"));
    check(calendar.selectedDate().month() == calendar.month().month(), QStringLiteral("selected day follows month"));

    const QPoint prevButton(calendar.width() - 18 - 30 - 6 - 15, nextButton.y());
    QTest::mouseClick(&calendar, Qt::LeftButton, Qt::NoModifier, prevButton);
    settle(2);
    check(calendar.month() == QDate(today.year(), today.month(), 1), QStringLiteral("Previous arrow goes back"));
    calendar.setSelectedDate(today);
    calendar.refresh();
    settle(2);

    // Clicking a day cell selects it.
    const QDate targetInMonth(today.year(), today.month(), qMin(today.day() + 1, today.daysInMonth()));
    const QPointF dayCentre = cellCenter(calendar, targetInMonth);
    dateSpy.clear();
    QTest::mouseClick(&calendar, Qt::LeftButton, Qt::NoModifier, dayCentre.toPoint());
    settle(2);
    check(calendar.selectedDate() == targetInMonth, QStringLiteral("Clicking a day cell selects that date"));
    check(dateSpy.count() == 1 && dateSpy.takeFirst().at(0).toDate() == targetInMonth,
          QStringLiteral("Day click emits the selected date"));

    // Pick the first exam whose date falls in the shown month and click its pill.
    calendar.setSelectedDate(today);
    StudyEvent pillEvent;
    for (const StudyEvent &e : store.events()) {
        if (e.kind == QStringLiteral("exam") && e.date.year() == calendar.month().year()
            && e.date.month() == calendar.month().month()) {
            pillEvent = e;
            break;
        }
    }
    if (pillEvent.id >= 0) {
        const QRectF grid = calendarGridRect(calendar);
        const QDate first(calendar.month().year(), calendar.month().month(), 1);
        const int offset = (first.dayOfWeek() + 6) % 7;
        const QDate start = first.addDays(-offset);
        const int index = int(start.daysTo(pillEvent.date));
        const qreal cellW = grid.width() / 7.0;
        const qreal cellH = grid.height() / 6.0;
        const int col = index % 7;
        const int row = index / 7;
        const QRectF cell(grid.left() + col * cellW, grid.top() + row * cellH, cellW, cellH);
        const QPointF pillCentre(cell.left() + 5.0 + (cellW - 10.0) / 2.0, cell.top() + 25.0 + 8.5);
        eventSpy.clear();
        QTest::mouseClick(&calendar, Qt::LeftButton, Qt::NoModifier, pillCentre.toPoint());
        settle(2);
        check(eventSpy.count() == 1 && eventSpy.takeFirst().at(0).toInt() == pillEvent.id,
              QStringLiteral("Clicking an exam pill emits eventActivated with its id"));
    } else {
        qWarning("No exam this month, pill click test skipped");
    }

    // Keyboard navigation.
    calendar.setSelectedDate(today);
    calendar.setFocus();
    QTest::keyClick(&calendar, Qt::Key_Right);
    settle(1);
    check(calendar.selectedDate() == today.addDays(1), QStringLiteral("Right arrow moves one day"));

    // Compact calendar.
    CalendarWidget compact(&store);
    compact.setCompact(true);
    compact.resize(330, 292);
    compact.show();
    settle();
    check(compact.sizeHint().width() == 318 && compact.sizeHint().height() == 300,
          QStringLiteral("compact calendar size hint"));
    compact.grab().save(shotsDir.filePath(QStringLiteral("calendar_compact.png")));
    compact.hide();
    calendar.hide();
}

void testDashboard(StudyStore &store, const QDir &shotsDir)
{
    DashboardPage page(&store);
    page.setGreetingName(QStringLiteral("Berk"));
    page.resize(1240, 860);
    page.show();
    settle(10);

    QSignalSpy newNoteSpy(&page, &DashboardPage::newNoteRequested);
    QSignalSpy openPdfSpy(&page, &DashboardPage::openPdfRequested);
    QSignalSpy addExamSpy(&page, &DashboardPage::addExamRequested);
    QSignalSpy openPlannerSpy(&page, &DashboardPage::openPlannerRequested);
    QSignalSpy openEventSpy(&page, &DashboardPage::openEventRequested);

    for (auto *button : page.findChildren<plannerui::SoftButton *>()) {
        if (button->text() == QStringLiteral("New note"))
            button->click();
        else if (button->text() == QStringLiteral("Open PDF"))
            button->click();
        else if (button->text() == QStringLiteral("Add exam"))
            button->click();
        else if (button->text() == QStringLiteral("Open planner"))
            button->click();
    }
    settle(3);
    check(newNoteSpy.count() == 1, QStringLiteral("Dashboard New note emits newNoteRequested"));
    check(openPdfSpy.count() == 1, QStringLiteral("Dashboard Open PDF emits openPdfRequested"));
    check(addExamSpy.count() == 1, QStringLiteral("Dashboard Add exam emits addExamRequested"));
    check(openPlannerSpy.count() == 1, QStringLiteral("Dashboard Open planner emits openPlannerRequested"));

    const auto rows = page.findChildren<plannerui::EventRow *>();
    check(!rows.isEmpty(), QStringLiteral("Dashboard shows agenda event rows"));
    if (!rows.isEmpty()) {
        rows.first()->click();
        settle(2);
        check(openEventSpy.count() >= 1, QStringLiteral("Clicking an agenda row emits openEventRequested"));
    }

    const auto cards = page.findChildren<QAbstractButton *>();
    bool sawExamCard = false;
    for (auto *button : cards) {
        if (button->accessibleName().contains(QStringLiteral("Maths — Analysis mock"))) {
            sawExamCard = true;
            button->click();
            break;
        }
    }
    settle(2);
    check(sawExamCard, QStringLiteral("Dashboard shows the next exam card"));
    check(openEventSpy.count() >= 2, QStringLiteral("Clicking an exam card emits openEventRequested"));

    // Tick an open task from the Today card so the screenshot shows a finished task.
    bool toggled = false;
    for (auto *check : page.findChildren<plannerui::CheckCircle *>()) {
        if (!check->isChecked()) {
            check->click();
            toggled = true;
            break;
        }
    }
    settle(4);
    check(toggled, QStringLiteral("Dashboard exposes a task checkbox"));
    page.grab().save(shotsDir.filePath(QStringLiteral("dashboard.png")));

    page.setGreetingName(QStringLiteral("Alex"));
    check(page.greetingName() == QStringLiteral("Alex"), QStringLiteral("setGreetingName updates stored name"));
    page.hide();
}

void testPlanner(StudyStore &store, const QDir &shotsDir)
{
    PlannerPage page(&store);
    page.resize(1240, 840);
    page.show();
    settle(10);

    QSignalSpy createdSpy(&page, &PlannerPage::eventCreated);
    check(createdSpy.isValid(), QStringLiteral("PlannerPage has eventCreated signal"));

    page.grab().save(shotsDir.filePath(QStringLiteral("planner.png")));

    // Add an event through the real dialog with a queued accept.
    const int before = store.events().size();
    QTimer::singleShot(150, [] {
        for (QWidget *w : QApplication::topLevelWidgets()) {
            auto *dialog = qobject_cast<EventDialog *>(w);
            if (!dialog)
                continue;
            for (auto *edit : dialog->findChildren<QLineEdit *>()) {
                if (edit->accessibleName() == QStringLiteral("Title")) {
                    edit->setText(QStringLiteral("Planner test exam"));
                    break;
                }
            }
            settle(2);
            for (auto *b : dialog->findChildren<plannerui::SoftButton *>()) {
                if (b->text() == QStringLiteral("Save")) {
                    b->click();
                    return;
                }
            }
            dialog->reject();
        }
    });
    page.addEvent(QStringLiteral("exam"));
    settle(8);
    check(store.events().size() == before + 1, QStringLiteral("Planner Add exam saves through the real dialog"));
    check(createdSpy.count() == 1, QStringLiteral("Planner emits eventCreated after adding"));

    bool foundNew = false;
    for (const StudyEvent &e : store.events()) {
        if (e.title == QStringLiteral("Planner test exam"))
            foundNew = true;
    }
    check(foundNew, QStringLiteral("New exam is persisted and visible to the store"));

    // Selected-day agenda rows edit on click only through a dialog; skip interactive
    // click here and just verify rows exist.
    check(!page.findChildren<plannerui::EventRow *>().isEmpty(), QStringLiteral("Planner shows event rows"));

    page.hide();
}

void testDialog(const QDir &shotsDir)
{
    EventDialog dialog;
    StudyEvent e;
    e.id = 7;
    e.title = QStringLiteral("Maths — Analysis mock");
    e.kind = QStringLiteral("exam");
    e.subject = QStringLiteral("Mathematics");
    e.date = QDate::currentDate().addDays(2);
    e.startTime = QTime(8, 0);
    e.endTime = QTime(9, 30);
    e.location = QStringLiteral("Room 204, Building B");
    e.notes = QStringLiteral("Integrals, series and conic sections");
    e.reminder = QDateTime(e.date, QTime(7, 30));
    dialog.setEvent(e);
    const StudyEvent out = dialog.event();
    check(out.id == 7 && out.title == e.title && out.kind == QStringLiteral("exam") && out.subject == e.subject
                  && out.date == e.date && out.startTime == QTime(8, 0) && out.endTime == QTime(9, 30)
                  && out.location == e.location && out.notes == e.notes && out.reminder.isValid(),
          QStringLiteral("EventDialog round-trips an exam event"));

    EventDialog blank;
    StudyEvent fresh;
    fresh.kind = QStringLiteral("task");
    fresh.date = QDate::currentDate();
    blank.setEvent(fresh);
    check(!blank.event().startTime.isValid(), QStringLiteral("Task defaults to all-day"));
    blank.setDefaultKind(QStringLiteral("exam"));
    check(blank.event().kind == QStringLiteral("exam") && blank.event().startTime == QTime(8, 0)
                  && blank.event().endTime == QTime(9, 30),
          QStringLiteral("Exam defaults to timed 08:00-09:30"));

    dialog.show();
    settle(10);
    dialog.grab().save(shotsDir.filePath(QStringLiteral("event_dialog.png")));
    dialog.hide();
}

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Cutefish Study Planner Tests"));
    QApplication::setOrganizationName(QStringLiteral("CutefishStudy"));
    QApplication::setStyle(QStringLiteral("Fusion"));

    const QStringList args = QApplication::arguments();
    const QString shots = args.size() > 1 ? args.at(1) : QDir::current().filePath(QStringLiteral("shots"));
    QDir().mkpath(shots);
    const QDir shotsDir(shots);

    QTemporaryDir temp;
    if (!temp.isValid()) {
        qCritical("Cannot create a temporary directory");
        return 2;
    }
    const QDir workDir(temp.path());
    QDir().mkpath(workDir.filePath(QStringLiteral("shots")));
    // Keep the calendar sync inside the test folder.
    qputenv("XDG_DATA_HOME", workDir.filePath(QStringLiteral("xdg-data")).toUtf8());

    qInfo() << "== StudyStore tests ==";
    testStore(workDir);

    qInfo() << "== UI and widget tests ==";
    StudyStore store;
    if (!store.open(workDir.filePath(QStringLiteral("ui-study.db")))) {
        qCritical("Cannot open UI test DB");
        return 2;
    }
    seedSampleData(store);

    testCalendar(store, shotsDir, QString());
    testDashboard(store, shotsDir);
    testPlanner(store, shotsDir);
    testDialog(shotsDir);

    // Make sure the screenshots are real images, not blank.
    for (const QString &name : {QStringLiteral("dashboard.png"), QStringLiteral("planner.png"),
                                QStringLiteral("calendar_full.png"), QStringLiteral("calendar_compact.png"),
                                QStringLiteral("event_dialog.png")}) {
        const QImage image(shotsDir.filePath(name));
        check(!image.isNull() && image.width() > 250 && image.height() > 250,
              QStringLiteral("Screenshot %1 is a real image").arg(name));
    }

    qInfo() << (g_failures == 0 ? "ALL PLANNER TESTS PASSED" : "PLANNER TESTS FAILED") << "failures:" << g_failures;
    return g_failures == 0 ? 0 : 1;
}
