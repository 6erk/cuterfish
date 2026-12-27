#include "PdfDocumentModel.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>
#include <QThread>

#include <algorithm>
#include <cmath>

#include <poppler-qt6.h>

namespace {

QJsonArray rectToJson(const QRectF &r)
{
    return QJsonArray {r.x(), r.y(), r.width(), r.height()};
}

QRectF rectFromJson(const QJsonValue &v)
{
    const QJsonArray a = v.toArray();
    if (a.size() != 4)
        return {};
    return QRectF(a[0].toDouble(), a[1].toDouble(), a[2].toDouble(), a[3].toDouble());
}

QJsonArray pointToJson(const QPointF &p)
{
    return QJsonArray {p.x(), p.y()};
}

QPointF pointFromJson(const QJsonValue &v)
{
    const QJsonArray a = v.toArray();
    if (a.size() != 2)
        return {};
    return QPointF(a[0].toDouble(), a[1].toDouble());
}

} // namespace

QString pdfAnnotationTypeName(PdfAnnotationType type)
{
    switch (type) {
    case PdfAnnotationType::Highlight: return QStringLiteral("highlight");
    case PdfAnnotationType::Underline: return QStringLiteral("underline");
    case PdfAnnotationType::Strikeout: return QStringLiteral("strikeout");
    case PdfAnnotationType::Note: return QStringLiteral("note");
    case PdfAnnotationType::TextBox: return QStringLiteral("textbox");
    case PdfAnnotationType::Ink: return QStringLiteral("ink");
    case PdfAnnotationType::Rectangle: return QStringLiteral("rectangle");
    case PdfAnnotationType::Ellipse: return QStringLiteral("ellipse");
    case PdfAnnotationType::Signature: return QStringLiteral("signature");
    }
    return QStringLiteral("highlight");
}

bool pdfAnnotationTypeFromName(const QString &name, PdfAnnotationType *type)
{
    if (!type)
        return false;
    static const struct { const char *name; PdfAnnotationType type; } table[] = {
        {"highlight", PdfAnnotationType::Highlight},
        {"underline", PdfAnnotationType::Underline},
        {"strikeout", PdfAnnotationType::Strikeout},
        {"note", PdfAnnotationType::Note},
        {"textbox", PdfAnnotationType::TextBox},
        {"ink", PdfAnnotationType::Ink},
        {"rectangle", PdfAnnotationType::Rectangle},
        {"ellipse", PdfAnnotationType::Ellipse},
        {"signature", PdfAnnotationType::Signature},
    };
    for (const auto &entry : table) {
        if (name == QLatin1String(entry.name)) {
            *type = entry.type;
            return true;
        }
    }
    return false;
}

PdfDocumentModel::PdfDocumentModel() = default;

void PdfDocumentModel::clear()
{
    m_filePath.clear();
    m_pages.clear();
    m_annotations.clear();
    m_documents.clear();
    m_sourcePageCounts.clear();
    nextPageId = 1;
    nextAnnotationId = 1;
    m_lastError.clear();
}

std::shared_ptr<Poppler::Document> PdfDocumentModel::documentFor(const QString &path) const
{
    const QString key = QFileInfo(path).absoluteFilePath();
    auto it = m_documents.find(key);
    if (it != m_documents.end())
        return it.value();

    std::shared_ptr<Poppler::Document> doc;
    if (!QFileInfo::exists(key)) {
        m_documents.insert(key, {});
        return {};
    }
    std::unique_ptr<Poppler::Document> loaded = Poppler::Document::load(key);
    if (!loaded || loaded->isLocked()) {
        m_documents.insert(key, {});
        return {};
    }
    loaded->setRenderHint(Poppler::Document::Antialiasing, true);
    loaded->setRenderHint(Poppler::Document::TextAntialiasing, true);
    loaded->setRenderHint(Poppler::Document::TextHinting, true);
    doc = std::shared_ptr<Poppler::Document>(std::move(loaded));
    m_documents.insert(key, doc);
    return doc;
}

int PdfDocumentModel::sourcePageCount(const QString &path) const
{
    const QString key = QFileInfo(path).absoluteFilePath();
    auto it = m_sourcePageCounts.find(key);
    if (it != m_sourcePageCounts.end())
        return it.value();
    auto doc = documentFor(key);
    const int count = doc ? doc->numPages() : 0;
    m_sourcePageCounts.insert(key, count);
    return count;
}

QSizeF PdfDocumentModel::sourcePageSize(const QString &path, int pageIndex) const
{
    auto doc = documentFor(path);
    if (!doc || pageIndex < 0 || pageIndex >= doc->numPages())
        return {};
    std::unique_ptr<Poppler::Page> page = doc->page(pageIndex);
    if (!page)
        return {};
    return page->pageSizeF();
}

bool PdfDocumentModel::loadPdfBase(const QString &path, QString *error)
{
    clear();
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        m_lastError = QStringLiteral("PDF file not found: %1").arg(path);
        if (error)
            *error = m_lastError;
        return false;
    }
    const QString absolute = info.absoluteFilePath();
    auto doc = documentFor(absolute);
    if (!doc) {
        m_lastError = QStringLiteral("Cannot open this PDF (damaged, encrypted or not a PDF): %1")
                              .arg(info.fileName());
        if (error)
            *error = m_lastError;
        return false;
    }
    const int count = doc->numPages();
    if (count <= 0) {
        m_lastError = QStringLiteral("The PDF has no pages.");
        if (error)
            *error = m_lastError;
        return false;
    }
    m_filePath = absolute;
    m_sourcePageCounts.insert(absolute, count);
    m_pages.reserve(count);
    for (int i = 0; i < count; ++i) {
        std::unique_ptr<Poppler::Page> p = doc->page(i);
        const QSizeF size = p ? p->pageSizeF() : QSizeF(595.0, 842.0);
        PdfPageRef ref;
        ref.id = nextPageId++;
        ref.sourcePath = absolute;
        ref.sourcePage = i;
        ref.rotation = 0;
        ref.baseSize = size.isValid() && !size.isEmpty() ? size : QSizeF(595.0, 842.0);
        m_pages.push_back(ref);
    }
    return true;
}

QString PdfDocumentModel::sidecarPath() const
{
    return m_filePath + QStringLiteral(".cfstudy.json");
}

bool PdfDocumentModel::loadSidecar()
{
    if (m_filePath.isEmpty())
        return false;
    QFile file(sidecarPath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly))
        return false;
    QJsonParseError parseError {};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject())
        return false;
    return fromJson(doc.object());
}

bool PdfDocumentModel::isPristine() const
{
    if (!m_annotations.isEmpty())
        return false;
    const QString absolute = QFileInfo(m_filePath).absoluteFilePath();
    for (int i = 0; i < m_pages.size(); ++i) {
        const PdfPageRef &p = m_pages[i];
        if (p.rotation != 0 || p.sourcePage != i
            || QFileInfo(p.sourcePath).absoluteFilePath() != absolute)
            return false;
    }
    return true;
}

bool PdfDocumentModel::saveSidecar() const
{
    if (m_filePath.isEmpty())
        return false;
    // A saved PDF already holds its annotations. When nothing is left to
    // edit, remove the old sidecar so reopening the file does not apply the
    // same annotations a second time.
    if (isPristine()) {
        const QString sidecar = sidecarPath();
        if (QFileInfo::exists(sidecar)) {
            QFile::setPermissions(sidecar, QFile::permissions(sidecar) | QFileDevice::ReadOwner
                                                       | QFileDevice::WriteOwner);
            for (int attempt = 0; attempt < 5 && QFileInfo::exists(sidecar); ++attempt) {
                QFile::remove(sidecar);
                if (!QFileInfo::exists(sidecar))
                    break;
                QThread::msleep(40);
            }
            if (QFileInfo::exists(sidecar))
                qWarning("PdfDocumentModel: could not remove sidecar %s", qPrintable(sidecar));
        }
        return true;
    }
    QSaveFile file(sidecarPath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    file.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));
    return file.commit();
}

const PdfPageRef *PdfDocumentModel::pageById(int id) const
{
    for (const PdfPageRef &p : m_pages) {
        if (p.id == id)
            return &p;
    }
    return nullptr;
}

int PdfDocumentModel::pageIndexById(int id) const
{
    for (int i = 0; i < m_pages.size(); ++i) {
        if (m_pages[i].id == id)
            return i;
    }
    return -1;
}

QSizeF PdfDocumentModel::displayedSize(const PdfPageRef &page) const
{
    const int r = ((page.rotation % 360) + 360) % 360;
    if (r == 90 || r == 270)
        return QSizeF(page.baseSize.height(), page.baseSize.width());
    return page.baseSize;
}

bool PdfDocumentModel::appendPdf(const QString &path, QString *error)
{
    const QFileInfo info(path);
    if (!info.exists()) {
        m_lastError = QStringLiteral("File not found: %1").arg(path);
        if (error)
            *error = m_lastError;
        return false;
    }
    const QString absolute = info.absoluteFilePath();
    auto doc = documentFor(absolute);
    if (!doc) {
        m_lastError = QStringLiteral("Cannot open PDF: %1").arg(info.fileName());
        if (error)
            *error = m_lastError;
        return false;
    }
    const int count = doc->numPages();
    m_sourcePageCounts.insert(absolute, count);
    for (int i = 0; i < count; ++i) {
        std::unique_ptr<Poppler::Page> p = doc->page(i);
        const QSizeF size = p ? p->pageSizeF() : QSizeF(595.0, 842.0);
        PdfPageRef ref;
        ref.id = nextPageId++;
        ref.sourcePath = absolute;
        ref.sourcePage = i;
        ref.rotation = 0;
        ref.baseSize = size.isEmpty() ? QSizeF(595.0, 842.0) : size;
        m_pages.push_back(ref);
    }
    return true;
}

void PdfDocumentModel::transformAnnotationForRotation(PdfAnnotation &a, const QSizeF &oldDisplayed) const
{
    const double oldH = oldDisplayed.height();
    const auto mapPoint = [oldH](const QPointF &p) { return QPointF(oldH - p.y(), p.x()); };
    const auto mapRect = [oldH](const QRectF &r) {
        return QRectF(oldH - r.y() - r.height(), r.x(), r.height(), r.width()).normalized();
    };

    if (a.type == PdfAnnotationType::Ink) {
        for (QVector<QPointF> &stroke : a.strokes) {
            for (QPointF &p : stroke)
                p = mapPoint(p);
        }
        for (QPointF &p : a.points)
            p = mapPoint(p);
    } else if (a.type == PdfAnnotationType::Signature) {
        // Signature strokes are normalized to the annotation rect. Rotating the
        // page clockwise maps normalized (u, v) to (1 - v, u), so the drawn
        // signature stays aligned with the page content.
        for (QVector<QPointF> &stroke : a.strokes) {
            for (QPointF &p : stroke)
                p = QPointF(1.0 - p.y(), p.x());
        }
    }
    if (a.type == PdfAnnotationType::Note || a.type == PdfAnnotationType::TextBox
        || a.type == PdfAnnotationType::Underline || a.type == PdfAnnotationType::Strikeout) {
        a.rotation = (a.rotation + 90) % 360;
    }
    a.rect = mapRect(a.rect);
    for (QRectF &q : a.quads)
        q = mapRect(q);
}

void PdfDocumentModel::rotatePageClockwise(int pageIndex)
{
    if (pageIndex < 0 || pageIndex >= m_pages.size())
        return;
    PdfPageRef &page = m_pages[pageIndex];
    const QSizeF oldDisplayed = displayedSize(page);
    for (PdfAnnotation &a : m_annotations) {
        if (a.pageId == page.id)
            transformAnnotationForRotation(a, oldDisplayed);
    }
    page.rotation = (page.rotation + 90) % 360;
}

QJsonObject PdfDocumentModel::toJson() const
{
    QJsonObject root;
    root.insert(QStringLiteral("app"), QStringLiteral("cutefish-study"));
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("nextPageId"), nextPageId);
    root.insert(QStringLiteral("nextAnnotationId"), nextAnnotationId);

    QJsonArray pagesArray;
    for (const PdfPageRef &p : m_pages) {
        QJsonObject o;
        o.insert(QStringLiteral("id"), p.id);
        o.insert(QStringLiteral("source"), p.sourcePath);
        o.insert(QStringLiteral("sourcePage"), p.sourcePage);
        o.insert(QStringLiteral("rotation"), p.rotation);
        o.insert(QStringLiteral("baseWidth"), p.baseSize.width());
        o.insert(QStringLiteral("baseHeight"), p.baseSize.height());
        pagesArray.append(o);
    }
    root.insert(QStringLiteral("pages"), pagesArray);

    QJsonArray anns;
    for (const PdfAnnotation &a : m_annotations) {
        QJsonObject o;
        o.insert(QStringLiteral("id"), a.id);
        o.insert(QStringLiteral("type"), pdfAnnotationTypeName(a.type));
        o.insert(QStringLiteral("pageId"), a.pageId);
        o.insert(QStringLiteral("color"), a.color.name(QColor::HexRgb));
        o.insert(QStringLiteral("width"), a.width);
        o.insert(QStringLiteral("rotation"), a.rotation);
        o.insert(QStringLiteral("rect"), rectToJson(a.rect));
        QJsonArray quads;
        for (const QRectF &q : a.quads)
            quads.append(rectToJson(q));
        o.insert(QStringLiteral("quads"), quads);
        if (!a.points.isEmpty()) {
            QJsonArray pts;
            for (const QPointF &p : a.points)
                pts.append(pointToJson(p));
            o.insert(QStringLiteral("points"), pts);
        }
        if (!a.strokes.isEmpty()) {
            QJsonArray strokes;
            for (const QVector<QPointF> &s : a.strokes) {
                QJsonArray line;
                for (const QPointF &p : s)
                    line.append(pointToJson(p));
                strokes.append(line);
            }
            o.insert(QStringLiteral("strokes"), strokes);
        }
        if (!a.text.isEmpty())
            o.insert(QStringLiteral("text"), a.text);
        o.insert(QStringLiteral("fontSize"), a.fontSize);
        anns.append(o);
    }
    root.insert(QStringLiteral("annotations"), anns);
    return root;
}

bool PdfDocumentModel::fromJson(const QJsonObject &root)
{
    if (root.value(QStringLiteral("app")).toString() != QStringLiteral("cutefish-study"))
        return false;
    if (root.value(QStringLiteral("version")).toInt() != 1)
        return false;
    const QJsonArray pagesArray = root.value(QStringLiteral("pages")).toArray();
    if (pagesArray.isEmpty())
        return false;

    QVector<PdfPageRef> pages;
    for (const QJsonValue &value : pagesArray) {
        const QJsonObject o = value.toObject();
        PdfPageRef p;
        p.id = o.value(QStringLiteral("id")).toInt();
        p.sourcePath = o.value(QStringLiteral("source")).toString();
        p.sourcePage = o.value(QStringLiteral("sourcePage")).toInt();
        p.rotation = o.value(QStringLiteral("rotation")).toInt(0);
        QSizeF size(o.value(QStringLiteral("baseWidth")).toDouble(),
                    o.value(QStringLiteral("baseHeight")).toDouble());
        if (p.id <= 0 || p.sourcePath.isEmpty() || p.sourcePage < 0)
            return false;
        const int count = sourcePageCount(p.sourcePath);
        if (count <= 0 || p.sourcePage >= count)
            return false;
        if (size.isEmpty() || size.width() <= 0 || size.height() <= 0)
            size = sourcePageSize(p.sourcePath, p.sourcePage);
        if (size.isEmpty())
            return false;
        p.baseSize = size;
        if (p.rotation != 0 && p.rotation != 90 && p.rotation != 180 && p.rotation != 270)
            p.rotation = 0;
        pages.push_back(p);
    }

    QVector<PdfAnnotation> annotations;
    const QJsonArray annArray = root.value(QStringLiteral("annotations")).toArray();
    for (const QJsonValue &value : annArray) {
        const QJsonObject o = value.toObject();
        PdfAnnotation a;
        if (!pdfAnnotationTypeFromName(o.value(QStringLiteral("type")).toString(), &a.type))
            continue;
        a.id = o.value(QStringLiteral("id")).toInt();
        a.pageId = o.value(QStringLiteral("pageId")).toInt();
        a.color = QColor(o.value(QStringLiteral("color")).toString(QStringLiteral("#FFE066")));
        if (!a.color.isValid())
            a.color = QColor(QStringLiteral("#FFE066"));
        a.width = o.value(QStringLiteral("width")).toDouble(1.5);
        a.rotation = o.value(QStringLiteral("rotation")).toInt(0);
        if (a.rotation != 0 && a.rotation != 90 && a.rotation != 180 && a.rotation != 270)
            a.rotation = 0;
        a.rect = rectFromJson(o.value(QStringLiteral("rect")));
        for (const QJsonValue &qv : o.value(QStringLiteral("quads")).toArray())
            a.quads.push_back(rectFromJson(qv));
        for (const QJsonValue &pv : o.value(QStringLiteral("points")).toArray())
            a.points.push_back(pointFromJson(pv));
        for (const QJsonValue &sv : o.value(QStringLiteral("strokes")).toArray()) {
            QVector<QPointF> line;
            for (const QJsonValue &pv : sv.toArray())
                line.push_back(pointFromJson(pv));
            a.strokes.push_back(line);
        }
        a.text = o.value(QStringLiteral("text")).toString();
        a.fontSize = o.value(QStringLiteral("fontSize")).toDouble(11.0);
        if (a.id <= 0 || !pageById(a.pageId))
            continue;
        annotations.push_back(a);
    }

    m_pages = std::move(pages);
    m_annotations = std::move(annotations);
    nextPageId = std::max(root.value(QStringLiteral("nextPageId")).toInt(1), 1);
    nextAnnotationId = std::max(root.value(QStringLiteral("nextAnnotationId")).toInt(1), 1);
    for (const PdfPageRef &p : m_pages)
        nextPageId = std::max(nextPageId, p.id + 1);
    for (const PdfAnnotation &a : m_annotations)
        nextAnnotationId = std::max(nextAnnotationId, a.id + 1);
    return true;
}
