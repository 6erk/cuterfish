#include "PdfExporter.h"

#include "PdfDocumentModel.h"

#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringList>
#include <QTemporaryDir>
#include <QVector>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include <cairo-pdf.h>
#include <cairo.h>

namespace {

struct Rgb
{
    double r = 0.0;
    double g = 0.0;
    double b = 0.0;
    double a = 1.0;
};

Rgb rgbOf(const QColor &color, double alpha = 1.0)
{
    return {color.redF(), color.greenF(), color.blueF(), color.alphaF() * alpha};
}

void setColor(cairo_t *cr, const QColor &color, double alpha = 1.0)
{
    const Rgb c = rgbOf(color, alpha);
    cairo_set_source_rgba(cr, c.r, c.g, c.b, c.a);
}

void roundedRect(cairo_t *cr, double x, double y, double w, double h, double r)
{
    r = std::max(0.0, std::min(r, std::min(w, h) / 2.0));
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -M_PI / 2.0, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, M_PI / 2.0);
    cairo_arc(cr, x + r, y + h - r, r, M_PI / 2.0, M_PI);
    cairo_arc(cr, x + r, y + r, r, M_PI, 3.0 * M_PI / 2.0);
    cairo_close_path(cr);
}

void drawPolyline(cairo_t *cr, const QVector<QPointF> &points)
{
    if (points.isEmpty())
        return;
    cairo_move_to(cr, points[0].x(), points[0].y());
    for (int i = 1; i < points.size(); ++i)
        cairo_line_to(cr, points[i].x(), points[i].y());
}

void drawEllipsePath(cairo_t *cr, const QRectF &r)
{
    constexpr int kN = 72;
    for (int i = 0; i < kN; ++i) {
        const double t = 2.0 * M_PI * double(i) / double(kN);
        const double x = r.center().x() + r.width() / 2.0 * std::cos(t);
        const double y = r.center().y() + r.height() / 2.0 * std::sin(t);
        if (i == 0)
            cairo_move_to(cr, x, y);
        else
            cairo_line_to(cr, x, y);
    }
    cairo_close_path(cr);
}

QStringList wrapText(cairo_t *cr, const QString &text, double maxWidth)
{
    QStringList lines;
    const QStringList paragraphs = text.split(QLatin1Char('\n'));
    for (const QString &paragraph : paragraphs) {
        if (paragraph.isEmpty()) {
            lines.push_back(QString());
            continue;
        }
        QString current;
        const QStringList words = paragraph.split(QLatin1Char(' '));
        for (const QString &word : words) {
            const QString candidate = current.isEmpty() ? word : current + QLatin1Char(' ') + word;
            cairo_text_extents_t ext {};
            const QByteArray bytes = candidate.toUtf8();
            cairo_text_extents(cr, bytes.constData(), &ext);
            if (!current.isEmpty() && ext.width > maxWidth) {
                lines.push_back(current);
                current = word;
            } else {
                current = candidate;
            }
        }
        lines.push_back(current);
    }
    return lines;
}

void drawTextBlock(cairo_t *cr, const PdfAnnotation &a, double padding, bool withPlate)
{
    QRectF r = a.rect;
    if (r.width() <= 1.0 || r.height() <= 1.0 || a.text.isEmpty())
        return;
    const double font = std::clamp(a.fontSize, 6.0, 48.0);
    cairo_save(cr);
    const int rot = ((a.rotation % 360) + 360) % 360;
    if (rot != 0) {
        // Rotate the text card with the page around the card's centre.
        cairo_translate(cr, r.center().x(), r.center().y());
        cairo_rotate(cr, rot * M_PI / 180.0);
        r = QRectF(-r.width() / 2.0, -r.height() / 2.0, r.width(), r.height());
    }
    cairo_select_font_face(cr, "Inter", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, font);
    const double boxX = r.x();
    const double boxY = r.y();
    const double boxW = r.width();
    const double boxH = r.height();
    if (withPlate) {
        cairo_set_source_rgba(cr, 0, 0, 0, 0.10);
        roundedRect(cr, boxX + 0.8, boxY + 1.4, boxW, boxH, 4.0);
        cairo_fill(cr);
        setColor(cr, a.color, 0.94);
        roundedRect(cr, boxX, boxY, boxW, boxH, 4.0);
        cairo_fill_preserve(cr);
        setColor(cr, a.color.darker(140), 0.55);
        cairo_set_line_width(cr, 0.6);
        cairo_stroke(cr);
    } else {
        setColor(cr, QColor(QStringLiteral("#FFFFFF")), 0.72);
        roundedRect(cr, boxX, boxY, boxW, boxH, 2.5);
        cairo_fill(cr);
        cairo_set_source_rgba(cr, 0.1, 0.12, 0.16, 0.12);
        roundedRect(cr, boxX, boxY, boxW, boxH, 2.5);
        cairo_set_line_width(cr, 0.4);
        cairo_stroke(cr);
    }

    const QStringList lines = wrapText(cr, a.text, std::max(8.0, boxW - padding * 2.0));
    const double lineHeight = font * 1.28;
    double baseline = boxY + padding + font * 0.82;
    const cairo_rectangle_t clip {boxX, boxY, boxW, boxH};
    cairo_save(cr);
    cairo_rectangle(cr, clip.x, clip.y, clip.width, clip.height);
    cairo_clip(cr);
    const QColor ink = withPlate ? QColor(QStringLiteral("#3A2F00")) : a.color;
    for (const QString &line : lines) {
        if (baseline - font > boxY + boxH)
            break;
        setColor(cr, ink, withPlate ? 0.95 : 0.98);
        cairo_move_to(cr, boxX + padding, baseline);
        cairo_show_text(cr, line.toUtf8().constData());
        baseline += lineHeight;
    }
    cairo_restore(cr);
    cairo_restore(cr);
}

void paintHighlightUnderlay(cairo_t *cr, const PdfAnnotation &a)
{
    const QVector<QRectF> quads = a.quads.isEmpty() ? QVector<QRectF> {a.rect} : a.quads;
    cairo_save(cr);
    for (const QRectF &q : quads) {
        if (q.width() <= 0 || q.height() <= 0)
            continue;
        // Slightly padded so the glow reaches the ascenders and descenders.
        const QRectF r = q.adjusted(-0.4, -0.4, 0.4, 0.4);
        setColor(cr, a.color, 0.46);
        roundedRect(cr, r.x(), r.y(), r.width(), r.height(), 1.2);
        cairo_fill(cr);
    }
    cairo_restore(cr);
}

void paintOverlayAnnotation(cairo_t *cr, const PdfAnnotation &a)
{
    cairo_save(cr);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    switch (a.type) {
    case PdfAnnotationType::Highlight:
        break;
    case PdfAnnotationType::Underline:
    case PdfAnnotationType::Strikeout: {
        const QVector<QRectF> quads = a.quads.isEmpty() ? QVector<QRectF> {a.rect} : a.quads;
        const double w = std::clamp(a.width, 0.7, 3.0);
        const int rot = ((a.rotation % 360) + 360) % 360;
        const bool vertical = rot == 90 || rot == 270;
        const bool strike = a.type == PdfAnnotationType::Strikeout;
        setColor(cr, a.color, 0.92);
        cairo_set_line_width(cr, w);
        for (const QRectF &q : quads) {
            if (q.width() <= 0 || q.height() <= 0)
                continue;
            if (!vertical) {
                double y = q.center().y();
                if (!strike)
                    y = rot == 180 ? q.top() + w * 0.45 : q.bottom() - w * 0.45;
                cairo_move_to(cr, q.left(), y);
                cairo_line_to(cr, q.right(), y);
            } else {
                double x = q.center().x();
                if (!strike)
                    x = rot == 270 ? q.right() - w * 0.45 : q.left() + w * 0.45;
                cairo_move_to(cr, x, q.top());
                cairo_line_to(cr, x, q.bottom());
            }
            cairo_stroke(cr);
        }
        break;
    }
    case PdfAnnotationType::Note:
        drawTextBlock(cr, a, 7.0, true);
        break;
    case PdfAnnotationType::TextBox:
        drawTextBlock(cr, a, 5.0, false);
        break;
    case PdfAnnotationType::Ink: {
        setColor(cr, a.color, 0.96);
        cairo_set_line_width(cr, std::clamp(a.width, 0.5, 16.0));
        const QVector<QVector<QPointF>> lines = a.strokes.isEmpty()
                ? QVector<QVector<QPointF>> {a.points}
                : a.strokes;
        for (const QVector<QPointF> &line : lines) {
            if (line.size() < 2)
                continue;
            drawPolyline(cr, line);
            cairo_stroke(cr);
        }
        break;
    }
    case PdfAnnotationType::Rectangle: {
        setColor(cr, a.color, 0.94);
        cairo_set_line_width(cr, std::clamp(a.width, 0.5, 16.0));
        cairo_rectangle(cr, a.rect.x(), a.rect.y(), a.rect.width(), a.rect.height());
        cairo_stroke(cr);
        break;
    }
    case PdfAnnotationType::Ellipse: {
        setColor(cr, a.color, 0.94);
        cairo_set_line_width(cr, std::clamp(a.width, 0.5, 16.0));
        drawEllipsePath(cr, a.rect);
        cairo_stroke(cr);
        break;
    }
    case PdfAnnotationType::Signature: {
        setColor(cr, a.color, 0.96);
        cairo_set_line_width(cr, std::clamp(a.width, 0.8, 5.0));
        const double w = std::max(1.0, a.rect.width());
        const double h = std::max(1.0, a.rect.height());
        for (const QVector<QPointF> &line : a.strokes) {
            if (line.size() < 2)
                continue;
            QVector<QPointF> mapped;
            mapped.reserve(line.size());
            for (const QPointF &p : line)
                mapped.push_back(QPointF(a.rect.x() + p.x() * w, a.rect.y() + p.y() * h));
            drawPolyline(cr, mapped);
            cairo_stroke(cr);
        }
        break;
    }
    }
    cairo_restore(cr);
}

bool writeOverlayPdfs(const PdfDocumentModel &model, const QString &underlayPath,
                      const QString &overlayPath, QString *error)
{
    const QVector<PdfPageRef> &pages = model.pages();
    if (pages.isEmpty())
        return false;

    const auto annotationsFor = [&](int pageId, bool highlights) {
        QVector<const PdfAnnotation *> result;
        for (const PdfAnnotation &a : model.annotations()) {
            if (a.pageId != pageId)
                continue;
            const bool isHighlight = a.type == PdfAnnotationType::Highlight;
            if (isHighlight == highlights)
                result.push_back(&a);
        }
        return result;
    };

    const auto writeOne = [&](const QString &path, bool highlights) -> bool {
        const QSizeF first = model.displayedSize(pages.front());
        cairo_surface_t *surface = cairo_pdf_surface_create(path.toUtf8().constData(),
                                                            first.width(), first.height());
        if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
            cairo_surface_destroy(surface);
            if (error)
                *error = QStringLiteral("Cairo could not create a PDF output file.");
            return false;
        }
        cairo_t *cr = cairo_create(surface);
        for (int i = 0; i < pages.size(); ++i) {
            const QSizeF size = model.displayedSize(pages[i]);
            if (i > 0)
                cairo_pdf_surface_set_size(surface, size.width(), size.height());
            const auto list = annotationsFor(pages[i].id, highlights);
            for (const PdfAnnotation *a : list) {
                if (highlights)
                    paintHighlightUnderlay(cr, *a);
                else
                    paintOverlayAnnotation(cr, *a);
            }
            cairo_show_page(cr);
        }
        const cairo_status_t status = cairo_status(cr);
        cairo_destroy(cr);
        cairo_surface_finish(surface);
        const cairo_status_t surfaceStatus = cairo_surface_status(surface);
        cairo_surface_destroy(surface);
        if (status != CAIRO_STATUS_SUCCESS || surfaceStatus != CAIRO_STATUS_SUCCESS) {
            if (error)
                *error = QStringLiteral("Cairo failed while writing annotation layers: %1")
                                 .arg(QString::fromUtf8(cairo_status_to_string(
                                         status != CAIRO_STATUS_SUCCESS ? status : surfaceStatus)));
            return false;
        }
        return true;
    };

    return writeOne(underlayPath, true) && writeOne(overlayPath, false);
}

bool runQpdf(const QStringList &args, QString *error)
{
    const QString exe = QStandardPaths::findExecutable(QStringLiteral("qpdf"));
    if (exe.isEmpty()) {
        if (error)
            *error = QStringLiteral("qpdf is not installed. Install the qpdf package.");
        return false;
    }
    QProcess process;
    process.setProgram(exe);
    process.setArguments(args);
    process.start();
    if (!process.waitForStarted(15000)) {
        if (error)
            *error = QStringLiteral("Could not start qpdf.");
        return false;
    }
    if (!process.waitForFinished(120000)) {
        process.kill();
        process.waitForFinished(3000);
        if (error)
            *error = QStringLiteral("qpdf took too long and was stopped.");
        return false;
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        if (error) {
            const QString err = QString::fromLocal8Bit(process.readAllStandardError()).trimmed();
            *error = QStringLiteral("qpdf failed: %1").arg(err.isEmpty() ? QStringLiteral("unknown error") : err);
        }
        return false;
    }
    return true;
}

QString uniqueBackupPath(const QString &path)
{
    QString candidate = path + QStringLiteral(".bak");
    int n = 2;
    while (QFileInfo::exists(candidate) && n < 1000)
        candidate = path + QStringLiteral(".bak%1").arg(n++);
    return candidate;
}

} // namespace

QString PdfExporter::highlightAlphaCssColor(const QColor &color)
{
    return QStringLiteral("rgba(%1, %2, %3, 0.46)")
            .arg(color.red())
            .arg(color.green())
            .arg(color.blue());
}

bool PdfExporter::exportDocument(const PdfDocumentModel &model, const QString &outPath, QString *error)
{
    if (!model.hasDocument()) {
        if (error)
            *error = QStringLiteral("No PDF is open.");
        return false;
    }
    if (outPath.isEmpty()) {
        if (error)
            *error = QStringLiteral("No output file was given.");
        return false;
    }

    // Check that every source page still exists before starting.
    for (const PdfPageRef &page : model.pages()) {
        if (!model.documentFor(page.sourcePath) || model.pageById(page.id) == nullptr) {
            if (error)
                *error = QStringLiteral("Source PDF is missing: %1").arg(page.sourcePath);
            return false;
        }
    }

    QTemporaryDir tempDir;
    if (!tempDir.isValid()) {
        if (error)
            *error = QStringLiteral("Could not create a temporary directory.");
        return false;
    }
    const QString dir = tempDir.path();
    const QString assembled = QDir(dir).filePath(QStringLiteral("pages.pdf"));
    const QString flattened = QDir(dir).filePath(QStringLiteral("flat.pdf"));
    const QString underlay = QDir(dir).filePath(QStringLiteral("underlay.pdf"));
    const QString overlay = QDir(dir).filePath(QStringLiteral("overlay.pdf"));
    const QString result = QDir(dir).filePath(QStringLiteral("result.pdf"));

    // 1. Assemble the logical page order from all source PDFs.
    QStringList pageArgs;
    for (const PdfPageRef &page : model.pages()) {
        pageArgs << QFileInfo(page.sourcePath).absoluteFilePath()
                 << QString::number(page.sourcePage + 1);
    }
    QStringList assembleArgs;
    assembleArgs << QStringLiteral("--empty") << QStringLiteral("--pages") << pageArgs
                 << QStringLiteral("--") << assembled;
    if (!runQpdf(assembleArgs, error))
        return false;

    // 2. Apply our logical rotations, then flatten them into content so the
    //    annotation layers and page share one coordinate system.
    QStringList rotateGroups[3];
    for (int i = 0; i < model.pages().size(); ++i) {
        const int r = ((model.pages()[i].rotation % 360) + 360) % 360;
        if (r == 90)
            rotateGroups[0] << QString::number(i + 1);
        else if (r == 180)
            rotateGroups[1] << QString::number(i + 1);
        else if (r == 270)
            rotateGroups[2] << QString::number(i + 1);
    }
    QStringList flatArgs;
    flatArgs << assembled;
    if (!rotateGroups[0].isEmpty())
        flatArgs << QStringLiteral("--rotate=+90:%1").arg(rotateGroups[0].join(QLatin1Char(',')));
    if (!rotateGroups[1].isEmpty())
        flatArgs << QStringLiteral("--rotate=+180:%1").arg(rotateGroups[1].join(QLatin1Char(',')));
    if (!rotateGroups[2].isEmpty())
        flatArgs << QStringLiteral("--rotate=+270:%1").arg(rotateGroups[2].join(QLatin1Char(',')));
    flatArgs << QStringLiteral("--flatten-rotation") << flattened;
    if (!runQpdf(flatArgs, error))
        return false;

    // 3. Write transparent Cairo annotation PDFs (full page count each).
    if (!writeOverlayPdfs(model, underlay, overlay, error))
        return false;

    // 4. Underlay highlights below the page content; overlay everything else.
    QStringList mergeArgs;
    mergeArgs << flattened << QStringLiteral("--underlay") << underlay << QStringLiteral("--")
              << QStringLiteral("--overlay") << overlay << QStringLiteral("--") << result;
    if (!runQpdf(mergeArgs, error))
        return false;

    // 5. Validate the final output before replacing the destination.
    QStringList checkArgs;
    checkArgs << QStringLiteral("--check") << result;
    if (!runQpdf(checkArgs, error)) {
        if (error)
            *error = QStringLiteral("The exported PDF did not pass validation: %1").arg(*error);
        return false;
    }
    if (!QFileInfo::exists(result) || QFileInfo(result).size() < 32) {
        if (error)
            *error = QStringLiteral("qpdf produced no output.");
        return false;
    }

    const QFileInfo outInfo(outPath);
    QDir().mkpath(outInfo.absolutePath());

    // Make a backup the first time an original PDF is overwritten.
    const bool overwritingOriginal = QFileInfo::exists(outPath)
            && QFileInfo(outInfo.absoluteFilePath()) == QFileInfo(model.filePath());
    if (overwritingOriginal) {
        const QString backup = uniqueBackupPath(outInfo.absoluteFilePath());
        if (!QFile::copy(outInfo.absoluteFilePath(), backup)) {
            if (error)
                *error = QStringLiteral("Could not create a backup of the original PDF at %1").arg(backup);
            return false;
        }
    }

    QFile input(result);
    if (!input.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("Could not read the exported PDF.");
        return false;
    }
    QSaveFile output(outPath);
    if (!output.open(QIODevice::WriteOnly)) {
        if (error)
            *error = QStringLiteral("Could not write %1.").arg(outPath);
        return false;
    }
    const QByteArray bytes = input.readAll();
    if (output.write(bytes) != bytes.size() || !output.commit()) {
        if (error)
            *error = QStringLiteral("Could not save %1.").arg(outPath);
        return false;
    }
    return true;
}
