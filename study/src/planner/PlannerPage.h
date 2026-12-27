// Full planner: month calendar, selected-day agenda and upcoming exams.
#ifndef CUTEFISH_STUDY_PLANNER_PAGE_H
#define CUTEFISH_STUDY_PLANNER_PAGE_H

#include <QDate>
#include <QList>
#include <QWidget>

#include "StudyStore.h"

class CalendarWidget;
class QLabel;
class QTimer;
class QHBoxLayout;
class QVBoxLayout;

class PlannerPage : public QWidget
{
    Q_OBJECT
public:
    explicit PlannerPage(StudyStore *store, QWidget *parent = nullptr);

    void refresh();
    // Top row of the page (title, Export .ics). The shell adds its toggles here.
    QHBoxLayout *headerLayout() const { return m_headerLayout; }

public slots:
    void addEvent(const QString &kind = QStringLiteral("exam"));
    void editEvent(int id);

signals:
    void eventCreated(int id);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void buildUi();
    void updateSelectedDay();
    void updateUpcoming();
    void exportIcs();
    void showStatus(const QString &message, bool error = false);
    void addRows(QVBoxLayout *layout, const QList<StudyEvent> &events, bool showDate, int maxCount,
                 const QString &emptyText);

    StudyStore *m_store = nullptr;
    QDate m_selectedDate;
    QHBoxLayout *m_headerLayout = nullptr;
    CalendarWidget *m_calendar = nullptr;
    QLabel *m_selectedHeading = nullptr;
    QLabel *m_status = nullptr;
    QVBoxLayout *m_selectedList = nullptr;
    QVBoxLayout *m_upcomingList = nullptr;
    QTimer *m_statusTimer = nullptr;
};

#endif
