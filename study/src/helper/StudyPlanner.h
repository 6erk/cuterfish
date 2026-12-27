// Study planner for the Buffy helper: turns the exam dates in the planner and
// the materials in the open folder into a day-by-day study plan.
// Pure logic (no widgets), deterministic and offline.
#pragma once

#include "HelperEngine.h"
#include "StudyStore.h"

#include <QDate>
#include <QList>
#include <QString>
#include <QVector>

struct StudyPlanTask {
    QDate date;
    QString examTitle;
    double hours = 0.0;
    QString what;      // e.g. "EIP_07.pdf \u00B7 pp. 12\u201334 \u2014 read and summarise"
    QString file;      // absolute path of the material, empty when none is known
    int page = -1;     // first page of the range (1-based), -1 when none
    int lastPage = -1; // last page of the range (1-based), -1 when none
    bool review = false;
};

struct StudyPlanExam {
    StudyEvent event;
    int daysLeft = 0;
    double recommendedHours = 0.0; // guideline for this exam
    double plannedHours = 0.0;     // sum of its sessions
    QVector<StudyPlanTask> tasks;  // one session per study day, in date order
};

struct StudyPlan {
    QDate today;
    QVector<StudyPlanExam> exams;
    QVector<StudyPlanTask> tasks;  // all sessions, sorted by date, then exam order
    double totalHours = 0.0;

    bool hasExams() const { return !exams.isEmpty(); }
};

class StudyPlanner
{
public:
    // Limits keep a plan realistic for one student.
    static constexpr double kMaxHoursPerExamPerDay = 2.5;
    static constexpr double kMaxHoursPerDay = 4.0;
    static constexpr int kMaxExams = 6;
    // Exams further away than this get a two-week start plan.
    static constexpr int kHorizonDays = 14;

    // Exams from `events` that are still ahead of or on `today`, soonest first.
    static QList<StudyEvent> upcomingExams(const QList<StudyEvent> &events, const QDate &today);

    // Guideline for the total study time of one exam, scaled by how soon it is:
    // today or tomorrow: 2-3 h, in 2 days: 4 h, in 3-7 days: 8 h, in 8-14
    // days: 16 h, later: 24 h.
    static double recommendedHours(int daysLeft);

    // Build the plan. `engine` may be null or not ready: the plan then gives
    // the hours and general tasks without page numbers.
    static StudyPlan build(const HelperEngine *engine, const QList<StudyEvent> &allEvents, const QDate &today);

    // HTML for one exam card in the helper chat.
    static QString examHtml(const StudyPlanExam &exam, const QDate &today);
    // HTML for the whole plan (intro + one card per exam + footer hint).
    static QString formatPlanHtml(const StudyPlan &plan);
    // Plain-text form of the whole plan (tests, logs, copy and paste).
    static QString formatPlanText(const StudyPlan &plan);

    static QString prettyDate(const QDate &date); // "Tue 29 Dec"
    static QString hoursText(double hours);       // "1.5 h", "2 h"
    static QString countdownText(int daysLeft);   // "today", "tomorrow", "in 5 days"
};
