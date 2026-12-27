// Checks for the study helper engine: indexing, ranking, excerpts and the
// optional run against a real folder (pass the folder and a question as args).
#include "HelperEngine.h"
#include "StudyPlanner.h"

#include <QCoreApplication>
#include <QDate>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QMap>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>

#include <cmath>
#include <iostream>

namespace {

int g_failures = 0;

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            ++g_failures;                                                                          \
            std::cerr << "FAIL: " << msg << " (" << __FILE__ << ":" << __LINE__ << ")\n";          \
        } else {                                                                                   \
            std::cout << "PASS: " << msg << "\n";                                                  \
        }                                                                                          \
    } while (0)

bool writeText(const QString &path, const QString &text)
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    f.write(text.toUtf8());
    return true;
}

bool indexFolder(HelperEngine *engine, const QString &folder, int timeoutMs = 60000)
{
    QEventLoop loop;
    bool finished = false;
    bool ok = false;
    QString message;
    const auto conn = QObject::connect(engine, &HelperEngine::indexingFinished,
                                       [&](bool success, const QString &msg) {
                                           finished = true;
                                           ok = success;
                                           message = msg;
                                           loop.quit();
                                       });
    QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
    engine->setFolder(folder);
    if (!finished)
        loop.exec();
    QObject::disconnect(conn);
    if (!finished)
        std::cerr << "indexing did not finish in time\n";
    if (!message.isEmpty() && !ok)
        std::cerr << "indexing error: " << message.toStdString() << "\n";
    return finished && ok;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("cutefish-study"));
    QCoreApplication::setOrganizationName(QStringLiteral("Cutefish"));

    // ---- Synthetic folder ---------------------------------------------------
    QTemporaryDir tempDir;
    CHECK(tempDir.isValid(), "temp folder created");
    const QDir root(tempDir.path());
    QDir(root).mkdir(QStringLiteral("skripte"));
    QDir(root).mkdir(QStringLiteral(".hidden"));
    CHECK(writeText(root.filePath(QStringLiteral("skripte/zeiger.md")),
                    QStringLiteral("# Zeiger in C\n\n"
                                   "Ein Zeiger ist eine Variable, die eine Speicheradresse enthaelt. "
                                   "Mit dem Operator * liest man den Wert an dieser Adresse. "
                                   "Mit & bekommt man die Adresse einer Variablen.\n\n"
                                   "Ein Array ist eine Folge gleicher Elemente im Speicher.\n")),
          "markdown file written");
    CHECK(writeText(root.filePath(QStringLiteral("biologie.txt")),
                    QStringLiteral("Zucker ist ein Kohlenhydrat. Die Photosynthese bildet Zucker "
                                   "aus Wasser und Kohlendioxid. Ein Zeiger hat in der Biologie "
                                   "keine Bedeutung.\n")),
          "text file written");
    CHECK(writeText(root.filePath(QStringLiteral(".hidden/skip.md")),
                    QStringLiteral("Zeiger Zeiger Zeiger versteckt.\n")),
          "hidden file written");

    HelperEngine engine;
    CHECK(indexFolder(&engine, root.absolutePath()), "indexing the synthetic folder finishes");
    CHECK(engine.isReady(), "engine is ready after indexing");
    CHECK(engine.fileCount() == 2, "hidden folders are skipped (2 files indexed)");
    CHECK(engine.chunkCount() >= 2, "passages were built");
    CHECK(engine.pageCount() == 0, "plain text files have no PDF pages");
    std::cout << "summary: " << engine.summary().toStdString() << "\n";

    {
        const QVector<HelperHit> hits = engine.ask(QStringLiteral("Was ist ein Zeiger in C?"));
        CHECK(!hits.isEmpty(), "question finds a passage");
        if (!hits.isEmpty()) {
            const HelperChunk &top = engine.chunkAt(hits.first().chunk);
            CHECK(top.displayName == QStringLiteral("zeiger.md"), "best hit is the C script");
            CHECK(top.text.contains(QStringLiteral("Zeiger")), "best hit talks about Zeiger");
        }
        const QString lead = engine.leadAnswer(QStringLiteral("Was ist ein Zeiger in C?"), hits);
        CHECK(!lead.isEmpty(), "a lead answer is produced");
        CHECK(lead.contains(QStringLiteral("Zeiger")), "lead answer names the topic");
        std::cout << "lead: " << lead.toStdString() << "\n";
    }
    {
        const QVector<HelperHit> hits = engine.ask(QStringLiteral("Was ist Zucker?"));
        CHECK(!hits.isEmpty() && engine.chunkAt(hits.first().chunk).displayName == QStringLiteral("biologie.txt"),
              "second question ranks the biology text first");
    }
    {
        const QVector<HelperHit> hits = engine.ask(QStringLiteral("Quantencomputer"));
        CHECK(hits.isEmpty(), "an unrelated question finds nothing");
        CHECK(engine.leadAnswer(QStringLiteral("Quantencomputer"), hits).isEmpty(),
              "no lead answer for an unrelated question");
    }
    {
        const QString html = HelperEngine::highlightHtml(QStringLiteral("Ein Zeiger ist eine Variable"),
                                                         QStringLiteral("Was ist ein Zeiger?"));
        CHECK(html.contains(QStringLiteral("<b>Zeiger</b>")), "highlightHtml bolds the question term");
        const QString excerpt = HelperEngine::excerptHtml(QString(1200, QLatin1Char('a')) + QStringLiteral(" Zeiger Ende"),
                                                          QStringLiteral("Zeiger"), 200);
        CHECK(excerpt.contains(QStringLiteral("<b>Zeiger</b>")) && excerpt.contains(QChar(0x2026)),
              "excerptHtml cuts a window around the match");
    }
    {
        const QStringList tokens = HelperEngine::tokenize(QStringLiteral("Wie funktioniert ein Zeiger in C?"));
        CHECK(!tokens.contains(QStringLiteral("wie")) && !tokens.contains(QStringLiteral("ein")),
              "stop words are removed from the question");
        CHECK(tokens.contains(QStringLiteral("zeiger")) && tokens.contains(QStringLiteral("c")),
              "content words stay in the question");
    }
    {
        // A missing folder reports an error instead of crashing.
        HelperEngine bad;
        QEventLoop loop;
        bool done = false;
        bool ok = true;
        QObject::connect(&bad, &HelperEngine::indexingFinished, [&](bool success, const QString &) {
            done = true;
            ok = success;
            loop.quit();
        });
        bad.setFolder(root.filePath(QStringLiteral("does-not-exist")));
        if (!done) {
            QTimer::singleShot(3000, &loop, &QEventLoop::quit);
            loop.exec();
        }
        CHECK(done && !ok && !bad.isReady(), "a missing folder finishes with an error");
    }

    // ---- Study planner -----------------------------------------------------
    {
        const QDate today(2026, 12, 26);
        auto makeEvent = [&today](int id, const QString &title, const QString &subject, int inDays,
                                  const QString &kind) {
            StudyEvent e;
            e.id = id;
            e.title = title;
            e.subject = subject;
            e.kind = kind;
            e.date = today.addDays(inDays);
            return e;
        };
        QList<StudyEvent> events;
        events << makeEvent(1, QStringLiteral("Analysis II \u2014 final exam"), QStringLiteral("Mathematics"), 5,
                            QStringLiteral("exam"))
               << makeEvent(2, QStringLiteral("Physics lab exam"), QStringLiteral("Physics"), 1,
                            QStringLiteral("exam"))
               << makeEvent(3, QStringLiteral("Biologie \u2014 Zellbiologie"), QStringLiteral("Biologie"), 20,
                            QStringLiteral("exam"))
               << makeEvent(4, QStringLiteral("Physics lab report"), QStringLiteral("Physics"), 2,
                            QStringLiteral("deadline"))
               << makeEvent(5, QStringLiteral("Old exam"), QStringLiteral("Mathematics"), -5,
                            QStringLiteral("exam"));

        const QList<StudyEvent> upcoming = StudyPlanner::upcomingExams(events, today);
        CHECK(upcoming.size() == 3, "planner keeps only the 3 upcoming exams");
        CHECK(upcoming.size() == 3 && upcoming.at(0).id == 2 && upcoming.at(1).id == 1 && upcoming.at(2).id == 3,
              "planner sorts exams by date, soonest first");
        CHECK(StudyPlanner::recommendedHours(0) == 2.0 && StudyPlanner::recommendedHours(1) == 3.0
                      && StudyPlanner::recommendedHours(2) == 4.0 && StudyPlanner::recommendedHours(5) == 8.0
                      && StudyPlanner::recommendedHours(7) == 8.0 && StudyPlanner::recommendedHours(8) == 16.0
                      && StudyPlanner::recommendedHours(14) == 16.0 && StudyPlanner::recommendedHours(15) == 24.0,
              "recommended hours grow as the exam gets closer");
        CHECK(StudyPlanner::hoursText(1.5) == QStringLiteral("1.5 h")
                      && StudyPlanner::hoursText(2.0) == QStringLiteral("2 h"),
              "hours are printed as 1.5 h / 2 h");
        CHECK(StudyPlanner::countdownText(0) == QStringLiteral("today")
                      && StudyPlanner::countdownText(1) == QStringLiteral("tomorrow")
                      && StudyPlanner::countdownText(5) == QStringLiteral("in 5 days"),
              "countdown text is readable");
        CHECK(StudyPlanner::prettyDate(QDate(2026, 12, 29)) == QStringLiteral("Tue 29 Dec"),
              "plan dates are printed like Tue 29 Dec");

        const StudyPlan plan = StudyPlanner::build(&engine, events, today);
        CHECK(plan.hasExams() && plan.exams.size() == 3, "plan holds the 3 upcoming exams");
        CHECK(plan.exams.size() == 3 && plan.exams.at(1).event.id == 1 && plan.exams.at(1).daysLeft == 5,
              "plan lists Analysis II with 5 days left");
        CHECK(plan.exams.size() == 3 && plan.exams.at(1).tasks.size() == 5,
              "a 5-day exam gets one session per day");
        CHECK(plan.exams.size() == 3 && plan.exams.at(1).tasks.last().review
                      && plan.exams.at(1).tasks.last().date == today.addDays(4),
              "the day before the exam is a review session");
        CHECK(plan.exams.size() == 3 && plan.exams.at(0).tasks.size() == 1 && plan.exams.at(0).tasks.first().review,
              "an exam tomorrow gets a review session today");
        CHECK(plan.exams.size() == 3 && plan.exams.at(2).tasks.size() == StudyPlanner::kHorizonDays
                      && plan.exams.at(2).daysLeft == 20,
              "an exam 20 days away gets the 14-day start plan");

        bool datesOk = true;
        bool whatOk = true;
        for (const StudyPlanExam &pe : plan.exams) {
            for (const StudyPlanTask &task : pe.tasks) {
                if (!task.date.isValid() || task.date < today || task.date > pe.event.date)
                    datesOk = false;
                if (task.what.trimmed().isEmpty() || task.hours < 0.5 || task.hours > StudyPlanner::kMaxHoursPerExamPerDay)
                    whatOk = false;
            }
        }
        CHECK(datesOk, "every session falls between today and its exam");
        CHECK(whatOk, "every session says what to study and stays within 0.5-2.5 h");

        QMap<QDate, double> hoursPerDay;
        double summed = 0.0;
        for (const StudyPlanTask &task : plan.tasks) {
            hoursPerDay[task.date] += task.hours;
            summed += task.hours;
        }
        bool dayCapOk = true;
        for (auto it = hoursPerDay.begin(); it != hoursPerDay.end(); ++it) {
            if (it.value() > StudyPlanner::kMaxHoursPerDay + 1e-6)
                dayCapOk = false;
        }
        CHECK(dayCapOk, "no day plans more than 4 h in total");
        CHECK(std::abs(summed - plan.totalHours) < 1e-6, "total hours are the sum of all sessions");
        CHECK(plan.tasks.size() == 20, "all sessions of all exams are collected (1 + 5 + 14)");

        bool sortedTasks = true;
        for (int i = 1; i < plan.tasks.size(); ++i) {
            if (plan.tasks.at(i).date < plan.tasks.at(i - 1).date)
                sortedTasks = false;
        }
        CHECK(sortedTasks, "combined sessions are sorted by date");

        QString bioWhat;
        if (plan.exams.size() == 3) {
            for (const StudyPlanTask &task : plan.exams.at(2).tasks)
                bioWhat += task.what + QLatin1Char('\n');
        }
        CHECK(bioWhat.contains(QStringLiteral("biologie.txt")),
              "the biology exam picks the biology material in the folder");

        const QString text = StudyPlanner::formatPlanText(plan);
        const QString html = StudyPlanner::formatPlanHtml(plan);
        CHECK(text.contains(QStringLiteral("Analysis II \u2014 final exam"))
                      && text.contains(QStringLiteral("Biologie \u2014 Zellbiologie"))
                      && text.contains(QStringLiteral("in 5 days")),
              "the plan text names the exams, dates and countdowns");
        CHECK(html.contains(QStringLiteral("Study plan from Sat 26 Dec"))
                      && html.contains(QStringLiteral("Analysis II \u2014 final exam"))
                      && html.contains(QStringLiteral("Review")),
              "the plan HTML has a heading, exam cards and a review step");
        CHECK(StudyPlanner::formatPlanText(StudyPlanner::build(&engine, events, today)) == text,
              "the plan is deterministic");

        // No folder: hours and general tasks still work.
        const StudyPlan dry = StudyPlanner::build(nullptr, events, today);
        CHECK(dry.hasExams() && dry.exams.size() == 3 && !dry.tasks.isEmpty(), "a plan works without a folder");
        bool dryOk = true;
        for (const StudyPlanTask &task : dry.tasks) {
            if (task.what.trimmed().isEmpty() || task.hours < 0.5)
                dryOk = false;
        }
        CHECK(dryOk, "a plan without a folder still says what to study");

        // No exams: an empty plan, rendered as nothing.
        QList<StudyEvent> noExams;
        noExams << makeEvent(9, QStringLiteral("Lab report"), QStringLiteral("Physics"), 2,
                             QStringLiteral("deadline"))
                << makeEvent(10, QStringLiteral("Past exam"), QStringLiteral("Physics"), -1,
                             QStringLiteral("exam"));
        const StudyPlan none = StudyPlanner::build(&engine, noExams, today);
        CHECK(!none.hasExams() && none.tasks.isEmpty() && none.totalHours == 0.0,
              "no upcoming exams make an empty plan");
        CHECK(StudyPlanner::formatPlanHtml(none).isEmpty() && StudyPlanner::formatPlanText(none).isEmpty(),
              "an empty plan renders as nothing");

        // Exam today: one light review session today.
        QList<StudyEvent> todayExam;
        todayExam << makeEvent(11, QStringLiteral("Maths quiz"), QStringLiteral("Mathematics"), 0,
                               QStringLiteral("exam"));
        const StudyPlan onTheDay = StudyPlanner::build(&engine, todayExam, today);
        CHECK(onTheDay.hasExams() && onTheDay.tasks.size() == 1
                      && onTheDay.tasks.first().date == today && onTheDay.tasks.first().review
                      && onTheDay.tasks.first().hours <= 2.0
                      && onTheDay.tasks.first().what.contains(QStringLiteral("Exam today")),
              "an exam today gets one short review task");

        // Two exams on the same day share the 4 h day cap.
        QList<StudyEvent> sameDay;
        sameDay << makeEvent(12, QStringLiteral("Maths exam"), QStringLiteral("Mathematics"), 2,
                             QStringLiteral("exam"))
                << makeEvent(13, QStringLiteral("Physics exam"), QStringLiteral("Physics"), 2,
                             QStringLiteral("exam"));
        const StudyPlan doubled = StudyPlanner::build(&engine, sameDay, today);
        QMap<QDate, double> doubledPerDay;
        for (const StudyPlanTask &task : doubled.tasks)
            doubledPerDay[task.date] += task.hours;
        bool doubledOk = !doubled.tasks.isEmpty();
        for (auto it = doubledPerDay.begin(); it != doubledPerDay.end(); ++it) {
            if (it.value() > StudyPlanner::kMaxHoursPerDay + 1e-6)
                doubledOk = false;
        }
        CHECK(doubledOk, "two exams on the same date still stay within 4 h per day");
    }

    // ---- Real folder (optional) --------------------------------------------
    if (argc >= 2) {
        const QString folder = QString::fromLocal8Bit(argv[1]);
        const QString question = argc >= 3 ? QString::fromLocal8Bit(argv[2]) : QStringLiteral("Was ist ein Zeiger?");
        HelperEngine real;
        QElapsedTimer timer;
        timer.start();
        const bool ok = indexFolder(&real, folder, 240000);
        std::cout << "real folder: " << folder.toStdString() << "\n  index ok=" << ok
                  << " time=" << timer.elapsed() << " ms  " << real.summary().toStdString() << "  rss="
                  << ([] {
                         QFile f(QStringLiteral("/proc/self/status"));
                         if (f.open(QIODevice::ReadOnly)) {
                             for (const QByteArray &line : f.readAll().split('\n'))
                                 if (line.startsWith("VmRSS:"))
                                     return line.mid(6).trimmed().toStdString();
                         }
                         return std::string("?");
                     })() << "\n";
        CHECK(ok && real.fileCount() > 0, "real folder indexes");
        if (argc >= 3) {
            timer.restart();
            const QVector<HelperHit> hits = real.ask(question, 4);
            const qint64 askMs = timer.elapsed();
            std::cout << "question: " << question.toStdString() << "  (" << askMs << " ms, " << hits.size()
                      << " hits)\n";
            const QString lead = real.leadAnswer(question, hits);
            std::cout << "  lead: " << lead.toStdString() << "\n";
            for (const HelperHit &hit : hits) {
                const HelperChunk &c = real.chunkAt(hit.chunk);
                std::cout << "  - " << c.relative.toStdString() << (c.page >= 1 ? " p." + std::to_string(c.page) : "")
                          << "  score=" << hit.score << "  terms=";
                for (const QString &t : hit.terms)
                    std::cout << t.toStdString() << ",";
                std::cout << "\n    " << hit.snippet.left(160).toStdString() << "\n";
            }
        }
        // Second run uses the cache.
        HelperEngine again;
        timer.restart();
        const bool cached = indexFolder(&again, folder, 240000);
        std::cout << "cached index: ok=" << cached << " time=" << timer.elapsed() << " ms\n";
    }

    std::cout << (g_failures == 0 ? "ALL HELPER TESTS PASSED" : "HELPER TESTS FAILED")
              << " (failures=" << g_failures << ")\n";
    return g_failures == 0 ? 0 : 1;
}
