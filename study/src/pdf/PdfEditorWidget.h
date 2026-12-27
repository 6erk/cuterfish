#pragma once

#include "PdfDocumentModel.h"
#include "ui/Icons.h"

#include <QColor>
#include <QHash>
#include <QIcon>
#include <QPointF>
#include <QVector>
#include <QWidget>

class FlowLayout;
class PdfPageCanvas;
class PenTray;
class QButtonGroup;
class QFrame;
class QLabel;
class QLineEdit;
class QListWidget;
class QScrollArea;
class QTimer;
class QToolButton;

class PdfEditorWidget : public QWidget
{
    Q_OBJECT
public:
    explicit PdfEditorWidget(QWidget *parent = nullptr);
    ~PdfEditorWidget() override;

    bool openPdf(const QString &path);
    bool save();
    bool saveAs(const QString &path);
    QString filePath() const;
    QString displayName() const;
    bool hasDocument() const;

    // 0-based page index. Used by the study helper to open a source at its page.
    bool goToPage(int index);
    int currentPageIndex() const { return m_pageIndex; }
    int pageCount() const;
    // Number of page thumbnails that have actually been drawn so far.
    int renderedThumbnailCount() const;

    void setThumbnailSidebarVisible(bool visible);
    // Adds a small control (the shell toggles) at the end of the tool rows.
    void addToolbarWidget(QWidget *widget);
    bool isThumbnailSidebarVisible() const;
    bool maybeSaveAnnotations();

    // Two pages side by side (pairs 1|2, 3|4, ...) in the continuous view.
    void setTwoPageMode(bool on);
    bool isTwoPageMode() const { return m_twoPage; }

    // Convenience used by the app and tests: export without changing current file.
    bool exportCopy(const QString &path);

signals:
    void documentTitleChanged(const QString &title);
    void statusMessage(const QString &message);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct Snapshot {
        QVector<PdfPageRef> pages;
        QVector<PdfAnnotation> annotations;
        int nextPageId = 1;
        int nextAnnotationId = 1;
        int pageIndex = 0;
    };

    void buildUi();
    // Re-applies the colours and icons for the current system light/dark mode.
    void applyTheme();
    QToolButton *makeTextButton(const QString &text, const QString &tooltip, bool checkable,
                                Icon icon = Icon::More, bool iconOnly = false);

    void setDocumentEnabled(bool enabled);
    void updateTitle();
    void updateControlsState();
    void updatePageLabel();
    void updateZoomLabel();
    void applyZoom(double zoom, bool fitWidth);
    // Pinch zoom anchored at a point in the scroll viewport.
    void applyZoomAt(double zoom, const QPointF &viewportPos);
    void updateFitWidth();
    void setCurrentPage(int index);
    void scrollToPage(int index);
    void onScrollChanged();
    void updateThumbnails();
    void ensureVisibleThumbnails();
    void renderThumbnail(int row);
    void scheduleThumbWork();
    void processThumbWork();
    void trimThumbnailCache();
    void syncThumbnailSelection();
    void refreshAfterChange(bool rebuildThumbnails);
    void afterCanvasChanged();

    void chooseTool(int toolId);
    void pickPen(int index);
    void applyPen(int index);

    void pushUndo();
    void undo();
    void redo();
    void restoreSnapshot(const Snapshot &snap);
    Snapshot makeSnapshot() const;

    void rotateCurrentPage();
    void deleteCurrentPage();
    void moveCurrentPage(int delta);
    void insertPdf();
    void extractPages();
    void runSearch();
    void searchChunk(quint64 generation);
    void advanceSearch();
    void clearSearchState();

    void onTextRequested(int annotationType, const QPointF &pagePoint);
    void onSignatureRequested(const QPointF &pagePoint);
    void addAnnotation(PdfAnnotation annotation);
    void deleteSelectedAnnotation();
    // After a successful save the annotations are part of the PDF on disk:
    // reload the file so nothing can be applied twice.
    void rebaseToSavedFile(const QString &path);

    PdfDocumentModel m_model;
    PdfPageCanvas *m_canvas = nullptr;
    FlowLayout *m_toolbarLayout = nullptr;
    FlowLayout *m_headerLayout = nullptr;
    QScrollArea *m_scroll = nullptr;
    QListWidget *m_thumbList = nullptr;
    QFrame *m_thumbsPanel = nullptr;
    QLabel *m_zoomLabel = nullptr;
    QLabel *m_pageLabel = nullptr;
    QLabel *m_searchInfo = nullptr;
    QLineEdit *m_searchEdit = nullptr;
    PenTray *m_penTray = nullptr;
    QButtonGroup *m_toolGroup = nullptr;
    QToolButton *m_undoButton = nullptr;
    QToolButton *m_redoButton = nullptr;
    QToolButton *m_twoPageButton = nullptr;
    QVector<QToolButton *> m_docButtons;
    QVector<QToolButton *> m_toolButtons;
    QVector<QToolButton *> m_pageButtons;

    int m_pageIndex = 0;
    bool m_twoPage = false;
    bool m_programmaticScroll = false;
    bool m_fitWidth = true;
    double m_zoom = 1.0;
    double m_customZoom = 1.0;
    QColor m_color = QColor(QStringLiteral("#1B1F2A"));
    double m_strokeWidth = 1.4;   // ink / shape width in points, last picked pen
    bool m_loading = false;
    QIcon m_thumbPlaceholder;
    QVector<bool> m_thumbRendered;
    QVector<int> m_thumbPending;
    bool m_thumbScheduled = false;
    bool m_syncingThumbs = false;
    QTimer *m_thumbDelay = nullptr;
    QVector<QVector<QPointF>> m_signatureStrokes;

    QVector<Snapshot> m_undoStack;
    QVector<Snapshot> m_redoStack;

    // Search state. The search runs in short slices so a 1000-page book keeps
    // the UI responsive.
    QHash<int, QVector<QRectF>> m_searchMatches;
    QString m_searchText;
    int m_lastSearchPage = -1;
    QVector<int> m_searchQueue;
    quint64 m_searchGeneration = 0;
};
