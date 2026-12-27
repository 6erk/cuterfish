#pragma once

#include "PdfDocumentModel.h"

#include <QColor>
#include <QHash>
#include <QImage>
#include <QPointF>
#include <QRectF>
#include <QSet>
#include <QSizeF>
#include <QVector>
#include <QWidget>

#include <memory>

// The scrollable page view. It shows the whole document in one tall widget
// (continuous vertical scrolling), one page per row or two pages side by side.
// Only the pages near the viewport are rendered, on a worker thread, and the
// page pictures far from the view are dropped again so long books stay light.
class PdfPageCanvas : public QWidget
{
    Q_OBJECT
public:
    enum class Tool {
        Select,
        Highlight,
        Underline,
        Strikeout,
        Note,
        TextBox,
        Ink,
        Rectangle,
        Ellipse,
        Signature,
        Eraser,
    };

    static constexpr double kCanvasMargin = 24.0;
    static constexpr double kPageGap = 16.0;

    explicit PdfPageCanvas(QWidget *parent = nullptr);

    void setModel(PdfDocumentModel *model);
    // The primary (current) page. Clears the selection and ensures the page is
    // rendered.
    void setPageIndex(int index);
    // The primary page without touching the selection (used while scrolling).
    void setPrimaryPage(int index);
    int pageIndex() const { return m_pageIndex; }

    // True: pages are shown in pairs side by side (1|2, 3|4, ...).
    void setTwoPage(bool on);
    bool isTwoPage() const { return m_twoPage; }
    int pagesPerRow() const { return m_twoPage ? 2 : 1; }

    // The editor reports the width of the scroll viewport so pages can be
    // centred in the visible area.
    void setViewportWidth(int width);

    void setZoom(double pixelsPerPoint);
    double zoom() const { return m_zoom; }

    void setTool(Tool tool);
    Tool tool() const { return m_tool; }
    void setColor(const QColor &color) { m_color = color; }
    QColor color() const { return m_color; }
    void setStrokeWidth(double width) { m_strokeWidth = width; }

    void setSearchRects(const QVector<QRectF> &rects);
    void setSearchMatches(const QHash<int, QVector<QRectF>> &matchesByPageId);
    void setPendingSignature(const QVector<QVector<QPointF>> &strokes);
    bool hasPendingSignature() const { return !m_pendingSignature.isEmpty(); }

    int selectedId() const { return m_selectedId; }
    void selectAnnotation(int id);
    void clearSelection();
    void refreshRender(bool force = false);
    QSize sizeHint() const override;

    // Layout helpers (also used by the editor and the tests).
    QRectF pageRectFor(int index) const;
    QPointF mapPageToWidget(int index, const QPointF &pagePoint) const;
    // Index of the page under a widget point, or -1 for the gap between pages.
    int pageIndexAt(const QPointF &widgetPoint) const;
    // First page of the row that is at or above the given widget y.
    int firstPageAtY(double y) const;
    // True while a rendered picture exists for this page (tests and diagnostics).
    bool isPageRendered(int index) const { return imageValid(index); }

signals:
    void aboutToChange();
    void changed();
    void selectionChanged(int id);
    void textRequested(int annotationType, const QPointF &pagePoint);
    void signatureRequested(const QPointF &pagePoint);
    void statusMessage(const QString &message);
    void zoomStepRequested(double factor);
    // Two-finger pinch: factor is the scale step, anchor is in the scroll
    // viewport's coordinates.
    void pinchZoomRequested(double factor, const QPointF &viewportPos);
    void fileDropped(const QString &path);
    // The user worked on another page than the current one.
    void pageClicked(int pageIndex);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    bool event(QEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    struct PageImage {
        QImage image;
        int pageId = -1;
        int rotation = -1;
        double zoom = -1.0;
        double dpr = 0.0;
    };
    struct Row {
        int first = 0;
        double top = 0.0;
        double height = 0.0;
        double left = 0.0;
        double width = 0.0;
    };

    const PdfPageRef *currentPage() const;
    QSizeF pagePointSize() const;
    QRectF pageRect() const;
    QPointF toPage(const QPointF &widgetPoint) const;
    QPointF toWidget(const QPointF &pagePoint) const;
    QRectF toWidget(const QRectF &pageRect) const;
    PdfAnnotation *annotationById(int id);
    PdfAnnotation *hitAnnotation(const QPointF &pagePoint);
    QVector<QRectF> textQuadsForDrag(const QRectF &dragRect) const;
    void paintAnnotation(QPainter &p, const PdfAnnotation &a, bool selected) const;
    void paintHighlight(QPainter &p, const PdfAnnotation &a) const;
    void translateAnnotation(PdfAnnotation &a, const QPointF &delta);
    void createHighlightOrMark(Tool tool, const QPointF &a, const QPointF &b);
    void createShape(Tool tool, const QRectF &r);
    void eraseAt(const QPointF &pagePoint);
    bool isValidPoint(const QPointF &p) const;

    // Continuous layout and lazy rendering.
    void relayout();
    bool imageValid(int index) const;
    void enqueueRender(int index);
    void startNextRender();
    void startRenderJob(int index);
    void onPageRendered(int index, QImage image, int pageId, int rotation, double zoom, double dpr);
    void evictOldImages();

    PdfDocumentModel *m_model = nullptr;
    int m_pageIndex = 0;      // primary / current page
    int m_activePage = 0;     // page used by coordinate transforms right now
    double m_zoom = 1.0;
    Tool m_tool = Tool::Select;
    QColor m_color = QColor(QStringLiteral("#FFE066"));
    double m_strokeWidth = 1.6;

    bool m_twoPage = false;
    int m_viewWidth = 0;
    QVector<QRectF> m_slots;  // widget-space rectangle of every page
    QVector<Row> m_rows;
    double m_contentWidth = 0.0;
    double m_contentHeight = 0.0;

    QHash<int, PageImage> m_images;
    QVector<int> m_renderQueue;
    QSet<int> m_visiblePages;
    int m_lastVisibleAnchor = 0;
    bool m_renderRunning = false;
    bool m_startScheduled = false;
    int m_renderingPage = -1;
    quint64 m_renderGeneration = 0;

    int m_selectedId = -1;
    QHash<int, QVector<QRectF>> m_searchByPageId;
    QVector<QVector<QPointF>> m_pendingSignature;
    // Scale the last QPinchGesture update reached, to get each update's step.
    double m_pinchLastScale = 1.0;

    enum class DragMode { None, TextMark, Shape, Ink, Move, Erase };
    DragMode m_drag = DragMode::None;
    bool m_eraseChanged = false;
    QPointF m_pressPage;
    QPointF m_lastPage;
    QRectF m_dragRect;
    bool m_moveStarted = false;
    PdfAnnotation m_originalAnnotation;
    QVector<QPointF> m_inkPoints;
};
