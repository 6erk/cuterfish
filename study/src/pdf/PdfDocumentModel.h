#pragma once

#include <QColor>
#include <QHash>
#include <QJsonObject>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QVector>

#include <memory>

namespace Poppler {
class Document;
}

enum class PdfAnnotationType {
    Highlight,
    Underline,
    Strikeout,
    Note,
    TextBox,
    Ink,
    Rectangle,
    Ellipse,
    Signature,
};

struct PdfPageRef {
    int id = 0;
    QString sourcePath;
    int sourcePage = 0;       // 0-based index in sourcePath
    int rotation = 0;         // 0, 90, 180, 270 clockwise, on top of source page
    QSizeF baseSize;          // points, at rotation 0 as Poppler shows it
};

struct PdfAnnotation {
    int id = 0;
    PdfAnnotationType type = PdfAnnotationType::Highlight;
    int pageId = 0;
    QColor color = QColor(QStringLiteral("#FFE066"));
    double width = 1.5;       // points, for lines/shapes/ink
    int rotation = 0;         // clockwise text/mark rotation: 0, 90, 180, 270
    QRectF rect;              // points, display coordinates (top-left origin)
    QVector<QRectF> quads;    // text quads for highlight/underline/strikeout
    QVector<QPointF> points;  // absolute points for freehand ink
    QVector<QVector<QPointF>> strokes; // signature strokes, normalized 0..1 in rect
    QString text;
    double fontSize = 11.0;
};

QString pdfAnnotationTypeName(PdfAnnotationType type);
bool pdfAnnotationTypeFromName(const QString &name, PdfAnnotationType *type);

class PdfDocumentModel
{
public:
    PdfDocumentModel();

    void clear();
    bool loadPdfBase(const QString &path, QString *error);
    bool loadSidecar();
    bool saveSidecar() const;
    QString sidecarPath() const;
    // True when the document has no annotations and its pages are still the
    // original file in the original order (no sidecar is needed then).
    bool isPristine() const;

    QString filePath() const { return m_filePath; }
    void setFilePath(const QString &path) { m_filePath = path; }
    bool hasDocument() const { return !m_pages.isEmpty() && !m_filePath.isEmpty(); }

    const QVector<PdfPageRef> &pages() const { return m_pages; }
    QVector<PdfPageRef> &pagesRef() { return m_pages; }
    const QVector<PdfAnnotation> &annotations() const { return m_annotations; }
    QVector<PdfAnnotation> &annotationsRef() { return m_annotations; }

    int nextPageId = 1;
    int nextAnnotationId = 1;

    const PdfPageRef *pageById(int id) const;
    int pageIndexById(int id) const;

    QSizeF displayedSize(const PdfPageRef &page) const;
    bool appendPdf(const QString &path, QString *error);
    void rotatePageClockwise(int pageIndex);
    void transformAnnotationForRotation(PdfAnnotation &annotation,
                                        const QSizeF &oldDisplayed) const;

    std::shared_ptr<Poppler::Document> documentFor(const QString &path) const;
    int sourcePageCount(const QString &path) const;
    QSizeF sourcePageSize(const QString &path, int pageIndex) const;

    QJsonObject toJson() const;
    bool fromJson(const QJsonObject &root);

    QString lastError() const { return m_lastError; }

private:
    QString m_filePath;
    QVector<PdfPageRef> m_pages;
    QVector<PdfAnnotation> m_annotations;
    mutable QHash<QString, std::shared_ptr<Poppler::Document>> m_documents;
    mutable QHash<QString, int> m_sourcePageCounts;
    QString m_lastError;
};
