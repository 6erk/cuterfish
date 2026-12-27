// Offscreen full-app smoke check and screenshot capture for Cutefish Study.
#include "MainWindow.h"
#include "Icons.h"
#include "Theme.h"

#include "CasioCalculator.h"
#include "DashboardPage.h"
#include "NotesWidget.h"
#include "PdfEditorWidget.h"
#include "PlannerPage.h"
#include "StudyStore.h"

#include "../pdf/sample_pdf.h"

#include <QAbstractButton>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QTest>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextFragment>
#include <QTextImageFormat>
#include <QTemporaryDir>

#include <cstdio>

namespace {

int g_failures = 0;

void check(bool ok, const QString &what)
{
    if (ok) {
        std::printf("  PASS  %s\n", qPrintable(what));
    } else {
        std::printf("  FAIL  %s\n", qPrintable(what));
        ++g_failures;
    }
}

int imageCount(QTextDocument *doc)
{
    int count = 0;
    if (!doc)
        return 0;
    for (QTextBlock block = doc->begin(); block.isValid(); block = block.next()) {
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            if (it.fragment().charFormat().isImageFormat())
                ++count;
        }
    }
    return count;
}

void writeTextFile(const QString &path, const QString &text)
{
    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        file.write(text.toUtf8());
}

} // namespace

int main(int argc, char *argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("cutefish-study-test"));
    QApplication::setApplicationDisplayName(QStringLiteral("Study"));
    Theme::apply(&app);
    app.setWindowIcon(appIcon());

    const QString shotDir = qEnvironmentVariable("STUDY_SHOT_DIR", QDir::current().filePath(QStringLiteral("out")));
    QDir().mkpath(shotDir);
    const QString iconOut = qEnvironmentVariable("STUDY_ICON_OUT");
    if (!iconOut.isEmpty()) {
        const bool saved = appMarkPixmap(256).save(iconOut);
        std::printf("  %s  export app icon -> %s\n", saved ? "PASS" : "FAIL", qPrintable(iconOut));
        if (!saved)
            ++g_failures;
    }

    QTemporaryDir temp;
    if (!temp.isValid()) {
        std::printf("FAIL: cannot create temporary data directory\n");
        return 1;
    }
    qputenv("XDG_DATA_HOME", QDir(temp.path()).filePath(QStringLiteral("xdg-data")).toUtf8());
    const QString dataDir = temp.path();
    const QString vault = QDir(dataDir).filePath(QStringLiteral("Notes"));
    QDir().mkpath(vault);

    writeTextFile(QDir(vault).filePath(QStringLiteral("Quadratic equations.md")),
        QStringLiteral(
            "# Quadratic equations\n\n"
            "A **quadratic equation** has the form $ax^2 + bx + c = 0$.\n\n"
            "$$\n"
            "x_{1,2} = \\frac{-b \\pm \\sqrt{b^2 - 4ac}}{2a}\n"
            "$$\n\n"
            "## Steps\n\n"
            "1. Compute the discriminant: $\\Delta = b^2 - 4ac$.\n"
            "2. If $\\Delta \\geq 0$, the equation has two real roots.\n"
            "3. Check your answer by substitution.\n\n"
            "- [x] Read the formula\n"
            "- [ ] Try the example below\n\n"
            "> Mathematics is not about numbers, but about understanding.\n\n"
            "| Step | Formula |\n"
            "| --- | --- |\n"
            "| Discriminant | $\\Delta = b^2 - 4ac$ |\n"
            "| Root | $x = \\frac{-b \\pm \\sqrt{\\Delta}}{2a}$ |\n\n"
            "See also [[Backlink]].\n\n"
            "$$\n"
            "\\int_0^1 x^2\\,\\mathrm{d}x = \\frac{1}{3}\n"
            "$$\n"));
    writeTextFile(QDir(vault).filePath(QStringLiteral("Backlink.md")),
        QStringLiteral("# Backlink\n\nThis note links back to [[Quadratic equations]].\n"));

    const QString pdfPath = QDir(dataDir).filePath(QStringLiteral("PDFs/calculus-notes.pdf"));
    if (!makeSamplePdf(pdfPath, true)) {
        std::printf("FAIL: cannot generate sample PDF\n");
        return 1;
    }
    qputenv("USER", "Berk");

    MainWindow window(dataDir);
    QObject::connect(window.pdfEditor(), &PdfEditorWidget::statusMessage, [](const QString &message) {
        std::printf("  PDF   %s\n", qPrintable(message));
    });
    window.resize(1504, 920);
    window.show();
    QTest::qWait(350);

    check(window.currentPage() == MainWindow::HomePage, QStringLiteral("starts on the Home dashboard"));
    check(window.store() && window.store()->isOpen(), QStringLiteral("planner database opens"));
    check(window.notesWidget() && QFileInfo::exists(QDir(vault).filePath(QStringLiteral("Quadratic equations.md"))),
          QStringLiteral("notes vault is prepared"));
    check(window.calculator() != nullptr, QStringLiteral("Casio calculator is embedded"));
    check(window.findChild<QAbstractButton *>(QStringLiteral("navHome")) != nullptr
              && window.findChild<QAbstractButton *>(QStringLiteral("calculatorToggleButton")) != nullptr,
          QStringLiteral("glass shell controls exist"));

    // No system title bar: the round Cutefish window buttons live in the app.
    check(window.windowFlags().testFlag(Qt::FramelessWindowHint), QStringLiteral("window is frameless (no title bar)"));
    auto *winMin = window.findChild<QAbstractButton *>(QStringLiteral("windowMinimizeButton"));
    auto *winMax = window.findChild<QAbstractButton *>(QStringLiteral("windowMaximizeButton"));
    auto *winClose = window.findChild<QAbstractButton *>(QStringLiteral("windowCloseButton"));
    check(winMin && winMax && winClose, QStringLiteral("window has minimize, maximize and close buttons"));
    check(winClose && winClose->isVisible() && winClose->mapTo(&window, winClose->rect().topLeft()).y() < 30
              && winClose->mapTo(&window, winClose->rect().topRight()).x() > window.width() - 40,
          QStringLiteral("window buttons sit in the top-right corner"));
    check(window.findChild<QAbstractButton *>(QStringLiteral("navCollapseButton")) == nullptr,
          QStringLiteral("nav rail has no second (left) sidebar button"));
    check(window.windowTitle() == QStringLiteral("Study"), QStringLiteral("window title is Study"));

    // Seed realistic planner data.
    const QDate today = QDate::currentDate();
    StudyEvent exam;
    exam.title = QStringLiteral("Analysis II \u2014 final exam");
    exam.kind = QStringLiteral("exam");
    exam.subject = QStringLiteral("Mathematics");
    exam.date = today.addDays(5);
    exam.startTime = QTime(9, 0);
    exam.endTime = QTime(11, 0);
    exam.location = QStringLiteral("Hall B");
    window.store()->addEvent(exam);

    StudyEvent deadline;
    deadline.title = QStringLiteral("Physics lab report");
    deadline.kind = QStringLiteral("deadline");
    deadline.subject = QStringLiteral("Physics");
    deadline.date = today.addDays(2);
    deadline.startTime = QTime(18, 0);
    window.store()->addEvent(deadline);

    StudyEvent study;
    study.title = QStringLiteral("Linear algebra review");
    study.kind = QStringLiteral("task");
    study.subject = QStringLiteral("Mathematics");
    study.date = today;
    study.startTime = QTime(16, 0);
    study.endTime = QTime(17, 30);
    window.store()->addEvent(study);

    window.setPage(MainWindow::HomePage);
    QTest::qWait(250);
    check(window.grab().save(QDir(shotDir).filePath(QStringLiteral("app_home.png"))),
          QStringLiteral("capture app_home.png"));

    // Navigate with the nav rail button to check real wiring.
    auto *navNotes = window.findChild<QAbstractButton *>(QStringLiteral("navNotes"));
    check(navNotes != nullptr, QStringLiteral("nav Notes button found"));
    if (navNotes)
        navNotes->click();
    QTest::qWait(200);
    check(window.currentPage() == MainWindow::NotesPage, QStringLiteral("nav rail switches to Notes"));

    window.notesWidget()->openNoteByTitle(QStringLiteral("Quadratic equations"));
    auto *calcToggle = window.notesWidget()->findChild<QAbstractButton *>(QStringLiteral("calculatorToggleButton"));
    check(calcToggle != nullptr, QStringLiteral("page Calculator toggle found"));
    if (calcToggle && !window.isCalculatorVisible())
        calcToggle->click();
    QTest::qWait(150);
    check(window.isCalculatorVisible(), QStringLiteral("Calculator toggle opens the sideline"));

    // Wait for Tectonic to render the formula images in the note editor.
    QElapsedTimer timer;
    timer.start();
    auto *preview = window.notesWidget()->findChild<QTextEdit *>(QStringLiteral("noteEditor"));
    int rendered = 0;
    while (timer.elapsed() < 20000) {
        QTest::qWait(150);
        rendered = preview ? imageCount(preview->document()) : 0;
        if (rendered >= 4)
            break;
    }
    std::printf("  INFO  preview images rendered: %d after %lld ms\n", rendered, static_cast<long long>(timer.elapsed()));
    check(rendered >= 4, QStringLiteral("live LaTeX preview renders formulas inside the app"));
    QTest::qWait(250);
    check(window.grab().save(QDir(shotDir).filePath(QStringLiteral("app_notes_calc.png"))),
          QStringLiteral("capture app_notes_calc.png"));

    // Sidebar toggle round trip: the one sidebar button sits on the sidebar
    // itself (top of the nav rail, never in a page's toggle row) and folds the
    // rail to a slim strip that keeps only the button.
    auto *sidebarToggle = window.findChild<QAbstractButton *>(QStringLiteral("sidebarToggleButton"));
    QWidget *navRail = window.findChild<QWidget *>(QStringLiteral("appNavRail"));
    check(sidebarToggle != nullptr && sidebarToggle->isVisible() && navRail != nullptr && navRail->isVisible(),
          QStringLiteral("sidebar toggle is visible on the nav rail"));
    if (sidebarToggle && navRail) {
        const int railWidth = navRail->width();
        check(sidebarToggle->parentWidget() == navRail
                  && sidebarToggle->mapTo(&window, sidebarToggle->rect().topLeft()).x() < window.width() / 4,
              QStringLiteral("sidebar toggle sits at the left on the sidebar itself"));
        check(window.notesWidget()->findChild<QAbstractButton *>(QStringLiteral("sidebarToggleButton")) == nullptr,
              QStringLiteral("the Notes page row has no second sidebar toggle"));
        sidebarToggle->click();
        QTest::qWait(100);
        check(navRail->isVisible() && navRail->width() < railWidth && sidebarToggle->isVisible()
                  && sidebarToggle->parentWidget() == navRail,
              QStringLiteral("sidebar toggle folds the nav rail to a slim strip that keeps the button"));
        sidebarToggle->click();
        QTest::qWait(100);
        check(navRail->isVisible() && navRail->width() == railWidth && sidebarToggle->isChecked(),
              QStringLiteral("sidebar toggle restores the nav rail"));
        check(window.findChild<QAbstractButton *>(QStringLiteral("navCollapseButton")) == nullptr,
              QStringLiteral("nav rail has no second sidebar button"));
    }

    // The Notes list keeps its own toggle.
    auto *notesTreeToggle = window.notesWidget()->findChild<QAbstractButton *>(QStringLiteral("notesTreeToggleButton"));
    check(notesTreeToggle != nullptr, QStringLiteral("Notes page has its own list toggle"));
    if (notesTreeToggle)
        notesTreeToggle->click();
    QTest::qWait(100);
    check(!window.notesWidget()->isTreeVisible(), QStringLiteral("Notes list toggle hides the Notes tree"));
    if (notesTreeToggle)
        notesTreeToggle->click();
    QTest::qWait(100);
    check(window.notesWidget()->isTreeVisible(), QStringLiteral("Notes list toggle restores the Notes tree"));

    auto *navPlanner = window.findChild<QAbstractButton *>(QStringLiteral("navPlanner"));
    if (navPlanner)
        navPlanner->click();
    QTest::qWait(300);
    check(window.currentPage() == MainWindow::PlannerPageIndex, QStringLiteral("nav rail switches to Planner"));
    check(window.grab().save(QDir(shotDir).filePath(QStringLiteral("app_planner_calc.png"))),
          QStringLiteral("capture app_planner_calc.png"));

    // Hide the calculator and open the PDF at full width.
    if (calcToggle)
        calcToggle->click();
    QTest::qWait(120);
    check(!window.isCalculatorVisible(), QStringLiteral("Calculator button hides the sideline"));
    auto *plannerHelperToggle = window.plannerPage()->findChild<QAbstractButton *>(QStringLiteral("helperToggleButton"));
    check(plannerHelperToggle != nullptr && plannerHelperToggle->isVisible(), QStringLiteral("Planner page has the Buffy toggle"));
    if (plannerHelperToggle) {
        plannerHelperToggle->click();
        QTest::qWait(150);
        check(window.isHelperVisible(), QStringLiteral("Buffy toggle on Planner opens the study helper"));
        check(window.grab().save(QDir(shotDir).filePath(QStringLiteral("app_helper.png"))),
              QStringLiteral("capture app_helper.png"));
        plannerHelperToggle->click();
        QTest::qWait(100);
    }

    check(window.openPdf(pdfPath), QStringLiteral("openPdf loads the sample PDF"));
    QTest::qWait(650);
    check(window.currentPage() == MainWindow::PdfPage && window.pdfEditor()->hasDocument(),
          QStringLiteral("PDF Studio shows the opened document"));
    check(window.pdfEditor()->displayName() == QStringLiteral("calculus-notes.pdf"),
          QStringLiteral("PDF header shows the file name"));
    check(window.grab().save(QDir(shotDir).filePath(QStringLiteral("app_pdf.png"))),
          QStringLiteral("capture app_pdf.png"));
    auto *pdfSidebarToggle = window.findChild<QAbstractButton *>(QStringLiteral("sidebarToggleButton"));
    auto *pdfThumbToggle = window.pdfEditor()->findChild<QAbstractButton *>(QStringLiteral("pdfThumbToggleButton"));
    check(pdfSidebarToggle != nullptr && pdfSidebarToggle->isVisible()
              && pdfSidebarToggle->parentWidget() == navRail
              && pdfSidebarToggle->mapTo(&window, pdfSidebarToggle->rect().topLeft()).x() < window.width() / 4,
          QStringLiteral("the sidebar toggle stays on the sidebar (left) on the PDF page"));
    check(window.pdfEditor()->findChild<QAbstractButton *>(QStringLiteral("sidebarToggleButton")) == nullptr,
          QStringLiteral("the PDF page row has no sidebar toggle of its own"));
    check(pdfThumbToggle != nullptr && pdfThumbToggle->isVisible()
              && pdfThumbToggle->mapTo(&window, pdfThumbToggle->rect().topLeft()).x() > window.width() / 2,
          QStringLiteral("PDF pages toggle sits on the right, next to the shell toggles"));

    // F9 shortcut should bring the calculator back.
    QTest::keyClick(&window, Qt::Key_F9);
    QTest::qWait(180);
    check(window.isCalculatorVisible(), QStringLiteral("F9 toggles the calculator sideline"));

    // Close should save state and settings without blocking.
    window.close();
    QTest::qWait(150);
    check(QFileInfo::exists(QDir(dataDir).filePath(QStringLiteral("settings.ini"))),
          QStringLiteral("settings.ini is written on close"));
    check(QFileInfo::exists(QDir(dataDir).filePath(QStringLiteral("study.db"))),
          QStringLiteral("planner database file exists"));

    std::printf("\napp_smoke: %s (%d failure%s)\n", g_failures == 0 ? "PASS" : "FAIL", g_failures,
                g_failures == 1 ? "" : "s");
    return g_failures == 0 ? 0 : 1;
}
