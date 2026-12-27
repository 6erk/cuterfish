#include "sample_pdf.h"

#include "PdfEditorWidget.h"
#include "PdfPageCanvas.h"
#include "PenTray.h"
#include "SignatureDialog.h"

#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QScrollArea>
#include <QScrollBar>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QTest>
#include <QToolButton>
#include <QWheelEvent>
#include <QNativeGestureEvent>
#include <QPointingDevice>
#include <QDirIterator>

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

QToolButton *buttonByName(QWidget *root, const QString &name)
{
    return root->findChild<QToolButton *>(name);
}

QToolButton *toolButton(QWidget *root, PdfPageCanvas::Tool tool)
{
    auto *group = root->findChild<QButtonGroup *>();
    if (!group)
        return nullptr;
    return qobject_cast<QToolButton *>(group->button(int(tool)));
}

PenTray *penTrayOf(QWidget *editor)
{
    return editor->findChild<PenTray *>(QStringLiteral("pdfPenTray"));
}

// Click the slot of one pen in the tray, like a user picking a pencil up.
void clickPen(QWidget *editor, int index)
{
    PenTray *tray = penTrayOf(editor);
    if (!tray || index < 0 || index >= tray->count())
        return;
    QTest::mouseClick(tray, Qt::LeftButton, Qt::NoModifier, tray->itemCenter(index));
}

QJsonObject readSidecar(const QString &pdfPath)
{
    QFile f(pdfPath + QStringLiteral(".cfstudy.json"));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

bool runTool(const QString &program, const QStringList &args)
{
    QProcess p;
    p.start(program, args);
    if (!p.waitForFinished(60000))
        return false;
    if (p.exitCode() != 0)
        std::cerr << p.readAllStandardError().toStdString() << "\n";
    return p.exitCode() == 0;
}

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const QString outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QStringLiteral("/out");
    QDir().mkpath(outDir);
    const QString sample = outDir + QStringLiteral("/ui_sample.pdf");
    QFile::remove(sample);
    QFile::remove(sample + QStringLiteral(".cfstudy.json"));
    QFile::remove(sample + QStringLiteral(".bak"));
    CHECK(makeSamplePdf(sample, true), "UI sample PDF created");

    PdfEditorWidget editor;
    editor.resize(1180, 800);
    editor.show();
    QTest::qWait(120);

    bool titleSignal = false;
    QObject::connect(&editor, &PdfEditorWidget::documentTitleChanged, [&](const QString &t) {
        if (t == QStringLiteral("ui_sample.pdf"))
            titleSignal = true;
    });
    CHECK(editor.openPdf(sample), "openPdf succeeds");
    CHECK(editor.hasDocument(), "hasDocument is true after open");
    CHECK(editor.displayName() == QStringLiteral("ui_sample.pdf"), "display name is correct");
    CHECK(editor.isThumbnailSidebarVisible(), "thumbnail sidebar starts visible");
    CHECK(titleSignal, "documentTitleChanged emitted");
    QTest::qWait(200);
    editor.grab().save(outDir + QStringLiteral("/ui_open.png"));

    PdfPageCanvas *canvas = editor.findChild<PdfPageCanvas *>();
    CHECK(canvas != nullptr, "canvas found");
    if (!canvas)
        return 1;

    // ---- Pick the yellow highlighter out of the pen tray -------------------
    PenTray *tray = penTrayOf(&editor);
    CHECK(tray != nullptr, "pen tray exists in the toolbar");
    const int highIdx = tray ? tray->penIndex(PenTray::Kind::Highlighter) : -1;
    CHECK(highIdx >= 0, "pen tray has a highlighter");
    clickPen(&editor, highIdx);
    QTest::qWait(60);
    CHECK(tray && tray->activeIndex() == highIdx, "clicking the highlighter makes it the active pen");

    // ---- Continuous view: both pages live in one scroll area ----------------
    {
        auto *scroll = editor.findChild<QScrollArea *>(QStringLiteral("pdfScroll"));
        CHECK(scroll != nullptr, "the document scroll area exists");
        CHECK(canvas->pageRectFor(0).width() > 100 && canvas->pageRectFor(1).width() > 100,
              "both sample pages have a layout rectangle");
        CHECK(canvas->pageRectFor(1).top() > canvas->pageRectFor(0).bottom(),
              "single-page view stacks the pages vertically for continuous scrolling");
        CHECK(canvas->height() > canvas->pageRectFor(1).bottom(), "the canvas is taller than one page");
        if (scroll) {
            CHECK(scroll->verticalScrollBar()->maximum() > 50,
                  "the scroll bar can scroll down to the second page");
            CHECK(editor.currentPageIndex() == 0, "the view starts on page 1");
            const int page2Top = int(canvas->pageRectFor(1).top());
            scroll->verticalScrollBar()->setValue(std::min(page2Top, scroll->verticalScrollBar()->maximum()));
            QTest::qWait(80);
            CHECK(editor.currentPageIndex() == 1, "scrolling down makes page 2 the current page");
            {
                bool rendered = false;
                for (int i = 0; i < 100 && !rendered; ++i) {
                    QTest::qWait(50);
                    rendered = canvas->isPageRendered(1);
                }
                CHECK(rendered, "the page that scrolled into view renders on demand");
            }
            scroll->verticalScrollBar()->setValue(0);
            QTest::qWait(60);
            CHECK(editor.currentPageIndex() == 0, "scrolling back up makes page 1 current again");
        }
        CHECK(editor.goToPage(1), "goToPage(1) succeeds");
        QTest::qWait(80);
        CHECK(editor.currentPageIndex() == 1, "goToPage updates the current page");
        if (scroll)
            CHECK(scroll->verticalScrollBar()->value() > 50, "goToPage scrolls to the page");
        CHECK(editor.goToPage(0), "goToPage(0) succeeds");
        QTest::qWait(80);
        CHECK(editor.currentPageIndex() == 0, "goToPage(0) returns to page 1");
    }

    // ---- All toolbar buttons are 36 px icon-only buttons --------------------
    {
        int toolButtonsChecked = 0;
        bool allIconOnly = true;
        bool allSized = true;
        bool allHaveIconAndTip = true;
        for (QToolButton *b : editor.findChildren<QToolButton *>()) {
            if (b->property("pdfrole").toString() != QStringLiteral("tool"))
                continue;
            ++toolButtonsChecked;
            if (b->toolButtonStyle() != Qt::ToolButtonIconOnly || !b->text().isEmpty())
                allIconOnly = false;
            if (b->width() != 36 || b->height() != 36)
                allSized = false;
            if (b->icon().isNull() || b->toolTip().isEmpty())
                allHaveIconAndTip = false;
        }
        CHECK(toolButtonsChecked >= 20, "the PDF toolbars have their icon buttons");
        CHECK(allIconOnly, "every PDF toolbar button is icon-only (no text)");
        CHECK(allSized, "every PDF toolbar button is 36 by 36 pixels");
        CHECK(allHaveIconAndTip, "every PDF toolbar button has an icon and a tooltip");

        // The top row shares one line, 10 px below the top of the widget.
        bool rowAligns = true;
        int topButtons = 0;
        for (const char *name : {"pdfOpenButton", "pdfSaveButton", "pdfSaveAsButton", "pdfUndoButton",
                                 "pdfRedoButton", "pdfFitButton", "pdfTwoPageButton",
                                 "pdfThumbToggleButton"}) {
            QToolButton *b = buttonByName(&editor, QString::fromLatin1(name));
            if (!b)
                continue;
            ++topButtons;
            const int top = b->mapTo(&editor, QPoint(0, 0)).y();
            const int top1 = buttonByName(&editor, QStringLiteral("pdfOpenButton"))->mapTo(&editor, QPoint(0, 0)).y();
            if (std::abs(top - top1) > 1)
                rowAligns = false;
        }
        CHECK(topButtons >= 8, "named PDF buttons exist");
        CHECK(rowAligns, "the PDF toolbar buttons share one top line");
        {
            bool bigIcons = true;
            for (QToolButton *b : editor.findChildren<QToolButton *>()) {
                if (b->property("pdfrole").toString() != QStringLiteral("tool"))
                    continue;
                if (b->iconSize().width() < 26 || b->iconSize().height() < 26)
                    bigIcons = false;
            }
            CHECK(bigIcons, "every PDF toolbar icon is at least 26 by 26 pixels");
        }
        if (QToolButton *open = buttonByName(&editor, QStringLiteral("pdfOpenButton"))) {
            const int top = open->mapTo(&editor, QPoint(0, 0)).y();
            CHECK(top >= 10 && top <= 12, "the toolbar row starts 10 px below the window top");
        }

        // Two-page toggle.
        QToolButton *two = buttonByName(&editor, QStringLiteral("pdfTwoPageButton"));
        CHECK(two != nullptr && two->isCheckable() && !two->isChecked(),
              "two-page toggle exists, is checkable and starts off");
        if (two) {
            QTest::mouseClick(two, Qt::LeftButton);
            QTest::qWait(120);
            CHECK(editor.isTwoPageMode() && canvas->isTwoPage(), "clicking the toggle turns two-page mode on");
            const QRectF a = canvas->pageRectFor(0);
            const QRectF b = canvas->pageRectFor(1);
            CHECK(std::abs(a.top() - b.top()) < 1.5, "two-page mode puts pages 1 and 2 on the same row");
            CHECK(b.left() > a.right(), "in two-page mode page 2 is right of page 1");
            auto *scroll = editor.findChild<QScrollArea *>(QStringLiteral("pdfScroll"));
            if (scroll) {
                const int viewW = scroll->viewport()->width();
                CHECK(a.left() >= 0 && b.right() <= viewW + 1,
                      "two-page fit shows both pages inside the view");
            }
            bool labelOk = false;
            for (QLabel *label : editor.findChildren<QLabel *>()) {
                if (label->text().contains(QStringLiteral("1–2 / 2")))
                    labelOk = true;
            }
            CHECK(labelOk, "page label shows the visible pair (1–2 / 2)");
            bool bothRendered = false;
            for (int i = 0; i < 100 && !bothRendered; ++i) {
                QTest::qWait(50);
                bothRendered = canvas->isPageRendered(0) && canvas->isPageRendered(1);
            }
            CHECK(bothRendered, "both pages of a two-page row render side by side");
            editor.grab().save(outDir + QStringLiteral("/ui_twopage.png"));
            QTest::mouseClick(two, Qt::LeftButton);
            QTest::qWait(120);
            CHECK(!editor.isTwoPageMode() && !canvas->isTwoPage(), "clicking the toggle again returns to single-page view");
            CHECK(canvas->pageRectFor(1).top() > canvas->pageRectFor(0).bottom(),
                  "single-page view stacks pages vertically again");
        }
    }

    // ---- Draw a text-snapped highlight with real mouse events -------------

    auto pageToCanvas = [canvas](double x, double y) {
        return canvas->mapPageToWidget(0, QPointF(x, y)).toPoint();
    };
    // QPdfWriter starts drawing inside its 20 mm margins: the first body line
    // sits at about (112, 156) in page points.
    const QPoint dragStart = pageToCanvas(100, 140);
    const QPoint dragMid = pageToCanvas(260, 150);
    const QPoint dragEnd = pageToCanvas(430, 168);
    QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, dragStart);
    QTest::mouseMove(canvas, dragMid, 10);
    QTest::mouseMove(canvas, dragEnd, 10);
    QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier, dragEnd);
    QTest::qWait(120);

    QJsonObject side = readSidecar(sample);
    QJsonArray anns = side.value(QStringLiteral("annotations")).toArray();
    CHECK(anns.size() == 1, "dragging with High adds one annotation");
    if (!anns.isEmpty()) {
        const QJsonObject a = anns[0].toObject();
        CHECK(a.value(QStringLiteral("type")).toString() == QStringLiteral("highlight"), "annotation is highlight");
        CHECK(a.value(QStringLiteral("quads")).toArray().size() >= 1, "highlight snapped to text quads");
    }
    editor.grab().save(outDir + QStringLiteral("/ui_highlight.png"));

    // ---- Ink stroke with the black pen ------------------------------------
    const int penIdx = tray ? tray->penIndex(PenTray::Kind::Pen) : -1;
    CHECK(penIdx >= 0, "pen tray has an ink pen");
    clickPen(&editor, penIdx);
    QTest::qWait(50);
    CHECK(tray && tray->activeIndex() == penIdx, "clicking the pen makes it the active pen");
    const QPoint inkStart = pageToCanvas(90, 300);
    const QPoint inkMid = pageToCanvas(160, 270);
    const QPoint inkEnd = pageToCanvas(240, 310);
    QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, inkStart);
    QTest::mouseMove(canvas, inkMid, 8);
    QTest::mouseMove(canvas, inkEnd, 8);
    QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier, inkEnd);
    QTest::qWait(80);
    side = readSidecar(sample);
    anns = side.value(QStringLiteral("annotations")).toArray();
    CHECK(anns.size() == 2, "ink drag adds a second annotation");
    if (anns.size() >= 2)
        CHECK(anns[1].toObject().value(QStringLiteral("type")).toString() == QStringLiteral("ink"),
              "second annotation is ink");

    // ---- A second ink stroke, rubbed out again with the eraser ------------
    const QPoint ink2Start = pageToCanvas(90, 380);
    const QPoint ink2Mid = pageToCanvas(150, 372);
    const QPoint ink2End = pageToCanvas(210, 384);
    QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, ink2Start);
    QTest::mouseMove(canvas, ink2Mid, 8);
    QTest::mouseMove(canvas, ink2End, 8);
    QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier, ink2End);
    QTest::qWait(80);
    CHECK(readSidecar(sample).value(QStringLiteral("annotations")).toArray().size() == 3,
          "third stroke is a second ink annotation");
    const int eraseIdx = tray ? tray->penIndex(PenTray::Kind::Eraser) : -1;
    CHECK(eraseIdx >= 0, "pen tray has an eraser");
    clickPen(&editor, eraseIdx);
    QTest::qWait(40);
    QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, ink2Start);
    QTest::mouseMove(canvas, ink2Mid, 8);
    QTest::mouseMove(canvas, ink2End, 8);
    QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier, ink2End);
    QTest::qWait(80);
    side = readSidecar(sample);
    anns = side.value(QStringLiteral("annotations")).toArray();
    CHECK(anns.size() == 2, "eraser drag rubs out the ink stroke under it");
    if (anns.size() >= 2)
        CHECK(anns[1].toObject().value(QStringLiteral("type")).toString() == QStringLiteral("ink"),
              "eraser keeps the other stroke and the highlight");
    QToolButton *undoErase = buttonByName(&editor, QStringLiteral("pdfUndoButton"));
    if (undoErase)
        QTest::mouseClick(undoErase, Qt::LeftButton);
    QTest::qWait(80);
    CHECK(readSidecar(sample).value(QStringLiteral("annotations")).toArray().size() == 3,
          "one undo brings the erased stroke back");
    QToolButton *redoErase = buttonByName(&editor, QStringLiteral("pdfRedoButton"));
    if (redoErase)
        QTest::mouseClick(redoErase, Qt::LeftButton);
    QTest::qWait(80);
    CHECK(readSidecar(sample).value(QStringLiteral("annotations")).toArray().size() == 2,
          "redo erases the stroke again");

    // ---- Select + move + undo + redo --------------------------------------
    QToolButton *sel = toolButton(&editor, PdfPageCanvas::Tool::Select);
    CHECK(sel != nullptr, "Select tool button exists");
    if (sel)
        QTest::mouseClick(sel, Qt::LeftButton);
    QTest::qWait(40);
    side = readSidecar(sample);
    anns = side.value(QStringLiteral("annotations")).toArray();
    const QJsonArray inkBefore = anns.at(1).toObject()
            .value(QStringLiteral("strokes")).toArray().first().toArray().first().toArray();
    const double beforeX = inkBefore.at(0).toDouble();
    const double beforeY = inkBefore.at(1).toDouble();
    // Click the ink stroke (Select cleared the automatic selection), then drag it.
    const QPoint moveStart = inkMid;
    const QPoint moveEnd = inkMid + QPoint(30, 40);
    QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, moveStart);
    QTest::mouseMove(canvas, moveStart + QPoint(12, 16), 8);
    QTest::mouseMove(canvas, moveEnd, 8);
    QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier, moveEnd);
    QTest::qWait(80);
    side = readSidecar(sample);
    anns = side.value(QStringLiteral("annotations")).toArray();
    CHECK(anns.size() == 2, "move did not add an annotation");
    const QJsonArray inkAfter = anns.at(1).toObject()
            .value(QStringLiteral("strokes")).toArray().first().toArray().first().toArray();
    const double movedX = inkAfter.at(0).toDouble();
    const double movedY = inkAfter.at(1).toDouble();
    CHECK(movedX > beforeX + 10.0 && movedY > beforeY + 10.0,
          "select tool drags the ink annotation");
    QToolButton *undo = buttonByName(&editor, QStringLiteral("pdfUndoButton"));
    CHECK(undo && undo->isEnabled(), "Undo is enabled after edits");
    if (undo)
        QTest::mouseClick(undo, Qt::LeftButton);
    QTest::qWait(80);
    side = readSidecar(sample);
    {
        const QJsonArray restored = side.value(QStringLiteral("annotations")).toArray().at(1).toObject()
                .value(QStringLiteral("strokes")).toArray().first().toArray().first().toArray();
        CHECK(std::abs(restored.at(0).toDouble() - beforeX) < 0.01
                      && std::abs(restored.at(1).toDouble() - beforeY) < 0.01,
              "undo restores the moved ink position");
    }
    QToolButton *redo = buttonByName(&editor, QStringLiteral("pdfRedoButton"));
    CHECK(redo && redo->isEnabled(), "Redo is enabled after undo");
    if (redo)
        QTest::mouseClick(redo, Qt::LeftButton);
    QTest::qWait(80);
    side = readSidecar(sample);
    {
        const QJsonArray redone = side.value(QStringLiteral("annotations")).toArray().at(1).toObject()
                .value(QStringLiteral("strokes")).toArray().first().toArray().first().toArray();
        CHECK(std::abs(redone.at(0).toDouble() - movedX) < 0.01,
              "redo restores the moved ink position");
    }

    // ---- Document-wide search ---------------------------------------------
    QLineEdit *search = editor.findChild<QLineEdit *>(QStringLiteral("pdfSearch"));
    CHECK(search != nullptr, "search field found");
    if (search) {
        search->setFocus();
        search->setText(QStringLiteral("Calculus"));
        QTest::keyClick(search, Qt::Key_Return);
        QTest::qWait(100);
        bool infoFound = false;
        for (QLabel *label : editor.findChildren<QLabel *>()) {
            if (label->text().contains(QStringLiteral("1 on 1 page")))
                infoFound = true;
        }
        CHECK(infoFound, "search reports matches on one page");
        QTest::keyClick(search, Qt::Key_Return);
        QTest::qWait(60);
    }
    editor.grab().save(outDir + QStringLiteral("/ui_search.png"));

    // ---- Rotate page (Pages menu) -----------------------------------------
    QAction *rotate = editor.findChild<QAction *>(QStringLiteral("pdfActionRotate"));
    CHECK(rotate != nullptr, "Rotate page action exists in the Pages menu");
    if (rotate)
        rotate->trigger();
    QTest::qWait(160);
    side = readSidecar(sample);
    const QJsonArray sidePages = side.value(QStringLiteral("pages")).toArray();
    CHECK(!sidePages.isEmpty() && sidePages[0].toObject().value(QStringLiteral("rotation")).toInt() == 90,
          "rotate button stores 90 degrees in sidecar");
    editor.grab().save(outDir + QStringLiteral("/ui_rotated.png"));
    if (rotate) {
        // Three more quarter turns bring the page back for the pixel checks below.
        rotate->trigger();
        rotate->trigger();
        rotate->trigger();
    }
    QTest::qWait(160);
    CHECK(readSidecar(sample).value(QStringLiteral("pages")).toArray()[0].toObject()
          .value(QStringLiteral("rotation")).toInt() == 0,
          "four rotations return the page to 0 degrees");

    // ---- Page operations + undo/redo --------------------------------------
    QAction *delPage = editor.findChild<QAction *>(QStringLiteral("pdfActionDeletePage"));
    CHECK(delPage != nullptr, "Delete page action exists in the Pages menu");
    if (delPage)
        delPage->trigger();
    QTest::qWait(140);
    CHECK(readSidecar(sample).value(QStringLiteral("pages")).toArray().size() == 1,
          "delete page leaves one page");
    undo = buttonByName(&editor, QStringLiteral("pdfUndoButton"));
    if (undo)
        QTest::mouseClick(undo, Qt::LeftButton);
    QTest::qWait(140);
    CHECK(readSidecar(sample).value(QStringLiteral("pages")).toArray().size() == 2,
          "undo restores deleted page");
    redo = buttonByName(&editor, QStringLiteral("pdfRedoButton"));
    if (redo)
        QTest::mouseClick(redo, Qt::LeftButton);
    QTest::qWait(140);
    CHECK(readSidecar(sample).value(QStringLiteral("pages")).toArray().size() == 1,
          "redo deletes the page again");
    if (undo)
        QTest::mouseClick(undo, Qt::LeftButton);
    QTest::qWait(140);

    // ---- Sidebar toggle ---------------------------------------------------
    QToolButton *pagesToggle = editor.findChild<QToolButton *>(QStringLiteral("pdfThumbToggleButton"));
    CHECK(pagesToggle != nullptr, "thumbnail toggle button exists");
    if (pagesToggle)
        QTest::mouseClick(pagesToggle, Qt::LeftButton);
    QTest::qWait(60);
    CHECK(!editor.isThumbnailSidebarVisible(), "Pages button hides thumbnails");
    if (pagesToggle)
        QTest::mouseClick(pagesToggle, Qt::LeftButton);
    QTest::qWait(60);
    CHECK(editor.isThumbnailSidebarVisible(), "Pages button shows thumbnails again");

    // ---- Save, backup, qpdf validation, text extraction -------------------
    CHECK(editor.save(), "save() succeeds via toolbar API");
    QTest::qWait(100);
    CHECK(QFileInfo::exists(sample + QStringLiteral(".bak")), "first overwrite keeps a .bak copy");
    CHECK(!QFileInfo::exists(sample + QStringLiteral(".cfstudy.json")),
          "save removes the sidecar because the annotations now live in the PDF");
    CHECK(runTool(QStringLiteral("qpdf"), {QStringLiteral("--check"), sample}), "saved PDF passes qpdf --check");
    {
        QProcess p;
        p.start(QStringLiteral("pdftotext"), {QStringLiteral("-layout"), sample, QStringLiteral("-")});
        p.waitForFinished(30000);
        const QString text = QString::fromLocal8Bit(p.readAllStandardOutput());
        CHECK(text.contains(QStringLiteral("derivative of x^2")), "saved PDF still extracts highlighted text");
        CHECK(text.contains(QStringLiteral("Integrals and areas")), "saved PDF has page 2");
    }
    CHECK(editor.exportCopy(outDir + QStringLiteral("/ui_export.pdf")), "exportCopy works");
    CHECK(runTool(QStringLiteral("pdftoppm"), {QStringLiteral("-png"), QStringLiteral("-r"), QStringLiteral("100"),
                                               QStringLiteral("-f"), QStringLiteral("1"), QStringLiteral("-l"),
                                               QStringLiteral("1"), QStringLiteral("-singlefile"),
                                               outDir + QStringLiteral("/ui_export.pdf"),
                                               outDir + QStringLiteral("/ui_saved_page")}),
          "saved PDF renders to PNG");
    CHECK(QFileInfo::exists(outDir + QStringLiteral("/ui_saved_page.png")), "saved page PNG exists");

    // ---- The saved PDF itself shows the highlight and the ink ---------------
    // Compare the saved page with the untouched .bak copy pixel by pixel.
    CHECK(runTool(QStringLiteral("pdftoppm"), {QStringLiteral("-png"), QStringLiteral("-r"), QStringLiteral("100"),
                                               QStringLiteral("-f"), QStringLiteral("1"), QStringLiteral("-l"),
                                               QStringLiteral("1"), QStringLiteral("-singlefile"),
                                               sample + QStringLiteral(".bak"),
                                               outDir + QStringLiteral("/ui_orig_page")}),
          "original copy renders to PNG");
    {
        const QImage savedPage(outDir + QStringLiteral("/ui_saved_page.png"));
        const QImage origPage(outDir + QStringLiteral("/ui_orig_page.png"));
        CHECK(!savedPage.isNull() && !origPage.isNull(), "saved and original page images load");
        auto isYellow = [](const QColor &c) { return c.red() > 225 && c.green() > 200 && c.blue() < 215 && (c.red() - c.blue()) > 30; };
        int yellowSaved = 0;
        int yellowOrig = 0;
        int inkAdded = 0;
        CHECK(savedPage.size() == origPage.size(), "saved and original page have the same pixel size");
        if (savedPage.size() == origPage.size()) {
            for (int y = 0; y < savedPage.height(); ++y) {
                for (int x = 0; x < savedPage.width(); ++x) {
                    const QColor s = savedPage.pixelColor(x, y);
                    const QColor o = origPage.pixelColor(x, y);
                    if (isYellow(s))
                        ++yellowSaved;
                    if (isYellow(o))
                        ++yellowOrig;
                    if (s.red() < 90 && s.green() < 90 && s.blue() < 100
                        && o.red() > 230 && o.green() > 230 && o.blue() > 230)
                        ++inkAdded;
                }
            }
        }
        CHECK(yellowSaved > 200 && yellowOrig == 0, "saved PDF bakes in the yellow highlight");
        CHECK(inkAdded > 40, "saved PDF bakes in the ink stroke");
    }

    // ---- Close/reopen: nothing is applied a second time --------------------
    CHECK(editor.openPdf(sample), "reopen the saved PDF");
    QTest::qWait(160);
    CHECK(!QFileInfo::exists(sample + QStringLiteral(".cfstudy.json")),
          "reopening a saved PDF has no sidecar to apply twice");
    CHECK(editor.maybeSaveAnnotations(), "maybeSaveAnnotations returns true");
    CHECK(!QFileInfo::exists(sample + QStringLiteral(".cfstudy.json")),
          "leaving an unedited saved PDF writes no sidecar");

    // ---- Edit after save, save again: only the new edit is added -----------
    clickPen(&editor, penIdx);
    QTest::qWait(40);
    {
        // The reopened page can have a different zoom, so use the page centre.
        const QPoint mid = canvas->pageRectFor(editor.currentPageIndex()).center().toPoint();
        const QPoint a = mid - QPoint(40, 0);
        const QPoint b = mid + QPoint(40, 0);
        QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, a);
        QTest::mouseMove(canvas, b, 8);
        QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier, b);
        QTest::qWait(80);
    }
    side = readSidecar(sample);
    CHECK(side.value(QStringLiteral("annotations")).toArray().size() == 1,
          "an edit after reopening is tracked in a fresh sidecar");
    CHECK(editor.save(), "second save succeeds");
    QTest::qWait(80);
    CHECK(!QFileInfo::exists(sample + QStringLiteral(".cfstudy.json")), "second save clears the sidecar again");
    CHECK(runTool(QStringLiteral("qpdf"), {QStringLiteral("--check"), sample}),
          "PDF saved twice still passes qpdf --check");
    {
        QProcess p;
        p.start(QStringLiteral("pdftotext"), {QStringLiteral("-layout"), sample, QStringLiteral("-")});
        p.waitForFinished(30000);
        const QString text = QString::fromLocal8Bit(p.readAllStandardOutput());
        CHECK(text.contains(QStringLiteral("derivative of x^2")), "text is intact after the second save");
    }

    // ---- Signature dialog captures a signature -----------------------------
    {
        SignatureDialog dialog;
        dialog.show();
        QTest::qWait(60);
        SignaturePad *pad = dialog.findChild<SignaturePad *>();
        CHECK(pad != nullptr, "signature pad exists");
        if (pad) {
            QTest::mousePress(pad, Qt::LeftButton, Qt::NoModifier, QPoint(60, 110));
            QTest::mouseMove(pad, QPoint(120, 70), 8);
            QTest::mouseMove(pad, QPoint(190, 125), 8);
            QTest::mouseMove(pad, QPoint(280, 80), 8);
            QTest::mouseRelease(pad, Qt::LeftButton, Qt::NoModifier, QPoint(280, 80));
            QTest::qWait(40);
            CHECK(!pad->isEmpty(), "signature pad records strokes");
            dialog.accept();
            CHECK(!dialog.isEmpty(), "signature dialog normalizes the strokes");
            CHECK(dialog.result() == QDialog::Accepted, "signature dialog accepts a drawing");
        }
    }

    // ---- Touchpad scrolling is faster; Ctrl+wheel still zooms ----------------
    {
        auto *scroll = editor.findChild<QScrollArea *>(QStringLiteral("pdfScroll"));
        CHECK(scroll != nullptr, "scroll area still exists for the wheel check");
        if (scroll) {
            scroll->verticalScrollBar()->setValue(0);
            QTest::qWait(40);
            const int before = scroll->verticalScrollBar()->value();
            // A precision touchpad delta of 20 px scrolls 55 px (2.75x).
            QWheelEvent touchpad(QPointF(60, 60), scroll->viewport()->mapToGlobal(QPointF(60, 60)), QPoint(0, -20),
                                 QPoint(), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(scroll->viewport(), &touchpad);
            QTest::qWait(40);
            const int afterTouch = scroll->verticalScrollBar()->value();
            CHECK(afterTouch - before >= 50 && afterTouch - before <= 60,
                  "a 20 px touchpad scroll moves the page about 55 px");
            const double zoomBefore = canvas->zoom();
            QWheelEvent zoomWheel(QPointF(60, 60), canvas->mapToGlobal(QPointF(60, 60)), QPoint(), QPoint(0, 120),
                                  Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(canvas, &zoomWheel);
            QTest::qWait(40);
            CHECK(canvas->zoom() > zoomBefore * 1.05, "Ctrl+wheel over the page still zooms in");
        }
    }

    // ---- Two-finger pinch zoom (native zoom gesture, as Wayland sends it) ---
    {
        auto *scroll = editor.findChild<QScrollArea *>(QStringLiteral("pdfScroll"));
        if (scroll && canvas) {
            const QRectF page0 = canvas->pageRectFor(0);
            scroll->verticalScrollBar()->setValue(int(page0.top() + page0.height() * 0.35));
            QTest::qWait(60);
            const QPointF viewportAnchor(60.0, 260.0);
            const double canvasY = scroll->verticalScrollBar()->value() + viewportAnchor.y();
            const double fyBefore = (canvasY - page0.top()) / page0.height();
            const double z0 = canvas->zoom();
            const QPoint globalAnchor = scroll->viewport()->mapToGlobal(viewportAnchor.toPoint());
            QNativeGestureEvent pinch(Qt::ZoomNativeGesture, QPointingDevice::primaryPointingDevice(), 2,
                                      QPointF(canvas->mapFromGlobal(globalAnchor)), QPointF(globalAnchor),
                                      QPointF(globalAnchor), 0.12, QPointF());
            QApplication::sendEvent(canvas, &pinch);
            QTest::qWait(80);
            CHECK(canvas->zoom() > z0 * 1.05, "a pinch gesture zooms the page in");
            const QRectF newPage0 = canvas->pageRectFor(0);
            const double newCanvasY = scroll->verticalScrollBar()->value() + viewportAnchor.y();
            const double fyAfter = (newCanvasY - newPage0.top()) / newPage0.height();
            CHECK(std::abs(fyAfter - fyBefore) < 0.03, "the page point under the fingers stays in place while pinching");
            // Pinching back in zooms out again.
            const double z1 = canvas->zoom();
            QNativeGestureEvent pinchBack(Qt::ZoomNativeGesture, QPointingDevice::primaryPointingDevice(), 2,
                                          QPointF(canvas->mapFromGlobal(globalAnchor)), QPointF(globalAnchor),
                                          QPointF(globalAnchor), -0.10, QPointF());
            QApplication::sendEvent(canvas, &pinchBack);
            QTest::qWait(80);
            CHECK(canvas->zoom() < z1 * 0.98, "pinching in zooms the page out");
        }
    }

    // ---- Invalid open is rejected -----------------------------------------
    CHECK(!editor.openPdf(outDir + QStringLiteral("/missing.pdf")), "openPdf rejects a missing file");
    CHECK(editor.hasDocument(), "failed open keeps the current document");

    std::cout << (g_failures == 0 ? "ALL PDF UI TESTS PASSED" : "PDF UI TESTS FAILED")
              << " (failures=" << g_failures << ")\n";
    return g_failures == 0 ? 0 : 1;
}
