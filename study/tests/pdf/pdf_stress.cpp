// Stress check on real books: opening time, memory, lazy thumbnails, search
// and page jumps while measuring how long the event loop is blocked.
// Usage: pdf_stress OUTDIR PDF [PDF...]   (the PDFs are copied, never changed)
#include "PdfEditorWidget.h"
#include "PdfPageCanvas.h"
#include "PenTray.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProcess>
#include <QTest>
#include <QTimer>

#include <algorithm>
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

long rssKb()
{
    QFile f(QStringLiteral("/proc/self/status"));
    if (!f.open(QIODevice::ReadOnly))
        return 0;
    for (const QByteArray &line : f.readAll().split('\n')) {
        if (line.startsWith("VmRSS:"))
            return line.mid(6).trimmed().split(' ').value(0).toLong();
    }
    return 0;
}

struct GapMeter {
    QElapsedTimer clock;
    qint64 last = -1;
    qint64 maxGap = 0;
    int ticks = 0;
    void reset()
    {
        clock.restart();
        last = -1;
        maxGap = 0;
        ticks = 0;
    }
    void tick()
    {
        const qint64 now = clock.elapsed();
        if (last >= 0)
            maxGap = std::max(maxGap, now - last);
        last = now;
        ++ticks;
    }
};

void pump(int ms)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 15);
}

bool runTool(const QString &program, const QStringList &args)
{
    QProcess p;
    p.start(program, args);
    if (!p.waitForFinished(120000))
        return false;
    return p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
}

QJsonObject readSidecar(const QString &pdfPath)
{
    QFile f(pdfPath + QStringLiteral(".cfstudy.json"));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    if (argc < 3) {
        std::cerr << "usage: pdf_stress OUTDIR PDF [PDF...]\n";
        return 2;
    }
    const QDir out(QString::fromLocal8Bit(argv[1]));
    QDir().mkpath(out.absolutePath());

    for (int a = 2; a < argc; ++a) {
        const QFileInfo src(QString::fromLocal8Bit(argv[a]));
        if (!src.exists()) {
            CHECK(false, "input PDF exists: " + src.fileName().toStdString());
            continue;
        }
        const QString copyPath = out.filePath(QStringLiteral("stress_") + src.fileName());
        QFile::remove(copyPath);
        QFile::remove(copyPath + QStringLiteral(".cfstudy.json"));
        QFile::remove(copyPath + QStringLiteral(".bak"));
        if (!QFile::copy(src.absoluteFilePath(), copyPath)) {
            CHECK(false, "copy of " + src.fileName().toStdString());
            continue;
        }
        std::cout << "=== " << src.fileName().toStdString() << " (" << src.size() / 1024 << " KiB)\n";

        const long rssBase = rssKb();
        QElapsedTimer timer;
        timer.start();
        PdfEditorWidget editor;
        editor.resize(1360, 880);
        editor.show();
        pump(120);
        const long rssUi = rssKb();

        GapMeter meter;
        QTimer gapTimer;
        gapTimer.setInterval(20);
        QObject::connect(&gapTimer, &QTimer::timeout, [&meter] { meter.tick(); });
        meter.reset();
        gapTimer.start();

        timer.restart();
        const bool opened = editor.openPdf(copyPath);
        const qint64 openMs = timer.elapsed();
        CHECK(opened, "openPdf succeeds");
        if (!opened)
            continue;
        const int pages = editor.pageCount();
        pump(400);
        std::cout << "open: " << openMs << " ms  pages=" << pages << "  rss now " << rssKb() / 1024
                  << " MiB (ui base " << rssUi / 1024 << ", test base " << rssBase / 1024 << ")\n";
        CHECK(openMs < 5000, "open stays under 5 s");

        auto *thumbs = editor.findChild<QListWidget *>(QStringLiteral("pdfThumbs"));
        CHECK(thumbs != nullptr && thumbs->count() == pages, "thumbnail list has one row per page");
        if (!thumbs)
            continue;
        const auto renderedCount = [&editor] { return editor.renderedThumbnailCount(); };
        const int renderedOpen = renderedCount();
        std::cout << "thumbnails rendered right after open: " << renderedOpen << " of " << pages << "\n";
        CHECK(renderedOpen > 0 && renderedOpen <= 40, "only visible thumbnails render right after open");

        // Jump to the middle of the book.
        meter.reset();
        const int middle = pages / 2;
        editor.goToPage(middle);
        pump(350);
        std::cout << "jump to page " << middle + 1 << ": max event gap " << meter.maxGap << " ms, rendered "
                  << renderedCount() << ", rss " << rssKb() / 1024 << " MiB\n";
        CHECK(meter.maxGap < 400, "jumping far into the book keeps the window responsive");
        CHECK(renderedCount() <= 80, "thumbnails render only around the visible page");

        // Jump to the last page and back.
        meter.reset();
        timer.restart();
        editor.goToPage(pages - 1);
        std::cout << "  goToPage(last) call: " << timer.elapsed() << " ms\n";
        timer.restart();
        pump(250);
        std::cout << "  pump after last: " << timer.elapsed() << " ms\n";
        timer.restart();
        editor.goToPage(0);
        std::cout << "  goToPage(first) call: " << timer.elapsed() << " ms\n";
        timer.restart();
        pump(250);
        std::cout << "  pump after first: " << timer.elapsed() << " ms\n";
        std::cout << "jump to end and back: max event gap " << meter.maxGap << " ms, rendered " << renderedCount()
                  << "\n";
        CHECK(meter.maxGap < 400, "jumping to the end and back keeps the window responsive");

        // Search the whole book in the background.
        QLineEdit *search = editor.findChild<QLineEdit *>(QStringLiteral("pdfSearch"));
        QLabel *info = editor.findChild<QLabel *>(QStringLiteral("pdfSearchInfo"));
        CHECK(search != nullptr && info != nullptr, "search box and info label exist");
        if (search && info) {
            meter.reset();
            timer.restart();
            search->setText(QStringLiteral("Kraft"));
            QMetaObject::invokeMethod(search, "returnPressed");
            const qint64 enterMs = timer.elapsed();
            while (info->text().startsWith(QStringLiteral("Searching")) && timer.elapsed() < 90000)
                pump(30);
            const qint64 searchMs = timer.elapsed();
            std::cout << "search \"Kraft\": " << searchMs << " ms  result: " << info->text().toStdString()
                      << "  enter call " << enterMs << " ms  max event gap " << meter.maxGap << " ms  rss "
                      << rssKb() / 1024 << " MiB\n";
            CHECK(enterMs < 120, "pressing Enter returns to the event loop at once");
            CHECK(!info->text().startsWith(QStringLiteral("Searching")), "search finishes within 90 s");
            CHECK(!info->text().isEmpty() && info->text() != QStringLiteral("No matches"),
                  "search finds \"Kraft\" in the book");
            CHECK(meter.maxGap < 400, "searching all pages keeps the window responsive");

            // Jump to the next page with a match by pressing Enter again.
            QMetaObject::invokeMethod(search, "returnPressed");
            pump(150);
            std::cout << "next match page: " << editor.currentPageIndex() + 1 << "\n";
            CHECK(editor.currentPageIndex() >= 0 && editor.currentPageIndex() < pages, "next match stays in range");
            search->clear();
            QMetaObject::invokeMethod(search, "returnPressed");
            pump(60);
            CHECK(info->text().isEmpty(), "clearing the search box clears the search state");
        }

        // Draw one ink stroke on the middle page and save.
        editor.goToPage(middle);
        pump(200);
        PenTray *tray = editor.findChild<PenTray *>(QStringLiteral("pdfPenTray"));
        PdfPageCanvas *canvas = editor.findChild<PdfPageCanvas *>();
        CHECK(tray != nullptr && canvas != nullptr, "pen tray and canvas exist");
        if (tray && canvas) {
            const int penIdx = tray->penIndex(PenTray::Kind::Pen);
            QTest::mouseClick(tray, Qt::LeftButton, Qt::NoModifier, tray->itemCenter(penIdx));
            pump(40);
            const QPoint mid = canvas->pageRectFor(middle).center().toPoint();
            QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, mid - QPoint(50, 0));
            QTest::mouseMove(canvas, mid + QPoint(50, 6), 10);
            QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier, mid + QPoint(50, 6));
            pump(80);
            CHECK(readSidecar(copyPath).value(QStringLiteral("annotations")).toArray().size() == 1,
                  "one ink annotation is tracked in the sidecar");
            timer.restart();
            const bool saved = editor.save();
            const qint64 saveMs = timer.elapsed();
            std::cout << "save with one ink stroke: " << saveMs << " ms\n";
            CHECK(saved, "save succeeds on the large book");
            CHECK(!QFileInfo::exists(copyPath + QStringLiteral(".cfstudy.json")), "sidecar is cleared after save");
            CHECK(runTool(QStringLiteral("qpdf"), {QStringLiteral("--check"), copyPath}),
                  "saved book passes qpdf --check");
            CHECK(editor.pageCount() == pages, "page count is unchanged after save");
            CHECK(editor.openPdf(copyPath), "saved book opens again");
            pump(250);
            std::cout << "reopened saved book: pages=" << editor.pageCount() << "  rss " << rssKb() / 1024 << " MiB\n";
            CHECK(editor.pageCount() == pages, "reopened saved book has the same page count");
        }
        gapTimer.stop();
        editor.close();
    }

    std::cout << (g_failures == 0 ? "ALL PDF STRESS TESTS PASSED" : "PDF STRESS TESTS FAILED")
              << " (failures=" << g_failures << ")\n";
    return g_failures == 0 ? 0 : 1;
}
