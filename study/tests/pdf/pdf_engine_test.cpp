#include "sample_pdf.h"

#include "PdfDocumentModel.h"
#include "PdfExporter.h"

#include <QDir>
#include <QGuiApplication>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStringList>
#include <QTextStream>

#include <cmath>
#include <iostream>

#include <poppler-qt6.h>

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

bool runTool(const QString &program, const QStringList &args, QString *out = nullptr)
{
    QProcess p;
    p.start(program, args);
    if (!p.waitForFinished(60000))
        return false;
    if (out)
        *out = QString::fromLocal8Bit(p.readAllStandardOutput());
    if (p.exitCode() != 0) {
        std::cerr << "tool failed: " << program.toStdString() << " " << args.join(' ').toStdString()
                  << "\nstderr: " << p.readAllStandardError().toStdString() << "\n";
        return false;
    }
    return true;
}

PdfAnnotation makeAnn(PdfAnnotationType type, QColor color)
{
    PdfAnnotation a;
    a.type = type;
    a.color = color;
    return a;
}

} // namespace

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    const QString outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QStringLiteral("/out");
    QDir().mkpath(outDir);
    const QString sample = outDir + QStringLiteral("/sample.pdf");
    const QString extra = outDir + QStringLiteral("/extra.pdf");
    CHECK(makeSamplePdf(sample, true), "sample two-page PDF created");
    CHECK(makeSamplePdf(extra, false), "sample one-page PDF created");

    // ---- Load and sidecar round trip --------------------------------------
    PdfDocumentModel model;
    QString error;
    CHECK(model.loadPdfBase(sample, &error), "load sample PDF");
    CHECK(model.pages().size() == 2, "sample has two pages");
    const double pageW = model.pages()[0].baseSize.width();
    const double pageH = model.pages()[0].baseSize.height();
    CHECK(std::abs(pageW - 595.28) < 4.0 && std::abs(pageH - 841.89) < 4.0,
          "A4 page size loaded in points");

    // Programmatic annotation on every supported type.
    const int page1 = model.pages()[0].id;
    {
        auto a = makeAnn(PdfAnnotationType::Highlight, QColor(QStringLiteral("#FFE066")));
        a.pageId = page1;
        a.rect = QRectF(50, 70, 330, 42);
        a.quads = {QRectF(52, 72, 300, 20), QRectF(52, 96, 200, 16)};
        a.id = model.nextAnnotationId++;
        model.annotationsRef().push_back(a);
    }
    {
        auto a = makeAnn(PdfAnnotationType::Underline, QColor(QStringLiteral("#2F7CF6")));
        a.pageId = page1;
        a.rect = QRectF(52, 105, 240, 14);
        a.quads = {QRectF(52, 106, 240, 14)};
        a.width = 1.4;
        a.id = model.nextAnnotationId++;
        model.annotationsRef().push_back(a);
    }
    {
        auto a = makeAnn(PdfAnnotationType::Strikeout, QColor(QStringLiteral("#D9534F")));
        a.pageId = page1;
        a.rect = QRectF(52, 128, 200, 14);
        a.quads = {QRectF(52, 129, 200, 14)};
        a.width = 1.2;
        a.id = model.nextAnnotationId++;
        model.annotationsRef().push_back(a);
    }
    {
        auto a = makeAnn(PdfAnnotationType::Note, QColor(QStringLiteral("#FFE066")));
        a.pageId = page1;
        a.rect = QRectF(350, 250, 150, 66);
        a.text = QStringLiteral("Check the domain before dividing by zero.");
        a.fontSize = 10.5;
        a.id = model.nextAnnotationId++;
        model.annotationsRef().push_back(a);
    }
    {
        auto a = makeAnn(PdfAnnotationType::TextBox, QColor(QStringLiteral("#1B1F2A")));
        a.pageId = page1;
        a.rect = QRectF(350, 120, 150, 28);
        a.text = QStringLiteral("Name: Berk");
        a.fontSize = 11;
        a.id = model.nextAnnotationId++;
        model.annotationsRef().push_back(a);
    }
    {
        auto a = makeAnn(PdfAnnotationType::Ink, QColor(QStringLiteral("#2F7CF6")));
        a.pageId = page1;
        a.width = 2.0;
        a.strokes = {QVector<QPointF> {{70, 300}, {95, 280}, {120, 305}, {150, 285}},
                     QVector<QPointF> {{160, 295}, {190, 290}}};
        a.points = a.strokes[0];
        a.rect = QRectF(70, 280, 120, 25);
        a.id = model.nextAnnotationId++;
        model.annotationsRef().push_back(a);
    }
    {
        auto a = makeAnn(PdfAnnotationType::Rectangle, QColor(QStringLiteral("#2E9E6B")));
        a.pageId = page1;
        a.rect = QRectF(360, 340, 140, 70);
        a.width = 1.8;
        a.id = model.nextAnnotationId++;
        model.annotationsRef().push_back(a);
    }
    {
        auto a = makeAnn(PdfAnnotationType::Ellipse, QColor(QStringLiteral("#D9534F")));
        a.pageId = page1;
        a.rect = QRectF(360, 430, 120, 80);
        a.width = 1.8;
        a.id = model.nextAnnotationId++;
        model.annotationsRef().push_back(a);
    }
    {
        auto a = makeAnn(PdfAnnotationType::Signature, QColor(QStringLiteral("#1B1F2A")));
        a.pageId = page1;
        a.rect = QRectF(360, 540, 160, 56);
        a.width = 1.8;
        a.strokes = {QVector<QPointF> {{0.0, 0.7}, {0.2, 0.2}, {0.35, 0.85}, {0.5, 0.3}, {0.75, 0.65}, {1.0, 0.4}},
                     QVector<QPointF> {{0.1, 0.9}, {0.85, 0.85}}};
        a.id = model.nextAnnotationId++;
        model.annotationsRef().push_back(a);
    }
    CHECK(model.annotations().size() == 9, "nine annotation types added");
    CHECK(model.saveSidecar(), "sidecar JSON written");
    CHECK(QFile::exists(sample + QStringLiteral(".cfstudy.json")), "sidecar file exists");

    PdfDocumentModel reopened;
    CHECK(reopened.loadPdfBase(sample, &error), "reload sample base for sidecar restore");
    CHECK(reopened.loadSidecar(), "sidecar loaded");
    CHECK(reopened.pages().size() == 2, "sidecar restored pages");
    CHECK(reopened.annotations().size() == 9, "sidecar restored nine annotations");
    bool highlightFound = false;
    for (const PdfAnnotation &a : reopened.annotations()) {
        if (a.type == PdfAnnotationType::Highlight) {
            highlightFound = a.quads.size() == 2 && a.rect.width() > 250;
        }
    }
    CHECK(highlightFound, "highlight quads survive sidecar round trip");

    // ---- Export with underlay + overlay -----------------------------------
    const QString annotated = outDir + QStringLiteral("/annotated.pdf");
    CHECK(PdfExporter::exportDocument(model, annotated, &error), "export annotated PDF");
    CHECK(QFileInfo(annotated).size() > 1000, "annotated PDF has content");
    QString ignored;
    CHECK(runTool(QStringLiteral("qpdf"), {QStringLiteral("--check"), annotated}, &ignored),
          "qpdf --check passes on annotated PDF");

    QString text;
    CHECK(runTool(QStringLiteral("pdftotext"), {QStringLiteral("-layout"), annotated, QStringLiteral("-")}, &text),
          "pdftotext reads annotated PDF");
    CHECK(text.contains(QStringLiteral("derivative of x^2")), "text under highlight is still extractable");
    CHECK(text.contains(QStringLiteral("Integrals and areas")), "page 2 text is present");
    CHECK(text.contains(QStringLiteral("Name: Berk")), "text box text exported");
    CHECK(text.contains(QStringLiteral("Check the domain")), "sticky note text exported");

    // The highlight must live in an underlay stream placed before the page content.
    // qpdf --qdf shows the merged content stream: the highlight alpha colour operator
    // appears before the original text-showing operator of the highlighted line.
    const QString qdf = outDir + QStringLiteral("/annotated.qdf.pdf");
    CHECK(runTool(QStringLiteral("qpdf"),
                  {QStringLiteral("--qdf"), QStringLiteral("--object-streams=disable"), annotated, qdf}),
          "qpdf can unpack annotated PDF for stream inspection");
    QFile qdfFile(qdf);
    CHECK(qdfFile.open(QIODevice::ReadOnly), "unpacked PDF readable");
    const QByteArray qdfBytes = qdfFile.readAll();
    // QPdfWriter subset-encodes text, so the plain words are not in the stream.
    // Cairo writes the highlight as a Form XObject with /ca 0.46, and qpdf
    // underlay puts that form before the original page content. The page's own
    // content stream starts with the underlay form invocation and later draws
    // the font text with BT/Tf/Tj.
    const int underlayAlpha = qdfBytes.indexOf("/ca 0.46");
    CHECK(underlayAlpha > 0, "transparent highlight alpha (/ca 0.46) is present");
    const int formStream = qdfBytes.indexOf("stream\n1 0 0 -1 0 842 cm\nq\n1 0.878431 0.4 rg /a0 gs");
    CHECK(formStream > 0, "highlight underlay form draws the yellow quad in page space");
    // qpdf merges the page into three Form XObjects in this order:
    // Fx1 = underlay (highlights), Fx0 = original page content, Fx2 = overlay.
    const int page1Content = qdfBytes.indexOf("%% Contents for page 1");
    CHECK(page1Content > 0, "page 1 content section found in unpacked PDF");
    if (page1Content > 0) {
        const int fx1 = qdfBytes.indexOf("/Fx1 Do", page1Content);
        const int fx0 = qdfBytes.indexOf("/Fx0 Do", page1Content);
        const int fx2 = qdfBytes.indexOf("/Fx2 Do", page1Content);
        CHECK(fx1 > 0 && fx0 > 0 && fx2 > 0, "page 1 invokes underlay, page and overlay forms");
        CHECK(fx1 > 0 && fx0 > 0 && fx1 < fx0 && fx0 < fx2,
              "underlay form is drawn before the page (highlight below text), overlay after");
    }

    const QString rendered = outDir + QStringLiteral("/annotated");
    CHECK(runTool(QStringLiteral("pdftoppm"), {QStringLiteral("-png"), QStringLiteral("-r"), QStringLiteral("110"),
                                               QStringLiteral("-f"), QStringLiteral("1"), QStringLiteral("-l"),
                                               QStringLiteral("1"), QStringLiteral("-singlefile"), annotated, rendered}),
          "annotated PDF renders with pdftoppm");
    CHECK(QFile::exists(rendered + QStringLiteral(".png")), "rendered annotated PNG exists");

    // ---- Partially covered drag simulation via model text-free fallback --
    // ---- Rotation transforms annotations and exports correctly ------------
    PdfDocumentModel rotated = model;
    const QRectF beforeHighlight = rotated.annotations()[0].rect;
    rotated.rotatePageClockwise(0);
    CHECK(rotated.pages()[0].rotation == 90, "page rotation stored as 90 degrees");
    const QSizeF newSize = rotated.displayedSize(rotated.pages()[0]);
    CHECK(std::abs(newSize.width() - pageH) < 0.1 && std::abs(newSize.height() - pageW) < 0.1,
          "displayed size swaps after rotation");
    const QRectF afterHighlight = rotated.annotations()[0].rect;
    CHECK(std::abs(afterHighlight.x() - (pageH - beforeHighlight.y() - beforeHighlight.height())) < 0.01
                  && std::abs(afterHighlight.y() - beforeHighlight.x()) < 0.01
                  && std::abs(afterHighlight.width() - beforeHighlight.height()) < 0.01
                  && std::abs(afterHighlight.height() - beforeHighlight.width()) < 0.01,
          "highlight rect rotates clockwise with the page");

    const QString rotatedPdf = outDir + QStringLiteral("/rotated.pdf");
    CHECK(PdfExporter::exportDocument(rotated, rotatedPdf, &error), "export rotated annotated PDF");
    CHECK(runTool(QStringLiteral("qpdf"), {QStringLiteral("--check"), rotatedPdf}, &ignored),
          "qpdf --check passes on rotated PDF");
    {
        std::unique_ptr<Poppler::Document> doc = Poppler::Document::load(rotatedPdf);
        CHECK(doc && doc->numPages() == 2, "rotated PDF opens in Poppler with two pages");
        if (doc) {
            std::unique_ptr<Poppler::Page> p = doc->page(0);
            const QSizeF s = p ? p->pageSizeF() : QSizeF();
            CHECK(std::abs(s.width() - pageH) < 4.0 && std::abs(s.height() - pageW) < 4.0,
                  "exported rotated page is landscape A4 in Poppler");
            if (p) {
                const QImage img = p->renderToImage(72, 72);
                CHECK(!img.isNull() && img.width() > img.height(), "rotated page raster is landscape");
            }
        }
    }
    CHECK(runTool(QStringLiteral("pdftoppm"), {QStringLiteral("-png"), QStringLiteral("-r"), QStringLiteral("100"),
                                               QStringLiteral("-f"), QStringLiteral("1"), QStringLiteral("-l"),
                                               QStringLiteral("1"), QStringLiteral("-singlefile"), rotatedPdf,
                                               outDir + QStringLiteral("/rotated_shot")}),
          "rotated PDF renders");
    CHECK(QFile::exists(outDir + QStringLiteral("/rotated_shot.png")), "rotated screenshot PNG exists");

    // ---- Page operations: insert/merge, reorder, delete, extract ----------
    PdfDocumentModel pages;
    CHECK(pages.loadPdfBase(sample, &error), "load model for page operations");
    CHECK(pages.appendPdf(extra, &error), "insert extra PDF after existing pages");
    CHECK(pages.pages().size() == 3, "inserted PDF adds one page (3 total)");
    std::swap(pages.pagesRef()[0], pages.pagesRef()[2]);
    CHECK(pages.pages()[0].sourcePath.endsWith(QStringLiteral("extra.pdf")), "page reorder works");
    pages.pagesRef().removeAt(0);
    CHECK(pages.pages().size() == 2, "page deletion works");
    CHECK(pages.pages()[0].sourcePath.endsWith(QStringLiteral("sample.pdf"))
                  && pages.pages()[0].sourcePage == 1,
          "first page after delete is original sample page 2");
    const QString reordered = outDir + QStringLiteral("/reordered.pdf");
    CHECK(PdfExporter::exportDocument(pages, reordered, &error), "export reordered/merged/deleted PDF");
    CHECK(runTool(QStringLiteral("qpdf"), {QStringLiteral("--check"), reordered}, &ignored),
          "qpdf --check passes on merged PDF");
    {
        QString firstPageText;
        CHECK(runTool(QStringLiteral("pdftotext"), {QStringLiteral("-f"), QStringLiteral("1"), QStringLiteral("-l"),
                                                     QStringLiteral("1"), reordered, QStringLiteral("-")},
                      &firstPageText),
              "read first page of reordered PDF");
        CHECK(firstPageText.contains(QStringLiteral("Integrals and areas")),
              "reordered first page is original page 2");
    }
    // Subset extract behaves the same way as the widget's Extract button.
    PdfDocumentModel subset = pages;
    subset.pagesRef() = {pages.pages().value(1)};
    const QString extracted = outDir + QStringLiteral("/extracted.pdf");
    CHECK(PdfExporter::exportDocument(subset, extracted, &error), "extract one page");
    {
        std::unique_ptr<Poppler::Document> doc = Poppler::Document::load(extracted);
        CHECK(doc && doc->numPages() == 1, "extracted PDF has one page");
    }

    // ---- Invalid inputs ---------------------------------------------------
    PdfDocumentModel bad;
    CHECK(!bad.loadPdfBase(outDir + QStringLiteral("/does-not-exist.pdf"), &error),
          "missing PDF is rejected");
    const QString junk = outDir + QStringLiteral("/junk.pdf");
    {
        QFile f(junk);
        if (f.open(QIODevice::WriteOnly))
            f.write("not a pdf at all");
    }
    CHECK(!bad.loadPdfBase(junk, &error), "invalid PDF is rejected");
    CHECK(!PdfExporter::exportDocument(bad, outDir + QStringLiteral("/nope.pdf"), &error),
          "export without document is rejected");

    std::cout << (g_failures == 0 ? "ALL PDF ENGINE TESTS PASSED" : "PDF ENGINE TESTS FAILED")
              << " (failures=" << g_failures << ")\n";
    return g_failures == 0 ? 0 : 1;
}
