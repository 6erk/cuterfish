#include "StudyPlanner.h"

#include <QFontMetrics>
#include <QLocale>
#include <QMap>
#include <QPair>
#include <QSet>
#include <QStringList>

#include <algorithm>
#include <cmath>

namespace {

double roundHalf(double hours)
{
    return std::round(hours * 2.0) / 2.0;
}

// Words that appear in exam names but say nothing about the subject.
const QStringList &genericExamWords()
{
    static const QStringList words = {
        QStringLiteral("exam"), QStringLiteral("exams"), QStringLiteral("final"),
        QStringLiteral("klausur"), QStringLiteral("klausuren"),
        QStringLiteral("prüfung"), QStringLiteral("pruefung"), QStringLiteral("prufung"),
        QStringLiteral("prüfungen"), QStringLiteral("test"), QStringLiteral("tests"),
        QStringLiteral("midterm"), QStringLiteral("teil"), QStringLiteral("i"),
        QStringLiteral("ii"), QStringLiteral("iii"), QStringLiteral("iv"), QStringLiteral("v"),
        QStringLiteral("schriftlich"), QStringLiteral("mündlich"), QStringLiteral("muendlich"),
        QStringLiteral("vorlesung"), QStringLiteral("note"), QStringLiteral("notes"),
    };
    return words;
}

struct FilePages {
    QString file;
    QString display;
    QString relative;
    QVector<int> pages;
};

struct MaterialPiece {
    QString file;
    QString display;
    QVector<int> pages;
};

// "p. 4" / "pp. 12\u201334" for a sorted set of pages (runs merged).
QString pageRangeText(const QVector<int> &pages)
{
    if (pages.isEmpty())
        return QString();
    QVector<QPair<int, int>> runs;
    for (int p : pages) {
        if (!runs.isEmpty() && p <= runs.last().second + 1) {
            runs.last().second = p;
        } else {
            runs.push_back({p, p});
        }
    }
    QStringList parts;
    for (int i = 0; i < runs.size() && i < 2; ++i) {
        if (runs.at(i).first == runs.at(i).second)
            parts << QStringLiteral("p. %1").arg(runs.at(i).first);
        else
            parts << QStringLiteral("pp. %1\u2013%2").arg(runs.at(i).first).arg(runs.at(i).second);
    }
    if (runs.size() > 2)
        parts << QStringLiteral("\u2026");
    return parts.join(QStringLiteral(", "));
}

QString materialLabel(const MaterialPiece &m)
{
    if (m.pages.isEmpty())
        return m.display;
    const QString range = pageRangeText(m.pages);
    return range.isEmpty() ? m.display : m.display + QStringLiteral(" \u00B7 ") + range;
}

QString uniqueDisplayList(const QVector<MaterialPiece> &mats, int maxCount)
{
    QStringList names;
    for (const MaterialPiece &m : mats) {
        if (names.size() >= maxCount)
            break;
        if (!names.contains(m.display))
            names.push_back(m.display);
    }
    return names.join(QStringLiteral(", "));
}

// Every file the helper read, in a stable order, with its PDF pages.
QVector<FilePages> collectFiles(const HelperEngine *engine)
{
    QVector<FilePages> out;
    if (!engine || !engine->isReady())
        return out;
    QMap<QString, int> indexByRelative;
    for (int i = 0; i < engine->chunkCount(); ++i) {
        const HelperChunk &chunk = engine->chunkAt(i);
        auto it = indexByRelative.find(chunk.relative);
        int pos = 0;
        if (it == indexByRelative.end()) {
            pos = int(out.size());
            indexByRelative.insert(chunk.relative, pos);
            FilePages f;
            f.file = chunk.file;
            f.display = chunk.displayName;
            f.relative = chunk.relative;
            out.push_back(f);
        } else {
            pos = it.value();
        }
        if (chunk.page >= 1 && !out[pos].pages.contains(chunk.page))
            out[pos].pages.push_back(chunk.page);
    }
    for (FilePages &f : out)
        std::sort(f.pages.begin(), f.pages.end());
    return out;
}

// Materials whose text mentions the exam subject or title.
QVector<MaterialPiece> keywordMaterials(const HelperEngine *engine, const StudyEvent &exam, int maxFiles)
{
    QVector<MaterialPiece> out;
    if (!engine || !engine->isReady() || engine->chunkCount() == 0)
        return out;
    const QStringList raw = HelperEngine::tokenize(exam.title + QLatin1Char(' ') + exam.subject
                                                   + QLatin1Char(' ') + exam.notes);
    QStringList keys;
    for (const QString &token : raw) {
        if (token.size() < 3 || genericExamWords().contains(token) || keys.contains(token))
            continue;
        keys.push_back(token);
    }
    if (keys.isEmpty())
        return out;
    const QVector<HelperHit> hits = engine->ask(keys.join(QLatin1Char(' ')), 24);
    QStringList order;
    QMap<QString, FilePages> byRelative;
    for (const HelperHit &hit : hits) {
        if (hit.chunk < 0 || hit.chunk >= engine->chunkCount())
            continue;
        const HelperChunk &chunk = engine->chunkAt(hit.chunk);
        if (!byRelative.contains(chunk.relative)) {
            FilePages f;
            f.file = chunk.file;
            f.display = chunk.displayName;
            f.relative = chunk.relative;
            byRelative.insert(chunk.relative, f);
            order.push_back(chunk.relative);
        }
        FilePages &f = byRelative[chunk.relative];
        if (chunk.page >= 1 && !f.pages.contains(chunk.page))
            f.pages.push_back(chunk.page);
    }
    int added = 0;
    for (const QString &relative : order) {
        if (added >= maxFiles)
            break;
        FilePages f = byRelative.value(relative);
        MaterialPiece piece;
        piece.file = f.file;
        piece.display = f.display;
        piece.pages = f.pages;
        std::sort(piece.pages.begin(), piece.pages.end());
        out.push_back(piece);
        ++added;
    }
    return out;
}

// When the subject is not found in the text: the biggest PDFs in the folder,
// or the printed files when the folder has no PDFs.
QVector<MaterialPiece> fallbackMaterials(const HelperEngine *engine)
{
    QVector<MaterialPiece> out;
    const QVector<FilePages> files = collectFiles(engine);
    if (files.isEmpty())
        return out;
    QVector<FilePages> pdfs;
    for (const FilePages &f : files) {
        if (!f.pages.isEmpty())
            pdfs.push_back(f);
    }
    if (!pdfs.isEmpty()) {
        std::sort(pdfs.begin(), pdfs.end(), [](const FilePages &a, const FilePages &b) {
            if (a.pages.size() != b.pages.size())
                return a.pages.size() > b.pages.size();
            return a.relative.localeAwareCompare(b.relative) < 0;
        });
        for (int i = 0; i < pdfs.size() && i < 2; ++i) {
            MaterialPiece piece;
            piece.file = pdfs.at(i).file;
            piece.display = pdfs.at(i).display;
            piece.pages = pdfs.at(i).pages;
            out.push_back(piece);
        }
        return out;
    }
    for (int i = 0; i < files.size() && i < 2; ++i) {
        MaterialPiece piece;
        piece.file = files.at(i).file;
        piece.display = files.at(i).display;
        out.push_back(piece);
    }
    return out;
}

// Fill "what to study", file and page for every session of one exam.
void assignWhat(StudyPlanExam &exam, const HelperEngine *engine)
{
    const int sessionCount = int(exam.tasks.size());
    if (sessionCount == 0)
        return;

    QVector<MaterialPiece> mats = keywordMaterials(engine, exam.event, 3);
    if (mats.isEmpty())
        mats = fallbackMaterials(engine);

    const QString subject = exam.event.subject.trimmed().isEmpty() ? exam.event.title
                                                                   : exam.event.subject.trimmed();

    QVector<bool> isStudy(sessionCount, true);
    int studySessions = 0;
    for (int i = 0; i < sessionCount; ++i) {
        isStudy[i] = !exam.tasks.at(i).review;
        if (isStudy.at(i))
            ++studySessions;
    }

    // Flat list of page units (material index, page) for PDF materials.
    struct Unit { int mat = -1; int page = -1; };
    QVector<Unit> units;
    for (int m = 0; m < mats.size(); ++m) {
        for (int page : mats.at(m).pages)
            units.push_back({m, page});
    }

    QVector<QString> studyWhat(studySessions);
    QVector<int> studyMat(studySessions, -1);
    QVector<int> studyFirstPage(studySessions, -1);
    QVector<int> studyLastPage(studySessions, -1);

    if (studySessions > 0) {
        if (mats.isEmpty()) {
            for (int k = 0; k < studySessions; ++k)
                studyWhat[k] = QStringLiteral("Review your notes for %1: read one section, write a one-page summary and list open questions.")
                                       .arg(subject);
        } else if (!units.isEmpty()) {
            // PDF materials: walk through the pages, one piece per session.
            const int unitCount = int(units.size());
            for (int k = 0; k < studySessions; ++k) {
                int from = unitCount * k / studySessions;
                int to = unitCount * (k + 1) / studySessions;
                if (to <= from) {
                    // More sessions than pages: repeat a page from the list.
                    from = k % unitCount;
                    to = from + 1;
                }
                QMap<int, QVector<int>> pagesByMat;
                for (int u = from; u < to; ++u) {
                    const Unit &unit = units.at(u);
                    pagesByMat[unit.mat].push_back(unit.page);
                }
                QStringList parts;
                int firstMat = -1;
                QVector<int> firstPages;
                for (auto it = pagesByMat.begin(); it != pagesByMat.end(); ++it) {
                    MaterialPiece piece = mats.at(it.key());
                    piece.pages = it.value();
                    std::sort(piece.pages.begin(), piece.pages.end());
                    if (firstMat < 0) {
                        firstMat = it.key();
                        firstPages = piece.pages;
                    }
                    parts << materialLabel(piece);
                }
                studyMat[k] = firstMat;
                studyFirstPage[k] = firstPages.isEmpty() ? -1 : firstPages.first();
                studyLastPage[k] = firstPages.isEmpty() ? -1 : firstPages.last();
                studyWhat[k] = parts.join(QStringLiteral("; ")) + QStringLiteral(" \u2014 read and summarise");
            }
        } else {
            // Text files only: cycle through them.
            for (int k = 0; k < studySessions; ++k) {
                const int m = k % mats.size();
                studyMat[k] = m;
                studyWhat[k] = mats.at(m).display + QStringLiteral(" \u2014 read and make a summary of the key terms");
            }
        }
    }

    const QString reviewWhat = QStringLiteral("Review: key formulas, typical mistakes and one short practice test");
    int studyIndex = 0;
    for (int i = 0; i < sessionCount; ++i) {
        StudyPlanTask &task = exam.tasks[i];
        if (task.review) {
            if (exam.daysLeft <= 0) {
                task.what = QStringLiteral("Exam today: look over your summary and key formulas only, then rest.");
            } else {
                QString what = reviewWhat;
                const QString names = uniqueDisplayList(mats, 2);
                if (!names.isEmpty())
                    what += QStringLiteral(" (") + names + QLatin1Char(')');
                task.what = what;
            }
            task.file.clear();
            task.page = -1;
            task.lastPage = -1;
        } else {
            if (studyIndex < studySessions) {
                task.what = studyWhat.at(studyIndex);
                const int m = studyMat.at(studyIndex);
                if (m >= 0 && m < mats.size() && !mats.at(m).file.isEmpty()) {
                    task.file = mats.at(m).file;
                    task.page = studyFirstPage.at(studyIndex);
                    task.lastPage = studyLastPage.at(studyIndex);
                }
            }
            ++studyIndex;
        }
    }
}

} // namespace

QString StudyPlanner::prettyDate(const QDate &date)
{
    if (!date.isValid())
        return QString();
    const QLocale locale(QLocale::English, QLocale::UnitedKingdom);
    return locale.toString(date, QStringLiteral("ddd d MMM"));
}

QString StudyPlanner::hoursText(double hours)
{
    const double rounded = roundHalf(hours);
    if (std::abs(rounded - std::round(rounded)) < 0.01)
        return QStringLiteral("%1 h").arg(int(std::round(rounded)));
    return QStringLiteral("%1 h").arg(QString::number(rounded, 'f', 1));
}

QString StudyPlanner::countdownText(int daysLeft)
{
    if (daysLeft <= 0)
        return QStringLiteral("today");
    if (daysLeft == 1)
        return QStringLiteral("tomorrow");
    return QStringLiteral("in %1 days").arg(daysLeft);
}

double StudyPlanner::recommendedHours(int daysLeft)
{
    if (daysLeft <= 0)
        return 2.0;
    if (daysLeft == 1)
        return 3.0;
    if (daysLeft == 2)
        return 4.0;
    if (daysLeft <= 7)
        return 8.0;
    if (daysLeft <= 14)
        return 16.0;
    return 24.0;
}

QList<StudyEvent> StudyPlanner::upcomingExams(const QList<StudyEvent> &events, const QDate &today)
{
    QList<StudyEvent> out;
    for (const StudyEvent &event : events) {
        if (event.kind != QStringLiteral("exam") || !event.date.isValid() || event.date < today)
            continue;
        out.push_back(event);
    }
    std::stable_sort(out.begin(), out.end(), [](const StudyEvent &a, const StudyEvent &b) {
        if (a.date != b.date)
            return a.date < b.date;
        if (a.startTime.isValid() != b.startTime.isValid())
            return a.startTime.isValid();
        if (a.startTime.isValid() && a.startTime != b.startTime)
            return a.startTime < b.startTime;
        if (a.title != b.title)
            return a.title.localeAwareCompare(b.title) < 0;
        return a.id < b.id;
    });
    return out;
}

StudyPlan StudyPlanner::build(const HelperEngine *engine, const QList<StudyEvent> &allEvents, const QDate &today)
{
    StudyPlan plan;
    plan.today = today;
    const QList<StudyEvent> exams = upcomingExams(allEvents, today);

    for (const StudyEvent &event : exams) {
        if (plan.exams.size() >= kMaxExams)
            break;
        StudyPlanExam pe;
        pe.event = event;
        pe.daysLeft = std::max(0, int(today.daysTo(event.date)));
        pe.recommendedHours = recommendedHours(pe.daysLeft);
        const int sessionDays = pe.daysLeft <= 0 ? 1 : std::min(pe.daysLeft, kHorizonDays);
        double perDay = roundHalf(pe.recommendedHours / double(sessionDays));
        perDay = std::clamp(perDay, 0.5, kMaxHoursPerExamPerDay);
        for (int k = 0; k < sessionDays; ++k) {
            StudyPlanTask task;
            task.date = today.addDays(k);
            task.examTitle = event.title;
            task.hours = perDay;
            const bool dayBefore = pe.daysLeft >= 1 && pe.daysLeft <= kHorizonDays && k == sessionDays - 1;
            task.review = dayBefore || pe.daysLeft <= 0;
            if (task.review)
                task.hours = std::clamp(roundHalf(std::min(perDay, 1.5)), 0.5, 1.5);
            pe.tasks.push_back(task);
        }
        plan.exams.push_back(pe);
    }

    // Cap the combined load of any one day, so two exams never add up to more
    // than kMaxHoursPerDay on the same day.
    QMap<QDate, QVector<QPair<int, int>>> byDate;
    for (int ei = 0; ei < plan.exams.size(); ++ei) {
        for (int ti = 0; ti < plan.exams.at(ei).tasks.size(); ++ti)
            byDate[plan.exams.at(ei).tasks.at(ti).date].push_back({ei, ti});
    }
    for (auto it = byDate.begin(); it != byDate.end(); ++it) {
        const QVector<QPair<int, int>> &list = it.value();
        double sum = 0.0;
        for (const auto &ref : list)
            sum += plan.exams.at(ref.first).tasks.at(ref.second).hours;
        if (sum > kMaxHoursPerDay + 1e-9) {
            const double scale = kMaxHoursPerDay / sum;
            for (const auto &ref : list) {
                StudyPlanTask &task = plan.exams[ref.first].tasks[ref.second];
                task.hours = std::clamp(roundHalf(task.hours * scale), 0.5, kMaxHoursPerExamPerDay);
            }
            // Rounding up to half hours can push the day over the cap again.
            for (;;) {
                double total = 0.0;
                for (const auto &ref : list)
                    total += plan.exams.at(ref.first).tasks.at(ref.second).hours;
                if (total <= kMaxHoursPerDay + 1e-9)
                    break;
                int best = -1;
                double bestHours = 0.5;
                for (int i = 0; i < list.size(); ++i) {
                    const double h = plan.exams.at(list.at(i).first).tasks.at(list.at(i).second).hours;
                    if (h > bestHours + 1e-9) {
                        bestHours = h;
                        best = i;
                    }
                }
                if (best < 0)
                    break;
                plan.exams[list.at(best).first].tasks[list.at(best).second].hours -= 0.5;
            }
        }
    }

    for (StudyPlanExam &pe : plan.exams) {
        assignWhat(pe, engine);
        double sum = 0.0;
        for (const StudyPlanTask &task : pe.tasks)
            sum += task.hours;
        pe.plannedHours = sum;
        plan.totalHours += sum;
        for (const StudyPlanTask &task : pe.tasks)
            plan.tasks.push_back(task);
    }
    std::stable_sort(plan.tasks.begin(), plan.tasks.end(),
                     [](const StudyPlanTask &a, const StudyPlanTask &b) { return a.date < b.date; });
    return plan;
}

QString StudyPlanner::examHtml(const StudyPlanExam &exam, const QDate &today)
{
    if (exam.event.title.trimmed().isEmpty() && exam.tasks.isEmpty())
        return QString();
    const int days = std::max(0, int(today.daysTo(exam.event.date)));
    QStringList meta;
    if (!exam.event.subject.trimmed().isEmpty())
        meta << exam.event.subject.trimmed();
    meta << prettyDate(exam.event.date) << countdownText(days);

    QString html;
    html += QStringLiteral("<b>%1</b><br>").arg(exam.event.title.toHtmlEscaped());
    html += QStringLiteral("<span style=\"color:#667085\">%1</span><br>")
                    .arg(meta.join(QStringLiteral(" \u00B7 ")).toHtmlEscaped());
    html += QStringLiteral("<span style=\"color:#2569D9\"><b>%1 planned</b></span>")
                    .arg(hoursText(exam.plannedHours));
    if (std::abs(exam.plannedHours - exam.recommendedHours) > 0.51) {
        html += QStringLiteral("<span style=\"color:#667085\"> (guideline: about %1)</span>")
                        .arg(hoursText(exam.recommendedHours));
    } else {
        html += QStringLiteral("<span style=\"color:#667085\"> (guideline)</span>");
    }
    if (exam.daysLeft > kHorizonDays) {
        html += QStringLiteral("<br><span style=\"color:#667085\">First %1 days of your plan; the rest follows as the exam gets closer.</span>")
                        .arg(kHorizonDays);
    }
    for (const StudyPlanTask &task : exam.tasks) {
        html += QStringLiteral("<br><br><b>%1</b> <span style=\"color:#667085\">\u00B7 %2</span><br>%3")
                        .arg(prettyDate(task.date).toHtmlEscaped(), hoursText(task.hours),
                             task.what.toHtmlEscaped());
    }
    return html;
}

QString StudyPlanner::formatPlanHtml(const StudyPlan &plan)
{
    if (!plan.hasExams())
        return QString();
    QString html;
    html += QStringLiteral("<b>Study plan from %1</b><br>").arg(prettyDate(plan.today).toHtmlEscaped());
    html += QStringLiteral("%1 exam%2 coming up \u00B7 about %3 in total.<br>")
                    .arg(plan.exams.size())
                    .arg(plan.exams.size() == 1 ? QString() : QStringLiteral("s"))
                    .arg(hoursText(plan.totalHours));
    html += QStringLiteral("<span style=\"color:#667085\">Guideline: at most %1 per exam on a day and %2 in total per day. "
                           "The day before an exam is for review.</span>")
                    .arg(hoursText(kMaxHoursPerExamPerDay), hoursText(kMaxHoursPerDay));
    for (const StudyPlanExam &exam : plan.exams) {
        html += QStringLiteral("<br><br>");
        html += examHtml(exam, plan.today);
    }
    html += QStringLiteral("<br><br><span style=\"color:#667085\">These are guidelines from your exam dates. "
                           "Ask me about a topic for the passages to read, or change an exam date in the Planner.</span>");
    return html;
}

QString StudyPlanner::formatPlanText(const StudyPlan &plan)
{
    if (!plan.hasExams())
        return QString();
    QString text;
    text += QStringLiteral("Study plan from %1\n").arg(prettyDate(plan.today));
    text += QStringLiteral("%1 exam%2, about %3 in total\n")
                    .arg(plan.exams.size())
                    .arg(plan.exams.size() == 1 ? QString() : QStringLiteral("s"))
                    .arg(hoursText(plan.totalHours));
    for (const StudyPlanExam &exam : plan.exams) {
        text += QStringLiteral("\n%1\n  %2 \u00B7 %3 \u00B7 %4 planned (guideline about %5)\n")
                        .arg(exam.event.title)
                        .arg(prettyDate(exam.event.date), countdownText(exam.daysLeft),
                             hoursText(exam.plannedHours), hoursText(exam.recommendedHours));
        for (const StudyPlanTask &task : exam.tasks) {
            text += QStringLiteral("  %1  %2  %3\n")
                            .arg(prettyDate(task.date), hoursText(task.hours), task.what);
        }
    }
    return text;
}
