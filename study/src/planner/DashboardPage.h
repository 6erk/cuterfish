// Home dashboard: greeting, today's agenda, next exams and month calendar.
#ifndef CUTEFISH_STUDY_DASHBOARD_PAGE_H
#define CUTEFISH_STUDY_DASHBOARD_PAGE_H

#include <QDate>
#include <QList>
#include <QWidget>

#include "StudyStore.h"

class CalendarWidget;
class QLabel;
class QHBoxLayout;
class QVBoxLayout;

class DashboardPage : public QWidget
{
    Q_OBJECT
public:
    explicit DashboardPage(StudyStore *store, QWidget *parent = nullptr);

    void refresh();
    void setGreetingName(const QString &name);
    QString greetingName() const { return m_name; }
    // Top row of the page (greeting, page buttons). The shell adds its toggles here.
    QHBoxLayout *headerLayout() const { return m_headerLayout; }

signals:
    void newNoteRequested();
    void openPdfRequested();
    void addExamRequested();
    void openPlannerRequested();
    void openEventRequested(int id);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void buildUi();
    void updateGreeting();
    void updateSubtitle();
    void rebuildLists();
    void updateSelectedDay();
    void addEventRows(QVBoxLayout *layout, const QList<StudyEvent> &events, bool showDate, int maxCount,
                      const QString &emptyText);

    StudyStore *m_store = nullptr;
    QString m_name;
    QHBoxLayout *m_headerLayout = nullptr;
    CalendarWidget *m_calendar = nullptr;
    QLabel *m_greeting = nullptr;
    QLabel *m_subtitle = nullptr;
    QLabel *m_selectedHeading = nullptr;
    QVBoxLayout *m_todayList = nullptr;
    QVBoxLayout *m_examList = nullptr;
    QVBoxLayout *m_upcomingList = nullptr;
    QVBoxLayout *m_selectedList = nullptr;
    QDate m_selectedDate;
};

#endif
