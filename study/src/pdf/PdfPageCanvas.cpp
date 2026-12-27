#include "PdfPageCanvas.h"
#include "../ui/Theme.h"

#include <QCoreApplication>
#include <QCursor>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QGestureEvent>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QNativeGestureEvent>
#include <QPinchGesture>
#include <QPointer>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

#include <poppler-qt6.h>

namespace {

Poppler::Page::Rotation popplerRotation(int rotation);

// One persistent render thread for the whole app. Each page render used to
// load the PDF document again (parsing the xref, fonts and page tree); the
// worker now keeps the last few open documents loaded and only asks Poppler
// for the page picture.
QThread *renderThread()
{
    static QThread *thread = nullptr;
    if (!thread) {
        thread = new QThread;
        thread->setObjectName(QStringLiteral("pdf-page-render"));
        thread->start();
        if (QCoreApplication *app = QCoreApplication::instance()) {
            QObject::connect(app, &QCoreApplication::aboutToQuit, thread, [thread] {
                thread->quit();
                thread->wait(3000);
            });
        }
    }
    return thread;
}

QObject *renderWorker()
{
    static QObject *worker = nullptr;
    if (!worker) {
        worker = new QObject;
        worker->moveToThread(renderThread());
    }
    return worker;
}

QImage renderPageImage(const QString &path, int sourcePage, int rotation, double dpi, int desiredW,
                       int desiredH)
{
    // Only touched from the render thread (all jobs run there one by one).
    static QHash<QString, std::shared_ptr<Poppler::Document>> documents;
    static QVector<QString> documentOrder;
    std::shared_ptr<Poppler::Document> doc = documents.value(path);
    if (!doc && QFileInfo::exists(path)) {
        std::unique_ptr<Poppler::Document> loaded(Poppler::Document::load(path));
        if (loaded && !loaded->isLocked()) {
            loaded->setRenderHint(Poppler::Document::Antialiasing, true);
            loaded->setRenderHint(Poppler::Document::TextAntialiasing, true);
            // Text hinting costs a lot of time on big pages and is not needed
            // at laptop pixel density. Antialiasing keeps the text crisp.
            loaded->setRenderHint(Poppler::Document::TextHinting, false);
            doc = std::shared_ptr<Poppler::Document>(std::move(loaded));
        }
        documents.insert(path, doc);
        documentOrder.append(path);
        while (documentOrder.size() > 2) {
            const QString old = documentOrder.takeFirst();
            if (old != path)
                documents.remove(old);
        }
    }
    QImage image;
    if (doc) {
        std::unique_ptr<Poppler::Page> page = doc->page(sourcePage);
        if (page)
            image = page->renderToImage(dpi, dpi, -1, -1, -1, -1, popplerRotation(rotation));
    }
    if (image.isNull()) {
        image = QImage(desiredW, desiredH, QImage::Format_RGB32);
        image.fill(Qt::white);
    } else if (image.format() != QImage::Format_RGB32 && image.format() != QImage::Format_RGB888) {
        // Opaque pages blit much faster than pictures with an alpha channel.
        image = image.convertToFormat(QImage::Format_RGB32);
    }
    return image;
}

Poppler::Page::Rotation popplerRotation(int rotation)
{
    switch (((rotation % 360) + 360) % 360) {
    case 90: return Poppler::Page::Rotate90;
    case 180: return Poppler::Page::Rotate180;
    case 270: return Poppler::Page::Rotate270;
    default: return Poppler::Page::Rotate0;
    }
}

double distanceToSegment(const QPointF &p, const QPointF &a, const QPointF &b)
{
    const QPointF ab = b - a;
    const double len2 = ab.x() * ab.x() + ab.y() * ab.y();
    if (len2 < 1e-9)
        return std::hypot(p.x() - a.x(), p.y() - a.y());
    double t = ((p.x() - a.x()) * ab.x() + (p.y() - a.y()) * ab.y()) / len2;
    t = std::clamp(t, 0.0, 1.0);
    const QPointF q = a + ab * t;
    return std::hypot(p.x() - q.x(), p.y() - q.y());
}

} // namespace

PdfPageCanvas::PdfPageCanvas(QWidget *parent)
    : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAttribute(Qt::WA_OpaquePaintEvent, false);
    setCursor(Qt::ArrowCursor);
    // Two-finger pinch zooms the page (the editor also handles native zoom
    // gestures from the touchpad).
    setAttribute(Qt::WA_AcceptTouchEvents, true);
    grabGesture(Qt::PinchGesture);
}

void PdfPageCanvas::setModel(PdfDocumentModel *model)
{
    m_model = model;
    m_images.clear();
    m_renderQueue.clear();
    m_visiblePages.clear();
    m_searchByPageId.clear();
    m_selectedId = -1;
    m_pendingSignature.clear();
    m_drag = DragMode::None;
    m_inkPoints.clear();
    m_activePage = 0;
    ++m_renderGeneration;
    refreshRender(false);
}

void PdfPageCanvas::setPageIndex(int index)
{
    const int count = (m_model && !m_model->pages().isEmpty()) ? int(m_model->pages().size()) : 1;
    m_pageIndex = std::clamp(index, 0, count - 1);
    m_activePage = m_pageIndex;
    m_selectedId = -1;
    m_drag = DragMode::None;
    m_inkPoints.clear();
    m_eraseChanged = false;
    refreshRender(false);
    update();
}

void PdfPageCanvas::setPrimaryPage(int index)
{
    if (!m_model || m_model->pages().isEmpty())
        return;
    const int clamped = std::clamp(index, 0, int(m_model->pages().size()) - 1);
    if (clamped == m_pageIndex)
        return;
    m_pageIndex = clamped;
    enqueueRender(m_pageIndex);
    update();
}

void PdfPageCanvas::setTwoPage(bool on)
{
    if (m_twoPage == on)
        return;
    m_twoPage = on;
    m_drag = DragMode::None;
    m_inkPoints.clear();
    refreshRender(false);
    update();
}

void PdfPageCanvas::setViewportWidth(int width)
{
    const int w = std::max(0, width);
    if (w == m_viewWidth)
        return;
    m_viewWidth = w;
    relayout();
    update();
}

void PdfPageCanvas::setZoom(double pixelsPerPoint)
{
    const double z = std::clamp(pixelsPerPoint, 0.20, 6.0);
    if (std::abs(z - m_zoom) < 1e-6)
        return;
    m_zoom = z;
    refreshRender(false);
}

void PdfPageCanvas::setTool(Tool tool)
{
    m_tool = tool;
    m_drag = DragMode::None;
    setCursor(tool == Tool::Select ? Qt::ArrowCursor : Qt::CrossCursor);
    clearSelection();
}

void PdfPageCanvas::setSearchRects(const QVector<QRectF> &rects)
{
    // Kept for callers that address the current page only.
    if (!m_model || m_pageIndex < 0 || m_pageIndex >= m_model->pages().size()) {
        m_searchByPageId.clear();
        update();
        return;
    }
    const int pageId = m_model->pages()[m_pageIndex].id;
    if (rects.isEmpty())
        m_searchByPageId.remove(pageId);
    else
        m_searchByPageId.insert(pageId, rects);
    update();
}

void PdfPageCanvas::setSearchMatches(const QHash<int, QVector<QRectF>> &matchesByPageId)
{
    m_searchByPageId = matchesByPageId;
    update();
}

void PdfPageCanvas::setPendingSignature(const QVector<QVector<QPointF>> &strokes)
{
    m_pendingSignature = strokes;
}

void PdfPageCanvas::clearSelection()
{
    if (m_selectedId == -1)
        return;
    m_selectedId = -1;
    emit selectionChanged(-1);
    update();
}

void PdfPageCanvas::selectAnnotation(int id)
{
    if (m_selectedId == id)
        return;
    m_selectedId = id;
    emit selectionChanged(id);
    update();
}

const PdfPageRef *PdfPageCanvas::currentPage() const
{
    if (!m_model || m_model->pages().isEmpty())
        return nullptr;
    const int index = std::clamp(m_activePage, 0, int(m_model->pages().size()) - 1);
    return &m_model->pages()[index];
}

QSizeF PdfPageCanvas::pagePointSize() const
{
    const PdfPageRef *page = currentPage();
    return (page && m_model) ? m_model->displayedSize(*page) : QSizeF();
}

QRectF PdfPageCanvas::pageRect() const
{
    // Widget-space rectangle of the page used for coordinate transforms.
    return pageRectFor(m_activePage);
}

QRectF PdfPageCanvas::pageRectFor(int index) const
{
    if (index < 0 || index >= m_slots.size())
        return QRectF();
    return m_slots.at(index);
}

QPointF PdfPageCanvas::mapPageToWidget(int index, const QPointF &pagePoint) const
{
    const QRectF r = pageRectFor(index);
    return QPointF(r.left() + pagePoint.x() * m_zoom, r.top() + pagePoint.y() * m_zoom);
}

int PdfPageCanvas::pageIndexAt(const QPointF &widgetPoint) const
{
    if (m_rows.isEmpty())
        return -1;
    int lo = 0;
    int hi = int(m_rows.size()) - 1;
    int row = -1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        if (widgetPoint.y() < m_rows.at(mid).top)
            hi = mid - 1;
        else if (widgetPoint.y() >= m_rows.at(mid).top + m_rows.at(mid).height)
            lo = mid + 1;
        else {
            row = mid;
            break;
        }
    }
    if (row < 0)
        return -1;
    const int perRow = pagesPerRow();
    const int last = std::min(m_rows.at(row).first + perRow, int(m_slots.size()));
    for (int i = m_rows.at(row).first; i < last; ++i) {
        if (m_slots.at(i).contains(widgetPoint))
            return i;
    }
    return -1;
}

int PdfPageCanvas::firstPageAtY(double y) const
{
    if (m_rows.isEmpty())
        return 0;
    if (y <= m_rows.first().top)
        return m_rows.first().first;
    for (int r = int(m_rows.size()) - 1; r >= 0; --r) {
        if (y >= m_rows.at(r).top)
            return m_rows.at(r).first;
    }
    return 0;
}

QPointF PdfPageCanvas::toPage(const QPointF &widgetPoint) const
{
    const QRectF page = pageRect();
    return QPointF((widgetPoint.x() - page.left()) / m_zoom,
                   (widgetPoint.y() - page.top()) / m_zoom);
}

QPointF PdfPageCanvas::toWidget(const QPointF &pagePoint) const
{
    const QRectF page = pageRect();
    return QPointF(page.left() + pagePoint.x() * m_zoom,
                   page.top() + pagePoint.y() * m_zoom);
}

QRectF PdfPageCanvas::toWidget(const QRectF &r) const
{
    const QRectF page = pageRect();
    return QRectF(page.left() + r.x() * m_zoom, page.top() + r.y() * m_zoom,
                  r.width() * m_zoom, r.height() * m_zoom);
}

bool PdfPageCanvas::isValidPoint(const QPointF &p) const
{
    const QSizeF s = pagePointSize();
    return p.x() >= -2 && p.y() >= -2 && p.x() <= s.width() + 2 && p.y() <= s.height() + 2;
}

void PdfPageCanvas::relayout()
{
    m_slots.clear();
    m_rows.clear();
    m_contentWidth = 0.0;
    m_contentHeight = 0.0;
    if (!m_model || m_model->pages().isEmpty()) {
        setFixedSize(std::max(560, m_viewWidth), 360);
        return;
    }
    const QVector<PdfPageRef> &pages = m_model->pages();
    const int n = int(pages.size());
    const int perRow = pagesPerRow();
    const int rowCount = (n + perRow - 1) / perRow;
    struct RowGeom {
        QVector<QSizeF> sizes;
        double width = 0.0;
        double height = 0.0;
    };
    QVector<RowGeom> geom(rowCount);
    double contentW = 0.0;
    double contentH = kCanvasMargin;
    for (int r = 0; r < rowCount; ++r) {
        RowGeom &g = geom[r];
        const int count = std::min(perRow, n - r * perRow);
        for (int c = 0; c < count; ++c) {
            const QSizeF pt = m_model->displayedSize(pages.at(r * perRow + c));
            const QSizeF px(std::max(1.0, pt.width() * m_zoom), std::max(1.0, pt.height() * m_zoom));
            g.sizes.push_back(px);
            g.height = std::max(g.height, px.height());
            g.width += px.width() + (c > 0 ? kPageGap : 0.0);
        }
        contentW = std::max(contentW, g.width);
        contentH += g.height + kPageGap;
    }
    contentH = contentH - kPageGap + kCanvasMargin;
    m_contentWidth = contentW;
    m_contentHeight = contentH;
    const int canvasW = std::max(int(std::ceil(contentW + 2.0 * kCanvasMargin)), m_viewWidth);
    const int canvasH = std::max(200, int(std::ceil(contentH)));
    m_slots.resize(n);
    double y = kCanvasMargin;
    for (int r = 0; r < rowCount; ++r) {
        const RowGeom &g = geom[r];
        double x = std::round((canvasW - g.width) / 2.0);
        Row row;
        row.first = r * perRow;
        row.top = y;
        row.height = g.height;
        row.left = x;
        row.width = g.width;
        for (int c = 0; c < g.sizes.size(); ++c) {
            const int idx = r * perRow + c;
            m_slots[idx] = QRectF(x, y, g.sizes.at(c).width(), g.sizes.at(c).height());
            x += g.sizes.at(c).width() + kPageGap;
        }
        m_rows.push_back(row);
        y += g.height + kPageGap;
    }
    setFixedSize(std::max(200, canvasW), canvasH);
}

bool PdfPageCanvas::imageValid(int index) const
{
    if (!m_model || index < 0 || index >= m_slots.size() || index >= m_model->pages().size())
        return false;
    const auto it = m_images.constFind(index);
    if (it == m_images.constEnd() || it->image.isNull())
        return false;
    const PdfPageRef &ref = m_model->pages().at(index);
    const double dpr = std::max(1.0, devicePixelRatioF());
    return it->pageId == ref.id && it->rotation == ref.rotation
            && std::abs(it->zoom - m_zoom) < 1e-6 && std::abs(it->dpr - dpr) < 1e-6;
}

void PdfPageCanvas::enqueueRender(int index)
{
    if (!m_model || index < 0 || index >= m_model->pages().size() || imageValid(index))
        return;
    if (m_renderRunning && m_renderingPage == index)
        return;
    if (m_renderQueue.contains(index))
        return;
    m_renderQueue.append(index);
    if (!m_renderRunning && !m_startScheduled) {
        m_startScheduled = true;
        QTimer::singleShot(0, this, &PdfPageCanvas::startNextRender);
    }
}

void PdfPageCanvas::startNextRender()
{
    m_startScheduled = false;
    if (m_renderRunning || !m_model || m_model->pages().isEmpty())
        return;
    while (!m_renderQueue.isEmpty()) {
        // Pages that are on screen right now go first; the rest wait in order.
        int pick = 0;
        for (int i = 0; i < m_renderQueue.size(); ++i) {
            const int candidate = m_renderQueue.at(i);
            if (m_visiblePages.contains(candidate) || candidate == m_pageIndex) {
                pick = i;
                break;
            }
        }
        const int index = m_renderQueue.takeAt(pick);
        if (index < 0 || index >= m_model->pages().size() || imageValid(index))
            continue;
        // Pages far from the viewport are dropped from the queue: paintEvent
        // queues them again if the user scrolls there.
        if (!m_visiblePages.isEmpty() && !m_visiblePages.contains(index)
            && std::abs(index - m_lastVisibleAnchor) > 2 && index != m_pageIndex)
            continue;
        startRenderJob(index);
        return;
    }
}

void PdfPageCanvas::startRenderJob(int index)
{
    if (!m_model || index < 0 || index >= m_model->pages().size())
        return;
    const PdfPageRef &pageRef = m_model->pages().at(index);
    const double dpr = std::max(1.0, devicePixelRatioF());
    const QSizeF size = m_model->displayedSize(pageRef);
    const int desiredW = std::max(1, int(std::ceil(size.width() * m_zoom * dpr)));
    const int desiredH = std::max(1, int(std::ceil(size.height() * m_zoom * dpr)));
    double dpi = 72.0 * m_zoom * dpr;
    // Keep memory reasonable on very large pages or extreme zooms.
    const double maxDim = 5200.0;
    const double largest = std::max(desiredW, desiredH);
    if (largest > maxDim)
        dpi *= maxDim / largest;
    const QString path = pageRef.sourcePath;
    const int sourcePage = pageRef.sourcePage;
    const int rotation = pageRef.rotation;
    const int pageId = pageRef.id;
    const double zoom = m_zoom;
    m_renderRunning = true;
    m_renderingPage = index;
    QPointer<PdfPageCanvas> guard(this);
    QObject *worker = renderWorker();
    if (!worker) {
        m_renderRunning = false;
        m_renderingPage = -1;
        return;
    }
    // The job goes to the persistent render thread; the result comes back to
    // the UI thread through the canvas's event loop.
    QMetaObject::invokeMethod(worker, [guard, index, path, sourcePage, rotation, dpi, desiredW, desiredH, pageId,
                                       zoom, dpr] {
        const QImage image = renderPageImage(path, sourcePage, rotation, dpi, desiredW, desiredH);
        if (guard) {
            QMetaObject::invokeMethod(guard.data(), [guard, index, image, pageId, rotation, zoom, dpr]() mutable {
                if (PdfPageCanvas *self = guard.data())
                    self->onPageRendered(index, image, pageId, rotation, zoom, dpr);
            }, Qt::QueuedConnection);
        }
    }, Qt::QueuedConnection);
}

void PdfPageCanvas::onPageRendered(int index, QImage image, int pageId, int rotation, double zoom, double dpr)
{
    m_renderRunning = false;
    m_renderingPage = -1;
    if (m_model && index >= 0 && index < m_model->pages().size()) {
        const PdfPageRef &ref = m_model->pages().at(index);
        const double dprNow = std::max(1.0, devicePixelRatioF());
        if (ref.id == pageId && ref.rotation == rotation
            && std::abs(m_zoom - zoom) < 1e-6 && std::abs(dprNow - dpr) < 1e-6) {
            image.setDevicePixelRatio(dpr);
            PageImage entry;
            entry.image = image;
            entry.pageId = pageId;
            entry.rotation = rotation;
            entry.zoom = zoom;
            entry.dpr = dpr;
            m_images.insert(index, entry);
            evictOldImages();
            update();
        }
    }
    QTimer::singleShot(0, this, &PdfPageCanvas::startNextRender);
}

void PdfPageCanvas::evictOldImages()
{
    constexpr int kMaxCachedPages = 4;
    while (m_images.size() > kMaxCachedPages) {
        int victim = -1;
        int worst = -1;
        for (auto it = m_images.constBegin(); it != m_images.constEnd(); ++it) {
            if (m_visiblePages.contains(it.key()))
                continue;
            const int dist = std::abs(it.key() - m_lastVisibleAnchor);
            if (dist > worst) {
                worst = dist;
                victim = it.key();
            }
        }
        if (victim < 0)
            break;
        m_images.remove(victim);
    }
}

void PdfPageCanvas::refreshRender(bool force)
{
    const double dpr = std::max(1.0, devicePixelRatioF());
    if (force) {
        m_images.clear();
        m_renderQueue.clear();
        ++m_renderGeneration;
    }
    if (!m_model || m_model->pages().isEmpty()) {
        m_images.clear();
        m_renderQueue.clear();
        relayout();
        update();
        return;
    }
    relayout();
    // Keep only page pictures that still match the page and the current zoom.
    for (auto it = m_images.begin(); it != m_images.end();) {
        bool stale = it.key() < 0 || it.key() >= m_model->pages().size();
        if (!stale) {
            const PdfPageRef &ref = m_model->pages().at(it.key());
            stale = it->pageId != ref.id || it->rotation != ref.rotation
                    || std::abs(it->zoom - m_zoom) > 1e-6 || std::abs(it->dpr - dpr) > 1e-6;
        }
        if (stale)
            it = m_images.erase(it);
        else
            ++it;
    }
    for (int i = m_renderQueue.size() - 1; i >= 0; --i) {
        if (!imageValid(m_renderQueue.at(i)))
            continue;
        m_renderQueue.removeAt(i);
    }
    // Make sure the current page gets a picture even while the widget is not
    // painted yet (for example in offscreen tests).
    enqueueRender(m_pageIndex);
    for (int index : m_visiblePages)
        enqueueRender(index);
    update();
}

QSize PdfPageCanvas::sizeHint() const
{
    return QSize(std::max(200, width()), std::max(200, height()));
}

PdfAnnotation *PdfPageCanvas::annotationById(int id)
{
    if (!m_model)
        return nullptr;
    for (PdfAnnotation &a : m_model->annotationsRef()) {
        if (a.id == id)
            return &a;
    }
    return nullptr;
}

PdfAnnotation *PdfPageCanvas::hitAnnotation(const QPointF &pt)
{
    if (!m_model || !currentPage())
        return nullptr;
    const int pageId = currentPage()->id;
    QVector<PdfAnnotation> &list = m_model->annotationsRef();
    const double tolerance = std::max(3.0, 4.0 / m_zoom);
    for (int i = list.size() - 1; i >= 0; --i) {
        PdfAnnotation &a = list[i];
        if (a.pageId != pageId)
            continue;
        switch (a.type) {
        case PdfAnnotationType::Highlight:
        case PdfAnnotationType::Underline:
        case PdfAnnotationType::Strikeout: {
            if (a.quads.isEmpty()) {
                if (a.rect.adjusted(-tolerance, -tolerance, tolerance, tolerance).contains(pt))
                    return &a;
            } else {
                for (const QRectF &q : a.quads) {
                    if (q.adjusted(-tolerance, -tolerance, tolerance, tolerance).contains(pt))
                        return &a;
                }
            }
            break;
        }
        case PdfAnnotationType::Ink: {
            const double reach = std::max(tolerance, a.width * 0.5 + 2.0 / m_zoom);
            const QVector<QVector<QPointF>> lines = a.strokes.isEmpty()
                    ? QVector<QVector<QPointF>> {a.points}
                    : a.strokes;
            for (const QVector<QPointF> &line : lines) {
                for (int k = 1; k < line.size(); ++k) {
                    if (distanceToSegment(pt, line[k - 1], line[k]) <= reach)
                        return &a;
                }
                if (line.size() == 1 && std::hypot(pt.x() - line[0].x(), pt.y() - line[0].y()) <= reach)
                    return &a;
            }
            break;
        }
        case PdfAnnotationType::Signature:
            if (a.rect.adjusted(-tolerance, -tolerance, tolerance, tolerance).contains(pt))
                return &a;
            break;
        default:
            if (a.rect.adjusted(-tolerance, -tolerance, tolerance, tolerance).contains(pt))
                return &a;
            break;
        }
    }
    return nullptr;
}

QVector<QRectF> PdfPageCanvas::textQuadsForDrag(const QRectF &dragRect) const
{
    QVector<QRectF> result;
    const PdfPageRef *pageRef = currentPage();
    if (!m_model || !pageRef)
        return result;
    auto doc = m_model->documentFor(pageRef->sourcePath);
    if (!doc || pageRef->sourcePage < 0 || pageRef->sourcePage >= doc->numPages())
        return result;
    std::unique_ptr<Poppler::Page> page = doc->page(pageRef->sourcePage);
    if (!page)
        return result;

    QVector<QRectF> words;
    const std::vector<std::unique_ptr<Poppler::TextBox>> boxes =
            page->textList(popplerRotation(pageRef->rotation));
    for (const std::unique_ptr<Poppler::TextBox> &box : boxes) {
        if (!box || box->text().trimmed().isEmpty())
            continue;
        const QRectF r = box->boundingBox();
        if (r.width() <= 0.1 || r.height() <= 0.1)
            continue;
        const QRectF inter = r.intersected(dragRect);
        const double area = std::max(1.0, r.width() * r.height());
        const double covered = inter.width() * inter.height();
        const bool centerInside = dragRect.contains(r.center());
        if (centerInside || covered >= area * 0.35)
            words.push_back(r.normalized());
    }
    if (words.isEmpty())
        return result;

    std::sort(words.begin(), words.end(), [](const QRectF &a, const QRectF &b) {
        if (std::abs(a.top() - b.top()) > std::min(a.height(), b.height()) * 0.5)
            return a.top() < b.top();
        return a.left() < b.left();
    });

    struct Line { QRectF bounds; QVector<QRectF> words; };
    QVector<Line> lines;
    for (const QRectF &w : words) {
        bool placed = false;
        for (Line &line : lines) {
            const QRectF &lb = line.bounds;
            const double overlap = std::min(lb.bottom(), w.bottom()) - std::max(lb.top(), w.top());
            const double minH = std::min(lb.height(), w.height());
            if (minH > 0.1 && overlap >= minH * 0.55) {
                line.words.push_back(w);
                line.bounds = line.bounds.united(w);
                placed = true;
                break;
            }
        }
        if (!placed) {
            Line line;
            line.bounds = w;
            line.words.push_back(w);
            lines.push_back(line);
        }
    }

    for (Line &line : lines) {
        std::sort(line.words.begin(), line.words.end(),
                  [](const QRectF &a, const QRectF &b) { return a.left() < b.left(); });
        QRectF merged;
        bool has = false;
        double lastRight = 0.0;
        for (const QRectF &w : line.words) {
            const double gap = has ? w.left() - lastRight : 0.0;
            const double mergeGap = std::max(4.0, line.bounds.height() * 1.15);
            if (!has || gap > mergeGap) {
                if (has)
                    result.push_back(merged.normalized());
                merged = w;
                has = true;
            } else {
                merged = merged.united(w);
            }
            lastRight = std::max(lastRight, w.right());
        }
        if (has)
            result.push_back(merged.normalized());
    }
    return result;
}

void PdfPageCanvas::paintHighlight(QPainter &p, const PdfAnnotation &a) const
{
    const QVector<QRectF> quads = a.quads.isEmpty() ? QVector<QRectF> {a.rect} : a.quads;
    QColor c = a.color;
    c.setAlphaF(0.46);
    p.save();
    p.setCompositionMode(QPainter::CompositionMode_Multiply);
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    for (const QRectF &q : quads) {
        if (q.width() <= 0 || q.height() <= 0)
            continue;
        const QRectF r = toWidget(q).adjusted(-0.4, -0.4, 0.4, 0.4);
        if (r.width() < 4 || r.height() < 4)
            p.fillRect(r, c);
        else
            p.drawRoundedRect(r, 1.2 * m_zoom, 1.2 * m_zoom);
    }
    p.restore();
}

void PdfPageCanvas::paintAnnotation(QPainter &p, const PdfAnnotation &a, bool selected) const
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    // Start from a clean brush: the page fill leaves a white brush behind, and
    // an open ink path would otherwise be closed and filled with it (a white
    // lasso around every pen stroke).
    p.setBrush(Qt::NoBrush);
    const double px = m_zoom;
    switch (a.type) {
    case PdfAnnotationType::Highlight:
        // Drawn separately, below the page content visually.
        break;
    case PdfAnnotationType::Underline:
    case PdfAnnotationType::Strikeout: {
        const QVector<QRectF> quads = a.quads.isEmpty() ? QVector<QRectF> {a.rect} : a.quads;
        QColor c = a.color;
        c.setAlphaF(0.92);
        const int rot = ((a.rotation % 360) + 360) % 360;
        QPen pen(c, std::clamp(a.width, 0.7, 3.0) * px, Qt::SolidLine, Qt::RoundCap);
        p.setPen(pen);
        for (const QRectF &q : quads) {
            if (q.width() <= 0 || q.height() <= 0)
                continue;
            const QRectF r = toWidget(q);
            const bool vertical = rot == 90 || rot == 270;
            const bool strike = a.type == PdfAnnotationType::Strikeout;
            if (!vertical) {
                double y = r.center().y();
                if (!strike)
                    y = rot == 180 ? r.top() + pen.widthF() * 0.45 : r.bottom() - pen.widthF() * 0.45;
                p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
            } else {
                double x = r.center().x();
                if (!strike)
                    x = rot == 270 ? r.right() - pen.widthF() * 0.45 : r.left() + pen.widthF() * 0.45;
                p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
            }
        }
        break;
    }
    case PdfAnnotationType::Note: {
        const QRectF r0 = toWidget(a.rect);
        const int rot = ((a.rotation % 360) + 360) % 360;
        p.save();
        if (rot != 0) {
            p.translate(r0.center());
            p.rotate(rot);
        }
        const QRectF r = rot != 0 ? QRectF(-r0.width() / 2.0, -r0.height() / 2.0, r0.width(), r0.height()) : r0;
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 26));
        p.drawRoundedRect(r.translated(1.0, 1.8), 4.0 * px, 4.0 * px);
        QColor fill = a.color;
        fill.setAlphaF(0.95);
        p.setBrush(fill);
        QColor border = a.color.darker(140);
        border.setAlphaF(0.6);
        p.setPen(QPen(border, 0.7 * px));
        p.drawRoundedRect(r, 4.0 * px, 4.0 * px);
        QFont font(QStringLiteral("Inter"));
        font.setPixelSize(std::max(7, int(std::lround(a.fontSize * px))));
        p.setFont(font);
        p.setPen(QColor(QStringLiteral("#3A2F00")));
        const QRectF textRect = r.adjusted(7.0 * px, 6.0 * px, -7.0 * px, -5.0 * px);
        p.drawText(textRect, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, a.text);
        p.restore();
        break;
    }
    case PdfAnnotationType::TextBox: {
        const QRectF r0 = toWidget(a.rect);
        const int rot = ((a.rotation % 360) + 360) % 360;
        p.save();
        if (rot != 0) {
            p.translate(r0.center());
            p.rotate(rot);
        }
        const QRectF r = rot != 0 ? QRectF(-r0.width() / 2.0, -r0.height() / 2.0, r0.width(), r0.height()) : r0;
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 184));
        p.drawRoundedRect(r, 2.5 * px, 2.5 * px);
        if (selected) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(QColor(47, 124, 246, 180), 1.0 * px, Qt::DashLine));
            p.drawRoundedRect(r, 2.5 * px, 2.5 * px);
        }
        QFont font(QStringLiteral("Inter"));
        font.setPixelSize(std::max(7, int(std::lround(a.fontSize * px))));
        p.setFont(font);
        p.setPen(a.color);
        const QRectF textRect = r.adjusted(5.0 * px, 4.0 * px, -5.0 * px, -4.0 * px);
        p.drawText(textRect, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, a.text);
        p.restore();
        break;
    }
    case PdfAnnotationType::Ink: {
        QColor c = a.color;
        c.setAlphaF(0.96);
        QPen pen(c, std::clamp(a.width, 0.5, 16.0) * px, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        const QVector<QVector<QPointF>> lines = a.strokes.isEmpty()
                ? QVector<QVector<QPointF>> {a.points}
                : a.strokes;
        for (const QVector<QPointF> &line : lines) {
            if (line.size() < 2)
                continue;
            QPainterPath path(toWidget(line[0]));
            for (int i = 1; i < line.size(); ++i)
                path.lineTo(toWidget(line[i]));
            p.drawPath(path);
        }
        break;
    }
    case PdfAnnotationType::Rectangle: {
        QColor c = a.color;
        c.setAlphaF(0.94);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(c, std::clamp(a.width, 0.5, 16.0) * px, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawRect(toWidget(a.rect));
        break;
    }
    case PdfAnnotationType::Ellipse: {
        QColor c = a.color;
        c.setAlphaF(0.94);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(c, std::clamp(a.width, 0.5, 16.0) * px, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawEllipse(toWidget(a.rect));
        break;
    }
    case PdfAnnotationType::Signature: {
        QColor c = a.color;
        c.setAlphaF(0.96);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(c, std::clamp(a.width, 0.8, 5.0) * px, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QRectF r = toWidget(a.rect);
        for (const QVector<QPointF> &line : a.strokes) {
            if (line.size() < 2)
                continue;
            QPainterPath path(QPointF(r.left() + line[0].x() * r.width(), r.top() + line[0].y() * r.height()));
            for (int i = 1; i < line.size(); ++i)
                path.lineTo(QPointF(r.left() + line[i].x() * r.width(), r.top() + line[i].y() * r.height()));
            p.drawPath(path);
        }
        break;
    }
    }
    if (selected && a.type != PdfAnnotationType::TextBox) {
        p.setBrush(Qt::NoBrush);
        QPen pen(QColor(47, 124, 246), 1.4, Qt::DashLine);
        pen.setCosmetic(true);
        p.setPen(pen);
        const QRectF box = toWidget(a.rect).adjusted(-4, -4, 4, 4);
        p.drawRoundedRect(box, 4, 4);
    }
    p.restore();
}

void PdfPageCanvas::paintEvent(QPaintEvent *event)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    // Page pictures are rendered at the exact device pixel size, so they need
    // a straight blit, not a smooth rescale on every scroll step.
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);

    if (!m_model || m_model->pages().isEmpty()) {
        p.setPen(Theme::muted());
        QFont font(QStringLiteral("Inter"));
        font.setPixelSize(14);
        p.setFont(font);
        p.drawText(rect(), Qt::AlignCenter,
                   QStringLiteral("Open a PDF to read, highlight and organise it.\n"
                                  "Use Open, or drop a PDF file here."));
        return;
    }

    const QRectF exposed(event->rect());
    QVector<int> visible;
    const int savedActive = m_activePage;
    const QVector<PdfAnnotation> &annotations = m_model->annotations();
    for (int i = 0; i < m_slots.size(); ++i) {
        const QRectF pr = m_slots.at(i);
        if (!pr.adjusted(-12, -12, 12, 12).intersects(exposed))
            continue;
        visible.push_back(i);
        m_activePage = i;

        // Soft page shadow (two soft rings are enough and keep scrolling cheap).
        for (int s = 2; s >= 1; --s) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(22, 38, 66, 7 + (2 - s) * 3));
            const double grow = s * 2.5;
            p.drawRoundedRect(pr.adjusted(-grow + 1, -grow + 3, grow + 1, grow + 3), 5 + grow, 5 + grow);
        }
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::white);
        p.drawRect(pr);

        if (imageValid(i))
            p.drawImage(pr, m_images.value(i).image);

        const int pageId = m_model->pages().at(i).id;
        // Highlights are multiplied over the page so text below stays dark and
        // crisp — the on-screen equivalent of the exported underlay.
        bool hasOwnAnnotations = false;
        for (const PdfAnnotation &a : annotations) {
            if (a.pageId != pageId)
                continue;
            hasOwnAnnotations = true;
            if (a.type == PdfAnnotationType::Highlight)
                paintHighlight(p, a);
        }

        // Search matches above the page, below tool annotations.
        const QVector<QRectF> searchRects = m_searchByPageId.value(pageId);
        if (!searchRects.isEmpty()) {
            p.save();
            for (const QRectF &r : searchRects) {
                const QRectF wr = toWidget(r);
                p.setPen(QPen(QColor(242, 153, 26), 1.4));
                p.setBrush(QColor(255, 208, 84, 80));
                p.drawRoundedRect(wr.adjusted(-1.5, -1.5, 1.5, 1.5), 2.5, 2.5);
            }
            p.restore();
        }

        if (hasOwnAnnotations) {
            for (const PdfAnnotation &a : annotations) {
                if (a.pageId == pageId && a.type != PdfAnnotationType::Highlight)
                    paintAnnotation(p, a, a.id == m_selectedId);
            }

            // Selected annotation handles (small circles) make moving discoverable.
            if (m_selectedId != -1) {
                for (const PdfAnnotation &a : annotations) {
                    if (a.id != m_selectedId || a.pageId != pageId)
                        continue;
                    if (a.type == PdfAnnotationType::Highlight && !a.quads.isEmpty()) {
                        for (const QRectF &q : a.quads) {
                            p.setPen(QPen(QColor(47, 124, 246), 1.2));
                            p.setBrush(Qt::NoBrush);
                            p.drawRoundedRect(toWidget(q).adjusted(-2, -2, 2, 2), 3, 3);
                        }
                    }
                    break;
                }
            }
        }
    }

    m_visiblePages.clear();
    for (int i : visible)
        m_visiblePages.insert(i);
    if (!visible.isEmpty())
        m_lastVisibleAnchor = visible.first();
    for (int i : visible)
        enqueueRender(i);
    // Prefetch the next page so turning past the current one shows a picture
    // at once instead of a white sheet while the render runs.
    if (!visible.isEmpty()) {
        const int next = visible.last() + 1;
        if (next < m_slots.size() && !m_visiblePages.contains(next))
            enqueueRender(next);
    }

    // Live drag previews on the page the pointer started on.
    m_activePage = savedActive;
    if (m_drag == DragMode::TextMark) {
        const QRectF wr = toWidget(m_dragRect.normalized());
        QColor preview = m_color;
        if (m_tool == Tool::Highlight)
            preview.setAlphaF(0.28);
        else
            preview.setAlphaF(0.55);
        p.save();
        p.setPen(QPen(QColor(47, 124, 246, 200), 1.0, Qt::DashLine));
        p.setBrush(preview);
        p.drawRect(wr);
        p.restore();
    } else if (m_drag == DragMode::Shape) {
        p.save();
        QColor c = m_color;
        c.setAlphaF(0.9);
        p.setPen(QPen(c, std::max(1.0, m_strokeWidth * m_zoom), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        const QRectF wr = toWidget(m_dragRect.normalized());
        if (m_tool == Tool::Ellipse)
            p.drawEllipse(wr);
        else
            p.drawRect(wr);
        p.restore();
    } else if (m_drag == DragMode::Ink && m_inkPoints.size() >= 2) {
        p.save();
        QColor c = m_color;
        c.setAlphaF(0.95);
        p.setPen(QPen(c, std::max(1.0, m_strokeWidth * m_zoom), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        QPainterPath path(toWidget(m_inkPoints[0]));
        for (int i = 1; i < m_inkPoints.size(); ++i)
            path.lineTo(toWidget(m_inkPoints[i]));
        p.drawPath(path);
        p.restore();
    } else if (m_drag == DragMode::Erase) {
        // Show the rubber's footprint under the pointer while erasing.
        const QPointF center = toWidget(m_lastPage);
        const double r = std::max(3.0, m_strokeWidth * 0.5) * m_zoom;
        p.save();
        p.setPen(QPen(QColor(47, 124, 246, 190), 1.2));
        p.setBrush(QColor(255, 255, 255, 96));
        p.drawEllipse(center, r, r);
        p.restore();
    }
}

void PdfPageCanvas::translateAnnotation(PdfAnnotation &a, const QPointF &delta)
{
    a.rect.translate(delta);
    for (QRectF &q : a.quads)
        q.translate(delta);
    for (QPointF &pt : a.points)
        pt += delta;
    if (a.type == PdfAnnotationType::Ink) {
        for (QVector<QPointF> &stroke : a.strokes) {
            for (QPointF &pt : stroke)
                pt += delta;
        }
    }
}

void PdfPageCanvas::createHighlightOrMark(Tool tool, const QPointF &a, const QPointF &b)
{
    QRectF dragRect = QRectF(a, b).normalized();
    const QSizeF size = pagePointSize();
    dragRect = dragRect.intersected(QRectF(QPointF(0, 0), size));
    if (dragRect.width() < 1.5 || dragRect.height() < 1.5) {
        m_drag = DragMode::None;
        update();
        return;
    }
    QVector<QRectF> quads = textQuadsForDrag(dragRect);
    PdfAnnotation ann;
    ann.type = tool == Tool::Highlight ? PdfAnnotationType::Highlight
             : tool == Tool::Underline ? PdfAnnotationType::Underline
                                       : PdfAnnotationType::Strikeout;
    if (quads.isEmpty()) {
        // Free highlight/mark when no text box is under the drag.
        ann.rect = dragRect;
        if (ann.type != PdfAnnotationType::Highlight && dragRect.height() > dragRect.width()) {
            // Vertical swipe -> underline across the wider side; keep as-is for
            // predictability instead of guessing.
        }
    } else {
        ann.quads = quads;
        QRectF uni = quads.first();
        for (const QRectF &q : quads.mid(1))
            uni = uni.united(q);
        ann.rect = uni;
    }
    ann.color = m_color;
    if (ann.type == PdfAnnotationType::Highlight) {
        ann.width = 0;
    } else {
        ann.width = std::clamp(m_strokeWidth * 0.85, 0.9, 2.4);
        if (ann.color.lightnessF() > 0.75)
            ann.color = ann.color.darker(155);
        if (ann.type == PdfAnnotationType::Underline && ann.color == QColor(Qt::yellow))
            ann.color = QColor(QStringLiteral("#E0A100"));
    }
    ann.pageId = currentPage()->id;
    emit aboutToChange();
    ann.id = m_model->nextAnnotationId++;
    m_model->annotationsRef().push_back(ann);
    m_selectedId = ann.id;
    emit selectionChanged(ann.id);
    m_drag = DragMode::None;
    emit changed();
    update();
}

void PdfPageCanvas::createShape(Tool tool, const QRectF &r)
{
    const QRectF rect = r.normalized().intersected(QRectF(QPointF(0, 0), pagePointSize()));
    if (rect.width() < 2.0 && rect.height() < 2.0) {
        m_drag = DragMode::None;
        update();
        return;
    }
    PdfAnnotation ann;
    ann.type = tool == Tool::Ellipse ? PdfAnnotationType::Ellipse : PdfAnnotationType::Rectangle;
    ann.rect = rect;
    ann.color = m_color;
    ann.width = m_strokeWidth;
    ann.pageId = currentPage()->id;
    emit aboutToChange();
    ann.id = m_model->nextAnnotationId++;
    m_model->annotationsRef().push_back(ann);
    m_selectedId = ann.id;
    emit selectionChanged(ann.id);
    m_drag = DragMode::None;
    emit changed();
    update();
}

void PdfPageCanvas::eraseAt(const QPointF &pagePoint)
{
    if (!m_model || !currentPage())
        return;
    const int pageId = currentPage()->id;
    // The eraser is a round rubber: half its diameter plus a little slack.
    const double radius = std::max(3.0, m_strokeWidth * 0.5 + 1.5);
    QVector<PdfAnnotation> &list = m_model->annotationsRef();
    QVector<int> victims;
    for (const PdfAnnotation &a : list) {
        if (a.pageId != pageId)
            continue;
        if (a.type == PdfAnnotationType::Ink) {
            const QVector<QVector<QPointF>> lines = a.strokes.isEmpty()
                    ? QVector<QVector<QPointF>> {a.points}
                    : a.strokes;
            const double reach = radius + std::min(a.width, 16.0) * 0.5;
            bool hit = false;
            for (const QVector<QPointF> &line : lines) {
                if (line.isEmpty())
                    continue;
                if (line.size() == 1
                    && std::hypot(pagePoint.x() - line[0].x(), pagePoint.y() - line[0].y()) <= reach) {
                    hit = true;
                }
                for (int k = 1; k < line.size() && !hit; ++k)
                    hit = distanceToSegment(pagePoint, line[k - 1], line[k]) <= reach;
                if (hit)
                    break;
            }
            if (hit)
                victims.push_back(a.id);
        } else if (a.type == PdfAnnotationType::Highlight && a.quads.isEmpty()) {
            // Free highlights (not snapped to text) can be rubbed out too.
            if (a.rect.adjusted(-radius, -radius, radius, radius).contains(pagePoint))
                victims.push_back(a.id);
        }
    }
    if (victims.isEmpty())
        return;
    if (!m_eraseChanged) {
        // One undo step for the whole eraser drag.
        emit aboutToChange();
        m_eraseChanged = true;
    }
    const bool selectedRemoved = victims.contains(m_selectedId);
    list.erase(std::remove_if(list.begin(), list.end(),
                              [&victims](const PdfAnnotation &a) { return victims.contains(a.id); }),
               list.end());
    if (selectedRemoved) {
        m_selectedId = -1;
        emit selectionChanged(-1);
    }
}

void PdfPageCanvas::mousePressEvent(QMouseEvent *event)
{
    setFocus(Qt::MouseFocusReason);
    if (!m_model || m_model->pages().isEmpty() || event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    const int hitPage = pageIndexAt(event->position());
    if (hitPage < 0) {
        // The pointer is in the gap between pages.
        if (m_tool == Tool::Select)
            clearSelection();
        return;
    }
    m_activePage = hitPage;
    if (hitPage != m_pageIndex) {
        m_pageIndex = hitPage;
        emit pageClicked(hitPage);
    }
    const QPointF pagePoint = toPage(event->position());
    if (!isValidPoint(pagePoint)) {
        if (m_tool == Tool::Select)
            clearSelection();
        return;
    }
    m_pressPage = pagePoint;
    m_lastPage = pagePoint;
    m_dragRect = QRectF(pagePoint, pagePoint);

    switch (m_tool) {
    case Tool::Select: {
        PdfAnnotation *hit = hitAnnotation(pagePoint);
        const int newId = hit ? hit->id : -1;
        if (newId != m_selectedId) {
            m_selectedId = newId;
            emit selectionChanged(newId);
        }
        if (hit) {
            m_originalAnnotation = *hit;
            m_moveStarted = false;
            m_drag = DragMode::Move;
        } else {
            m_drag = DragMode::None;
        }
        update();
        break;
    }
    case Tool::Highlight:
    case Tool::Underline:
    case Tool::Strikeout:
        m_drag = DragMode::TextMark;
        break;
    case Tool::Rectangle:
    case Tool::Ellipse:
        m_drag = DragMode::Shape;
        break;
    case Tool::Ink:
        m_drag = DragMode::Ink;
        m_inkPoints.clear();
        m_inkPoints.push_back(pagePoint);
        break;
    case Tool::Note:
    case Tool::TextBox:
        emit textRequested(m_tool == Tool::Note ? int(PdfAnnotationType::Note)
                                                : int(PdfAnnotationType::TextBox),
                           pagePoint);
        m_drag = DragMode::None;
        break;
    case Tool::Signature:
        emit signatureRequested(pagePoint);
        m_drag = DragMode::None;
        break;
    case Tool::Eraser:
        m_drag = DragMode::Erase;
        m_eraseChanged = false;
        eraseAt(pagePoint);
        update();
        break;
    }
}

void PdfPageCanvas::mouseMoveEvent(QMouseEvent *event)
{
    if (m_drag == DragMode::None || !m_model || !currentPage())
        return;
    const QPointF pagePoint = toPage(event->position());
    m_lastPage = pagePoint;
    switch (m_drag) {
    case DragMode::TextMark:
    case DragMode::Shape:
        m_dragRect = QRectF(m_pressPage, pagePoint).normalized()
                             .intersected(QRectF(QPointF(0, 0), pagePointSize()));
        update();
        break;
    case DragMode::Ink: {
        const double minStep = 0.7 / m_zoom;
        if (m_inkPoints.isEmpty()
            || std::hypot(pagePoint.x() - m_inkPoints.last().x(), pagePoint.y() - m_inkPoints.last().y()) >= minStep) {
            m_inkPoints.push_back(pagePoint);
            update();
        }
        break;
    }
    case DragMode::Move: {
        PdfAnnotation *a = annotationById(m_selectedId);
        if (!a)
            break;
        const QPointF delta = pagePoint - m_pressPage;
        if (!m_moveStarted) {
            if (std::hypot(delta.x(), delta.y()) < 0.8 / m_zoom)
                break;
            m_moveStarted = true;
            emit aboutToChange();
        }
        *a = m_originalAnnotation;
        translateAnnotation(*a, delta);
        update();
        break;
    }
    case DragMode::Erase:
        eraseAt(pagePoint);
        update();
        break;
    case DragMode::None:
        break;
    }
}

void PdfPageCanvas::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || m_drag == DragMode::None) {
        QWidget::mouseReleaseEvent(event);
        return;
    }
    const QPointF pagePoint = toPage(event->position());
    m_lastPage = pagePoint;
    switch (m_drag) {
    case DragMode::TextMark:
        createHighlightOrMark(m_tool, m_pressPage, pagePoint);
        break;
    case DragMode::Shape:
        createShape(m_tool, QRectF(m_pressPage, pagePoint).normalized());
        break;
    case DragMode::Ink: {
        if (m_inkPoints.size() >= 2) {
            PdfAnnotation ann;
            ann.type = PdfAnnotationType::Ink;
            ann.pageId = currentPage()->id;
            ann.color = m_color;
            ann.width = m_strokeWidth;
            ann.strokes.push_back(m_inkPoints);
            double minX = m_inkPoints.first().x(), maxX = minX;
            double minY = m_inkPoints.first().y(), maxY = minY;
            for (const QPointF &p : m_inkPoints) {
                minX = std::min(minX, p.x());
                maxX = std::max(maxX, p.x());
                minY = std::min(minY, p.y());
                maxY = std::max(maxY, p.y());
            }
            ann.rect = QRectF(minX, minY, maxX - minX, maxY - minY)
                               .adjusted(-ann.width - 1, -ann.width - 1, ann.width + 1, ann.width + 1);
            ann.points = m_inkPoints;
            emit aboutToChange();
            ann.id = m_model->nextAnnotationId++;
            m_model->annotationsRef().push_back(ann);
            m_selectedId = ann.id;
            emit selectionChanged(ann.id);
            emit changed();
        } else if (!m_inkPoints.isEmpty()) {
            // A dot: make it a tiny ink stroke so it stays visible.
            PdfAnnotation ann;
            ann.type = PdfAnnotationType::Ink;
            ann.pageId = currentPage()->id;
            ann.color = m_color;
            ann.width = m_strokeWidth;
            QPointF q = m_inkPoints.first();
            QVector<QPointF> dot {q, QPointF(q.x() + 0.15, q.y() + 0.15)};
            ann.strokes.push_back(dot);
            ann.points = dot;
            ann.rect = QRectF(q, q).adjusted(-ann.width - 1, -ann.width - 1, ann.width + 1, ann.width + 1);
            emit aboutToChange();
            ann.id = m_model->nextAnnotationId++;
            m_model->annotationsRef().push_back(ann);
            m_selectedId = ann.id;
            emit selectionChanged(ann.id);
            emit changed();
        }
        m_inkPoints.clear();
        m_drag = DragMode::None;
        update();
        break;
    }
    case DragMode::Move:
        if (m_moveStarted) {
            m_moveStarted = false;
            emit changed();
        }
        m_drag = DragMode::None;
        update();
        break;
    case DragMode::Erase:
        if (m_eraseChanged) {
            m_eraseChanged = false;
            emit changed();
        }
        m_drag = DragMode::None;
        update();
        break;
    case DragMode::None:
        break;
    }
}

void PdfPageCanvas::keyPressEvent(QKeyEvent *event)
{
    if ((event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace) && m_selectedId != -1
        && m_model) {
        const int id = m_selectedId;
        QVector<PdfAnnotation> &list = m_model->annotationsRef();
        bool exists = false;
        for (const PdfAnnotation &a : list) {
            if (a.id == id) {
                exists = true;
                break;
            }
        }
        if (exists) {
            emit aboutToChange();
            list.erase(std::remove_if(list.begin(), list.end(),
                                      [id](const PdfAnnotation &a) { return a.id == id; }),
                       list.end());
            m_selectedId = -1;
            emit selectionChanged(-1);
            emit changed();
            update();
        }
        return;
    }
    if (event->key() == Qt::Key_Escape) {
        m_drag = DragMode::None;
        m_eraseChanged = false;
        m_inkPoints.clear();
        clearSelection();
        update();
        return;
    }
    if (event->matches(QKeySequence::Copy)) {
        QWidget::keyPressEvent(event);
        return;
    }
    QWidget::keyPressEvent(event);
}

void PdfPageCanvas::wheelEvent(QWheelEvent *event)
{
    if (event->modifiers() & Qt::ControlModifier) {
        const double steps = event->angleDelta().y() / 120.0;
        emit zoomStepRequested(steps > 0 ? 1.12 : (1.0 / 1.12));
        event->accept();
        return;
    }
    event->ignore();
}

bool PdfPageCanvas::event(QEvent *event)
{
    // Pinch with two fingers: Wayland delivers it as a native zoom gesture;
    // the gesture framework delivers a QPinchGesture.
    if (event->type() == QEvent::NativeGesture) {
        auto *gesture = static_cast<QNativeGestureEvent *>(event);
        if (gesture->gestureType() == Qt::ZoomNativeGesture) {
            const double delta = gesture->value();
            if (std::isfinite(delta) && std::abs(delta) > 1e-6) {
                const double factor = std::clamp(1.0 + delta, 0.5, 2.0);
                QWidget *viewport = parentWidget();
                const QPointF anchor = viewport ? viewport->mapFromGlobal(gesture->globalPosition().toPoint())
                                                : gesture->position();
                emit pinchZoomRequested(factor, anchor);
            }
            event->accept();
            return true;
        }
    } else if (event->type() == QEvent::Gesture) {
        auto *gestureEvent = static_cast<QGestureEvent *>(event);
        if (QGesture *g = gestureEvent->gesture(Qt::PinchGesture)) {
            auto *pinch = static_cast<QPinchGesture *>(g);
            QWidget *viewport = parentWidget();
            switch (pinch->state()) {
            case Qt::GestureStarted:
                m_pinchLastScale = 1.0;
                gestureEvent->accept(g);
                return true;
            case Qt::GestureUpdated: {
                const double total = pinch->totalScaleFactor();
                const double factor = m_pinchLastScale > 0.0 ? total / m_pinchLastScale : 1.0;
                m_pinchLastScale = total;
                if (std::isfinite(factor) && factor > 0.05 && std::abs(factor - 1.0) > 0.001) {
                    // Anchor at the pointer, where the user is looking; fall
                    // back to the middle of the view when it is outside.
                    QPointF anchor;
                    if (viewport) {
                        const QPoint local = viewport->mapFromGlobal(QCursor::pos());
                        anchor = viewport->rect().contains(local) ? QPointF(local) : QPointF(viewport->rect().center());
                    }
                    emit pinchZoomRequested(std::clamp(factor, 0.5, 2.0), anchor);
                }
                gestureEvent->accept(g);
                return true;
            }
            case Qt::GestureFinished:
            case Qt::GestureCanceled:
                m_pinchLastScale = 1.0;
                gestureEvent->accept(g);
                return true;
            default:
                break;
            }
        }
    }
    return QWidget::event(event);
}

void PdfPageCanvas::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls()) {
        for (const QUrl &url : event->mimeData()->urls()) {
            if (url.isLocalFile() && url.toLocalFile().endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive)) {
                event->acceptProposedAction();
                return;
            }
        }
    }
    event->ignore();
}

void PdfPageCanvas::dropEvent(QDropEvent *event)
{
    if (!event->mimeData()->hasUrls())
        return;
    for (const QUrl &url : event->mimeData()->urls()) {
        if (url.isLocalFile() && url.toLocalFile().endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive)) {
            event->acceptProposedAction();
            emit fileDropped(url.toLocalFile());
            return;
        }
    }
}
