#include "PdfEditorWidget.h"

#include "../notes/FlowLayout.h"
#include "PenTray.h"
#include "PdfExporter.h"
#include "PdfPageCanvas.h"
#include "SignatureDialog.h"
#include "../ui/SmoothScroll.h"
#include "../ui/Theme.h"

#include <QAbstractButton>
#include <QAction>
#include <QButtonGroup>
#include <QCoreApplication>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QNativeGestureEvent>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QSignalBlocker>
#include <QThread>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

#include <poppler-qt6.h>

namespace {

Poppler::Page::Rotation popplerRotation(int rotation)
{
    switch (((rotation % 360) + 360) % 360) {
    case 90: return Poppler::Page::Rotate90;
    case 180: return Poppler::Page::Rotate180;
    case 270: return Poppler::Page::Rotate270;
    default: return Poppler::Page::Rotate0;
    }
}

// Toolbar button metrics. The icons are 26 px glyphs in 36 px round plates,
// so every toolbar glyph reads clearly at arm's length on the laptop screen.
constexpr int kToolButtonSize = 36;
constexpr int kToolIconSize = 26;
constexpr int kToolTextIconSize = 22;

QFrame *makeSeparator()
{
    auto *sep = new QFrame;
    sep->setObjectName(QStringLiteral("pdfSeparator"));
    sep->setFixedSize(1, 24);
    return sep;
}

// A toolbar card whose FlowLayout wraps at narrow widths. A vertical box layout
// does not always give a height-for-width child its wrapped height (a page
// coming back from a hidden stack page could get a collapsed row), so the
// card keeps its minimum height equal to the height its flow needs now.
class FlowCard final : public QFrame
{
public:
    using QFrame::QFrame;

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QFrame::resizeEvent(event);
        updateWrappedHeight();
    }
    bool event(QEvent *event) override
    {
        const bool result = QFrame::event(event);
        if (event->type() == QEvent::Show || event->type() == QEvent::LayoutRequest
            || event->type() == QEvent::StyleChange)
            updateWrappedHeight();
        return result;
    }

private:
    void updateWrappedHeight()
    {
        QLayout *l = layout();
        if (!l || width() <= 0)
            return;
        const int wanted = l->heightForWidth(width()) + 2;   // + the 1 px card border
        if (wanted > 0 && minimumHeight() != wanted)
            setMinimumHeight(wanted);
    }
};

// Blank page used until a thumbnail row has been rendered.
QPixmap emptyThumbPixmap()
{
    constexpr double kDpr = 2.0;
    QPixmap pixmap(QSize(int(108 * kDpr), int(146 * kDpr)));
    pixmap.setDevicePixelRatio(kDpr);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF pageBox(6, 5, 96, 126);
    p.setPen(QColor(24, 40, 68, 14));
    p.setBrush(Qt::white);
    p.drawRoundedRect(pageBox, 4, 4);
    p.setPen(QPen(QColor(QStringLiteral("#D5DEEC")), 0.8));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(pageBox, 4, 4);
    p.end();
    return pixmap;
}

bool parsePageRange(const QString &text, int total, QVector<int> *out)
{
    out->clear();
    const QStringList parts = text.split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (parts.isEmpty())
        return false;
    for (const QString &raw : parts) {
        const QString part = raw.trimmed();
        if (part.isEmpty())
            continue;
        const QStringList bounds = part.split(QLatin1Char('-'));
        bool ok = false;
        if (bounds.size() == 1) {
            const int p = bounds[0].trimmed().toInt(&ok);
            if (!ok || p < 1 || p > total)
                return false;
            out->push_back(p - 1);
        } else if (bounds.size() == 2) {
            const int a = bounds[0].trimmed().toInt(&ok);
            if (!ok)
                return false;
            const int b = bounds[1].trimmed().toInt(&ok);
            if (!ok || a < 1 || b < a || b > total)
                return false;
            for (int p = a; p <= b; ++p)
                out->push_back(p - 1);
        } else {
            return false;
        }
    }
    return !out->isEmpty();
}

} // namespace

QString pdfStyleSheetText()
{
    const bool dark = Theme::dark();
    const QString hairline = Theme::css(Theme::hairline());
    QString qss = QStringLiteral(R"QSS(
PdfEditorWidget { background: transparent; }
QFrame#pdfBarCard, QFrame#pdfThumbsCard { background: %CARD%; border: 1px solid %HAIRLINE%; border-radius: 12px; }
QFrame#pdfSeparator { background: %HAIRLINE%; border: none; }
QToolButton[pdfrole="tool"] { background: transparent; color: %INK%; border: 1px solid transparent; border-radius: 10px; padding: 0px 9px; font-size: 13px; font-weight: 500; }
QToolButton[pdfrole="tool"]:hover { background: %HOVER%; color: %INK%; border-color: %HOVERBORDER%; }
QToolButton[pdfrole="tool"]:pressed { background: %PRESS%; }
QToolButton[pdfrole="tool"]:checked { background: %ACCENT%; color: white; border-color: %ACCENT%; }
QToolButton[pdfrole="tool"]:disabled { color: %FAINT%; background: transparent; border-color: transparent; }
QToolButton[pdfrole="tool"][accent="true"] { background: %ACCENT%; color: white; border-color: %ACCENT%; }
QToolButton[pdfrole="tool"][accent="true"]:hover { background: %ACCENTHOVER%; border-color: %ACCENTHOVER%; }
QToolButton[pdfrole="tool"][accent="true"]:pressed { background: %ACCENTHOVER%; }
QToolButton[pdfrole="tool"][accent="true"]:disabled { background: %ACCENTSOFT%; color: %FAINT%; border-color: %ACCENTSOFT%; }
QLineEdit#pdfSearch { background: %FIELDBG%; border: 1px solid %HAIRLINE%; border-radius: 10px; padding: 0px 11px; color: %INK%; selection-background-color: #BBD5FF; font-size: 13px; }
QLineEdit#pdfSearch:focus { border-color: %ACCENT%; background: %FIELDFOCUS%; }
QLineEdit#pdfSearch:disabled { color: %FAINT%; }
QLabel#pdfSmall { color: %INK%; font-size: 13px; font-weight: 600; }
QLabel#pdfSearchInfo { color: %MUTED%; font-size: 12px; }
QLabel#pdfSideTitle { color: %MUTED%; font-size: 11px; font-weight: 600; padding: 2px 4px; }
QToolButton[pdfrole="tool"]::menu-indicator { width: 8px; height: 8px; }
QListWidget#pdfThumbs { background: transparent; border: none; outline: none; }
QListWidget#pdfThumbs::item { color: %MUTED%; border-radius: 8px; padding: 3px; margin: 2px; }
QListWidget#pdfThumbs::item:selected { background: %ACCENTSOFT%; color: %INK%; }
QScrollArea#pdfScroll { background: transparent; border: none; }
QScrollArea#pdfScroll > QWidget > QWidget { background: transparent; }
QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar::handle:vertical { background: %SCROLL%; border-radius: 4px; min-height: 28px; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }
QScrollBar:horizontal { background: transparent; height: 10px; margin: 2px; }
QScrollBar::handle:horizontal { background: %SCROLL%; border-radius: 4px; min-width: 28px; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0px; }
)QSS");
    qss.replace(QStringLiteral("%FIELDFOCUS%"), dark ? QStringLiteral("#2C3340") : QStringLiteral("#FFFFFF"));
    qss.replace(QStringLiteral("%FIELDBG%"), dark ? QStringLiteral("rgba(255,255,255,0.06)") : QStringLiteral("#F5F8FC"));
    qss.replace(QStringLiteral("%HOVERBORDER%"), dark ? QStringLiteral("#4A5570") : QStringLiteral("#D3E2FB"));
    qss.replace(QStringLiteral("%HOVER%"), dark ? QStringLiteral("rgba(255,255,255,0.10)") : QStringLiteral("#EAF1FD"));
    qss.replace(QStringLiteral("%PRESS%"), dark ? QStringLiteral("rgba(76,147,255,0.24)") : QStringLiteral("#D6E4FD"));
    qss.replace(QStringLiteral("%SCROLL%"), dark ? QStringLiteral("rgba(220,228,240,0.32)") : QStringLiteral("#C3D0E2"));
    qss.replace(QStringLiteral("%ACCENTSOFT%"), Theme::css(Theme::accentSoft()));
    qss.replace(QStringLiteral("%ACCENTHOVER%"), Theme::css(Theme::accentHover()));
    qss.replace(QStringLiteral("%ACCENT%"), Theme::css(Theme::accent()));
    qss.replace(QStringLiteral("%CARD%"), dark ? QStringLiteral("rgba(38,44,55,0.92)") : QStringLiteral("rgba(255,255,255,226)"));
    qss.replace(QStringLiteral("%HAIRLINE%"), dark ? hairline : QStringLiteral("#D9E1EE"));
    qss.replace(QStringLiteral("%FAINT%"), Theme::css(Theme::faint()));
    qss.replace(QStringLiteral("%MUTED%"), Theme::css(Theme::muted()));
    qss.replace(QStringLiteral("%INK%"), Theme::css(Theme::ink()));
    return qss;
}

PdfEditorWidget::PdfEditorWidget(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("pdfRoot"));
    setAcceptDrops(true);
    setMinimumHeight(420);
    m_thumbPlaceholder = QIcon(emptyThumbPixmap());
    buildUi();
    applyTheme();
    connect(Theme::notifier(), &ThemeNotifier::changed, this, &PdfEditorWidget::applyTheme);
    m_canvas->setModel(&m_model);
    m_canvas->setTool(PdfPageCanvas::Tool::Select);
    m_canvas->setColor(m_color);
    setDocumentEnabled(false);
    updateTitle();
    updateControlsState();
    updateZoomLabel();
    updatePageLabel();
}

PdfEditorWidget::~PdfEditorWidget()
{
    if (m_model.hasDocument())
        m_model.saveSidecar();
}

QToolButton *PdfEditorWidget::makeTextButton(const QString &text, const QString &tooltip, bool checkable,
                                             Icon icon, bool iconOnly)
{
    auto *button = new QToolButton;
    button->setObjectName(QStringLiteral("pdfTool"));
    if (!iconOnly)
        button->setText(text);
    button->setToolTip(tooltip);
    button->setCheckable(checkable);
    button->setAutoRaise(true);
    button->setCursor(Qt::PointingHandCursor);
    button->setFocusPolicy(Qt::TabFocus);
    button->setAccessibleName(tooltip.isEmpty() ? text : tooltip);
    button->setProperty("pdfrole", QStringLiteral("tool"));
    button->setProperty("pdfIcon", int(icon));
    const QColor ink = Theme::dark() ? QColor(0xE3, 0xE8, 0xF1) : QColor(0x2A, 0x34, 0x45);
    button->setIcon(makeIcon(icon, ink, QColor(Qt::white)));
    if (iconOnly) {
        // Every toolbar button is a 36 px icon button with a 26 px glyph and a
        // tooltip, so the icons read clearly on the laptop screen.
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        button->setIconSize(QSize(kToolIconSize, kToolIconSize));
        button->setFixedSize(kToolButtonSize, kToolButtonSize);
    } else {
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        button->setIconSize(QSize(kToolTextIconSize, kToolTextIconSize));
        button->setFixedHeight(kToolButtonSize);
    }
    return button;
}

void PdfEditorWidget::buildUi()
{
    // The colours follow the system light/dark mode (see applyTheme()).
    setStyleSheet(pdfStyleSheetText());

    auto *root = new QVBoxLayout(this);
    // Top-row controls sit on one 32 px band at y = 10..42 of the window:
    // 6 px outer margin + 1 px card border + 3 px inner margin.
    root->setContentsMargins(10, 6, 10, 10);
    root->setSpacing(8);

    // Flow spacing: a little breathing room between the larger buttons.
    constexpr int kFlowGap = 4;

    const QColor menuInk(0x2A, 0x34, 0x45);

    // ---- Row 1: file, history, view, navigation, search -------------------
    auto *row1Card = new FlowCard;
    row1Card->setObjectName(QStringLiteral("pdfBarCard"));
    // A flow layout: the bar wraps to two lines when the window is narrow
    // (for example with the study helper open on a split screen). The right
    // margin keeps the corner free for the window buttons.
    auto *row1 = new FlowLayout(row1Card, kFlowGap, kFlowGap);
    row1->setContentsMargins(8, 4, 96, 4);
    m_headerLayout = row1;

    QToolButton *openButton = makeTextButton(QStringLiteral("Open"), QStringLiteral("Open a PDF (Ctrl+O)"), false,
                                             Icon::OpenFolder, true);
    openButton->setObjectName(QStringLiteral("pdfOpenButton"));
    openButton->setIcon(makeIcon(Icon::OpenFolder, QColor(Qt::white)));
    openButton->setProperty("accent", true);
    connect(openButton, &QToolButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Open PDF"), QString(),
                                                          QStringLiteral("PDF files (*.pdf);;All files (*)"));
        if (!path.isEmpty())
            openPdf(path);
    });
    row1->addWidget(openButton);

    QToolButton *saveButton = makeTextButton(QStringLiteral("Save"), QStringLiteral("Save the annotated PDF (Ctrl+S)"), false,
                                             Icon::Save, true);
    saveButton->setObjectName(QStringLiteral("pdfSaveButton"));
    connect(saveButton, &QToolButton::clicked, this, [this] { save(); });
    row1->addWidget(saveButton);
    m_docButtons << saveButton;

    QToolButton *saveAsButton = makeTextButton(QStringLiteral("Save as"), QStringLiteral("Save a copy as a new annotated PDF"), false,
                                               Icon::SaveAs, true);
    saveAsButton->setObjectName(QStringLiteral("pdfSaveAsButton"));
    connect(saveAsButton, &QToolButton::clicked, this, [this] {
        if (!hasDocument())
            return;
        const QString suggested = QFileInfo(filePath()).absolutePath() + QLatin1Char('/')
                + QFileInfo(filePath()).completeBaseName() + QStringLiteral("-annotated.pdf");
        const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Save annotated PDF"), suggested,
                                                          QStringLiteral("PDF files (*.pdf)"));
        if (!path.isEmpty()) {
            const QString target = path.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive) ? path : path + QStringLiteral(".pdf");
            saveAs(target);
        }
    });
    row1->addWidget(saveAsButton);
    m_docButtons << saveAsButton;

    row1->addWidget(makeSeparator());

    m_undoButton = makeTextButton(QStringLiteral("Undo"), QStringLiteral("Undo (Ctrl+Z)"), false, Icon::Undo, true);
    m_undoButton->setObjectName(QStringLiteral("pdfUndoButton"));
    connect(m_undoButton, &QToolButton::clicked, this, &PdfEditorWidget::undo);
    row1->addWidget(m_undoButton);
    m_docButtons << m_undoButton;

    m_redoButton = makeTextButton(QStringLiteral("Redo"), QStringLiteral("Redo (Ctrl+Shift+Z)"), false, Icon::Redo, true);
    m_redoButton->setObjectName(QStringLiteral("pdfRedoButton"));
    connect(m_redoButton, &QToolButton::clicked, this, &PdfEditorWidget::redo);
    row1->addWidget(m_redoButton);
    m_docButtons << m_redoButton;

    row1->addWidget(makeSeparator());

    QToolButton *zoomOut = makeTextButton(QStringLiteral("\u2212"), QStringLiteral("Zoom out (Ctrl+-)"), false,
                                          Icon::ZoomOut, true);
    connect(zoomOut, &QToolButton::clicked, this, [this] { applyZoom(m_zoom / 1.15, false); });
    row1->addWidget(zoomOut);
    m_docButtons << zoomOut;

    m_zoomLabel = new QLabel;
    m_zoomLabel->setObjectName(QStringLiteral("pdfSmall"));
    m_zoomLabel->setAlignment(Qt::AlignCenter);
    m_zoomLabel->setFixedSize(58, kToolButtonSize);
    row1->addWidget(m_zoomLabel);

    QToolButton *zoomIn = makeTextButton(QStringLiteral("+"), QStringLiteral("Zoom in (Ctrl++)"), false,
                                         Icon::ZoomIn, true);
    connect(zoomIn, &QToolButton::clicked, this, [this] { applyZoom(m_zoom * 1.15, false); });
    row1->addWidget(zoomIn);
    m_docButtons << zoomIn;

    QToolButton *fitButton = makeTextButton(QStringLiteral("Fit"), QStringLiteral("Fit page width"), false,
                                            Icon::FitWidth, true);
    fitButton->setObjectName(QStringLiteral("pdfFitButton"));
    connect(fitButton, &QToolButton::clicked, this, [this] {
        updateFitWidth();
        if (hasDocument())
            scrollToPage(m_pageIndex);
    });
    row1->addWidget(fitButton);
    m_docButtons << fitButton;

    // Single page view or two pages side by side (book view).
    m_twoPageButton = makeTextButton(QString(), QStringLiteral("Show two pages side by side"), true,
                                     Icon::TwoPages, true);
    m_twoPageButton->setObjectName(QStringLiteral("pdfTwoPageButton"));
    m_twoPageButton->setChecked(m_twoPage);
    connect(m_twoPageButton, &QToolButton::toggled, this, &PdfEditorWidget::setTwoPageMode);
    row1->addWidget(m_twoPageButton);
    m_docButtons << m_twoPageButton;

    row1->addWidget(makeSeparator());

    QToolButton *prev = makeTextButton(QStringLiteral("\u2039"), QStringLiteral("Previous page"), false,
                                       Icon::ChevronLeft, true);
    prev->setObjectName(QStringLiteral("pdfPrevButton"));
    connect(prev, &QToolButton::clicked, this, [this] { setCurrentPage(m_pageIndex - (m_twoPage ? 2 : 1)); });
    row1->addWidget(prev);
    m_docButtons << prev;

    m_pageLabel = new QLabel;
    m_pageLabel->setObjectName(QStringLiteral("pdfSmall"));
    m_pageLabel->setAlignment(Qt::AlignCenter);
    m_pageLabel->setFixedSize(76, kToolButtonSize);
    row1->addWidget(m_pageLabel);

    QToolButton *next = makeTextButton(QStringLiteral("\u203A"), QStringLiteral("Next page"), false,
                                       Icon::ChevronRight, true);
    next->setObjectName(QStringLiteral("pdfNextButton"));
    connect(next, &QToolButton::clicked, this, [this] { setCurrentPage(m_pageIndex + (m_twoPage ? 2 : 1)); });
    row1->addWidget(next);
    m_docButtons << next;

    row1->addWidget(makeSeparator());

    // Page thumbnails toggle: its own pages-grid glyph (not the shell sidebar
    // glyph), so it is never mistaken for the app's sidebar button.
    QToolButton *thumbs = makeTextButton(QStringLiteral("Pages"), QStringLiteral("Show or hide page thumbnails"), true,
                                         Icon::Pages, true);
    thumbs->setObjectName(QStringLiteral("pdfThumbToggleButton"));
    thumbs->setChecked(true);
    connect(thumbs, &QToolButton::toggled, this, &PdfEditorWidget::setThumbnailSidebarVisible);
    m_docButtons << thumbs;

    m_searchEdit = new QLineEdit;
    m_searchEdit->setObjectName(QStringLiteral("pdfSearch"));
    m_searchEdit->setPlaceholderText(QStringLiteral("Search PDF"));
    m_searchEdit->setClearButtonEnabled(true);
    m_searchEdit->setFixedSize(176, kToolButtonSize);
    m_searchEdit->setToolTip(QStringLiteral("Search all pages. Press Enter to go to the next page with matches."));
    connect(m_searchEdit, &QLineEdit::returnPressed, this, &PdfEditorWidget::runSearch);
    row1->addWidget(m_searchEdit);

    m_searchInfo = new QLabel;
    m_searchInfo->setObjectName(QStringLiteral("pdfSearchInfo"));
    m_searchInfo->setFixedHeight(kToolButtonSize);
    m_searchInfo->setMinimumWidth(32);
    m_searchInfo->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
    row1->addWidget(m_searchInfo);

    // The page-thumbnails toggle sits before the shell toggles at the right
    // end of the top row; the shell sidebar toggle is the rightmost control,
    // clear of the window buttons (right margin 96).
    row1->addWidget(thumbs);

    root->addWidget(row1Card);

    // ---- Row 2: tools, the pen tray, the Arrange menu and the shell toggles --
    auto *row2Card = new FlowCard;
    row2Card->setObjectName(QStringLiteral("pdfBarCard"));
    auto *row2 = new FlowLayout(row2Card, kFlowGap, kFlowGap);
    row2->setContentsMargins(8, 5, 8, 5);
    m_toolbarLayout = row2;

    m_toolGroup = new QButtonGroup(this);
    m_toolGroup->setExclusive(true);
    struct ToolSpec { const char *text; const char *tip; PdfPageCanvas::Tool tool; Icon icon; };
    const ToolSpec tools[] = {
        {"Sel", "Select and move annotations. Delete removes the selected one.", PdfPageCanvas::Tool::Select, Icon::Select},
        {"Und", "Underline text with the picked-up pen colour", PdfPageCanvas::Tool::Underline, Icon::Underline},
        {"Strk", "Strike through text with the picked-up pen colour", PdfPageCanvas::Tool::Strikeout, Icon::Strike},
        {"Note", "Add a sticky note", PdfPageCanvas::Tool::Note, Icon::StickyNote},
        {"Text", "Add text / fill a form field", PdfPageCanvas::Tool::TextBox, Icon::TextBox},
        {"Rect", "Draw a rectangle", PdfPageCanvas::Tool::Rectangle, Icon::Rectangle},
        {"Ellip", "Draw an ellipse", PdfPageCanvas::Tool::Ellipse, Icon::Ellipse},
        {"Sign", "Draw and place a signature", PdfPageCanvas::Tool::Signature, Icon::Signature},
    };
    for (const ToolSpec &spec : tools) {
        QToolButton *button = makeTextButton(QString::fromLatin1(spec.text), QString::fromLatin1(spec.tip), true,
                                             spec.icon, true);
        m_toolGroup->addButton(button, int(spec.tool));
        m_toolButtons << button;
        row2->addWidget(button);
    }
    connect(m_toolGroup, &QButtonGroup::idClicked, this, &PdfEditorWidget::chooseTool);

    row2->addWidget(makeSeparator());

    // The drawing tools are pens and highlighters you pick up, like in OneNote.
    m_penTray = new PenTray(row2Card);
    m_penTray->setObjectName(QStringLiteral("pdfPenTray"));
    connect(m_penTray, &PenTray::penPicked, this, &PdfEditorWidget::pickPen);
    connect(m_penTray, &PenTray::penAdjusted, this, [this](int index) {
        if (m_penTray && m_penTray->activeIndex() == index)
            applyPen(index);
    });
    row2->addWidget(m_penTray);

    // Page operations live in one compact menu so the row still fits a narrow window.
    QToolButton *pagesButton = makeTextButton(QStringLiteral("Arrange"),
                                              QStringLiteral("Rotate, move, delete, extract or insert pages"), false,
                                              Icon::More, true);
    pagesButton->setObjectName(QStringLiteral("pdfPagesButton"));
    pagesButton->setPopupMode(QToolButton::InstantPopup);
    auto *pagesMenu = new QMenu(pagesButton);
    pagesMenu->setObjectName(QStringLiteral("pdfPagesMenu"));
    QAction *rotateAction = pagesMenu->addAction(makeIcon(Icon::Rotate, menuInk), QStringLiteral("Rotate page"));
    rotateAction->setObjectName(QStringLiteral("pdfActionRotate"));
    rotateAction->setProperty("pdfIcon", int(Icon::Rotate));
    connect(rotateAction, &QAction::triggered, this, &PdfEditorWidget::rotateCurrentPage);
    QAction *upAction = pagesMenu->addAction(makeIcon(Icon::ArrowUp, menuInk), QStringLiteral("Move page up"));
    upAction->setObjectName(QStringLiteral("pdfActionUp"));
    upAction->setProperty("pdfIcon", int(Icon::ArrowUp));
    connect(upAction, &QAction::triggered, this, [this] { moveCurrentPage(-1); });
    QAction *downAction = pagesMenu->addAction(makeIcon(Icon::ArrowDown, menuInk), QStringLiteral("Move page down"));
    downAction->setObjectName(QStringLiteral("pdfActionDown"));
    downAction->setProperty("pdfIcon", int(Icon::ArrowDown));
    connect(downAction, &QAction::triggered, this, [this] { moveCurrentPage(1); });
    QAction *deleteAction = pagesMenu->addAction(makeIcon(Icon::Trash, menuInk), QStringLiteral("Delete page"));
    deleteAction->setObjectName(QStringLiteral("pdfActionDeletePage"));
    deleteAction->setProperty("pdfIcon", int(Icon::Trash));
    connect(deleteAction, &QAction::triggered, this, &PdfEditorWidget::deleteCurrentPage);
    pagesMenu->addSeparator();
    QAction *extractAction = pagesMenu->addAction(makeIcon(Icon::Extract, menuInk), QStringLiteral("Extract pages\u2026"));
    extractAction->setObjectName(QStringLiteral("pdfActionExtract"));
    extractAction->setProperty("pdfIcon", int(Icon::Extract));
    connect(extractAction, &QAction::triggered, this, &PdfEditorWidget::extractPages);
    QAction *insertAction = pagesMenu->addAction(makeIcon(Icon::InsertPage, menuInk), QStringLiteral("Insert PDF\u2026"));
    insertAction->setObjectName(QStringLiteral("pdfActionInsert"));
    insertAction->setProperty("pdfIcon", int(Icon::InsertPage));
    connect(insertAction, &QAction::triggered, this, &PdfEditorWidget::insertPdf);
    pagesButton->setMenu(pagesMenu);
    row2->addWidget(pagesButton);
    m_pageButtons << pagesButton;

    chooseTool(int(PdfPageCanvas::Tool::Select));
    root->addWidget(row2Card);

    // ---- Body: thumbnails + page canvas -----------------------------------
    auto *body = new QHBoxLayout;
    body->setSpacing(10);

    m_thumbsPanel = new QFrame;
    m_thumbsPanel->setObjectName(QStringLiteral("pdfThumbsCard"));
    m_thumbsPanel->setFixedWidth(138);
    auto *thumbLayout = new QVBoxLayout(m_thumbsPanel);
    thumbLayout->setContentsMargins(8, 8, 8, 8);
    thumbLayout->setSpacing(4);
    auto *thumbTitle = new QLabel(QStringLiteral("Pages"));
    thumbTitle->setObjectName(QStringLiteral("pdfSideTitle"));
    thumbLayout->addWidget(thumbTitle);
    m_thumbList = new QListWidget;
    m_thumbList->setObjectName(QStringLiteral("pdfThumbs"));
    m_thumbList->setViewMode(QListView::IconMode);
    m_thumbList->setFlow(QListView::TopToBottom);
    m_thumbList->setWrapping(false);
    m_thumbList->setResizeMode(QListView::Adjust);
    m_thumbList->setMovement(QListView::Static);
    m_thumbList->setIconSize(QSize(104, 140));
    m_thumbList->setGridSize(QSize(116, 164));
    m_thumbList->setSpacing(4);
    m_thumbList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_thumbList->setUniformItemSizes(true);
    m_thumbList->setSelectionMode(QAbstractItemView::SingleSelection);
    connect(m_thumbList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (m_loading || row < 0)
            return;
        if (row != m_pageIndex)
            setCurrentPage(row);
    });
    // Thumbnails are rendered only when a row scrolls into view, so a
    // 1000-page book opens at once instead of rendering every page.
    connect(m_thumbList->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int) {
        if (!m_syncingThumbs)
            ensureVisibleThumbnails();
    });
    m_thumbList->viewport()->installEventFilter(this);
    thumbLayout->addWidget(m_thumbList, 1);
    body->addWidget(m_thumbsPanel);

    m_canvas = new PdfPageCanvas;
    m_canvas->setAcceptDrops(true);
    m_scroll = new QScrollArea;
    m_scroll->setObjectName(QStringLiteral("pdfScroll"));
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setWidgetResizable(false);
    m_scroll->setAlignment(Qt::AlignCenter);
    m_scroll->setWidget(m_canvas);
    m_scroll->viewport()->setAutoFillBackground(false);
    m_scroll->viewport()->installEventFilter(this);
    // Two-finger touchpad scrolling: pixel deltas, sped up 2.75x.
    new SmoothScrollFilter(m_scroll, 2.75, this);
    m_scroll->setStyleSheet(QStringLiteral("QScrollArea#pdfScroll { background: transparent; border: none; }"));
    connect(m_scroll->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int) { onScrollChanged(); });
    connect(m_scroll->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this](int) { onScrollChanged(); });
    body->addWidget(m_scroll, 1);

    // Restartable delay for thumbnail work while the page view scrolls.
    m_thumbDelay = new QTimer(this);
    m_thumbDelay->setSingleShot(true);
    m_thumbDelay->setInterval(140);
    connect(m_thumbDelay, &QTimer::timeout, this, [this] { ensureVisibleThumbnails(); });

    root->addLayout(body, 1);

    connect(m_canvas, &PdfPageCanvas::aboutToChange, this, &PdfEditorWidget::pushUndo);
    connect(m_canvas, &PdfPageCanvas::changed, this, &PdfEditorWidget::afterCanvasChanged);
    connect(m_canvas, &PdfPageCanvas::textRequested, this, &PdfEditorWidget::onTextRequested);
    connect(m_canvas, &PdfPageCanvas::signatureRequested, this, &PdfEditorWidget::onSignatureRequested);
    connect(m_canvas, &PdfPageCanvas::zoomStepRequested, this, [this](double factor) {
        applyZoom(m_zoom * factor, false);
    });
    connect(m_canvas, &PdfPageCanvas::pinchZoomRequested, this, [this](double factor, const QPointF &anchor) {
        applyZoomAt(m_zoom * factor, anchor);
    });
    connect(m_canvas, &PdfPageCanvas::fileDropped, this, [this](const QString &path) { openPdf(path); });
    connect(m_canvas, &PdfPageCanvas::pageClicked, this, [this](int page) {
        if (!hasDocument() || page < 0 || page >= m_model.pages().size())
            return;
        m_pageIndex = page;
        updatePageLabel();
        syncThumbnailSelection();
        ensureVisibleThumbnails();
    });

    // Keyboard shortcuts, scoped to this widget.
    auto *undoShortcut = new QShortcut(QKeySequence::Undo, this);
    connect(undoShortcut, &QShortcut::activated, this, &PdfEditorWidget::undo);
    auto *redoShortcut = new QShortcut(QKeySequence::Redo, this);
    connect(redoShortcut, &QShortcut::activated, this, &PdfEditorWidget::redo);
    auto *saveShortcut = new QShortcut(QKeySequence::Save, this);
    connect(saveShortcut, &QShortcut::activated, this, [this] { save(); });
    auto *openShortcut = new QShortcut(QKeySequence::Open, this);
    connect(openShortcut, &QShortcut::activated, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Open PDF"), QString(),
                                                          QStringLiteral("PDF files (*.pdf);;All files (*)"));
        if (!path.isEmpty())
            openPdf(path);
    });
    auto *findShortcut = new QShortcut(QKeySequence::Find, this);
    connect(findShortcut, &QShortcut::activated, this, [this] {
        m_searchEdit->setFocus();
        m_searchEdit->selectAll();
    });
}

void PdfEditorWidget::applyTheme()
{
    setStyleSheet(pdfStyleSheetText());
    const QColor ink = Theme::dark() ? QColor(0xE3, 0xE8, 0xF1) : QColor(0x2A, 0x34, 0x45);
    for (QToolButton *b : findChildren<QToolButton *>()) {
        if (b->property("pdfrole").toString() != QStringLiteral("tool"))
            continue;
        const QVariant iconValue = b->property("pdfIcon");
        if (!iconValue.isValid())
            continue;
        const Icon icon = Icon(iconValue.toInt());
        if (b->property("accent").toBool())
            b->setIcon(makeIcon(icon, QColor(Qt::white), QColor(Qt::white)));
        else
            b->setIcon(makeIcon(icon, ink, QColor(Qt::white)));
    }
    if (QMenu *menu = findChild<QMenu *>(QStringLiteral("pdfPagesMenu"))) {
        for (QAction *action : menu->actions()) {
            const QVariant iconValue = action->property("pdfIcon");
            if (iconValue.isValid())
                action->setIcon(makeIcon(Icon(iconValue.toInt()), ink));
        }
    }
    update();
}

void PdfEditorWidget::setDocumentEnabled(bool enabled)
{
    for (QToolButton *b : m_docButtons)
        b->setEnabled(enabled);
    for (QToolButton *b : m_toolButtons)
        b->setEnabled(enabled);
    for (QToolButton *b : m_pageButtons)
        b->setEnabled(enabled);
    if (m_penTray)
        m_penTray->setEnabled(enabled);
    if (m_searchEdit)
        m_searchEdit->setEnabled(enabled);
    if (m_thumbList)
        m_thumbList->setEnabled(enabled);
    updateControlsState();
}

void PdfEditorWidget::updateControlsState()
{
    if (m_undoButton)
        m_undoButton->setEnabled(hasDocument() && !m_undoStack.isEmpty());
    if (m_redoButton)
        m_redoButton->setEnabled(hasDocument() && !m_redoStack.isEmpty());
}

void PdfEditorWidget::updateTitle()
{
    emit documentTitleChanged(displayName());
}

QString PdfEditorWidget::filePath() const
{
    return m_model.filePath();
}

QString PdfEditorWidget::displayName() const
{
    if (!m_model.hasDocument())
        return QStringLiteral("No PDF");
    return QFileInfo(m_model.filePath()).fileName();
}

bool PdfEditorWidget::hasDocument() const
{
    return m_model.hasDocument();
}

void PdfEditorWidget::updatePageLabel()
{
    if (!m_pageLabel)
        return;
    if (!hasDocument()) {
        m_pageLabel->setText(QStringLiteral("0 / 0"));
        return;
    }
    const int count = int(m_model.pages().size());
    if (m_twoPage && count > 1) {
        const int first = (m_pageIndex / 2) * 2;
        const int last = std::min(first + 1, count - 1);
        if (last > first) {
            m_pageLabel->setText(QStringLiteral("%1–%2 / %3").arg(first + 1).arg(last + 1).arg(count));
            return;
        }
    }
    m_pageLabel->setText(QStringLiteral("%1 / %2").arg(m_pageIndex + 1).arg(count));
}

void PdfEditorWidget::updateZoomLabel()
{
    if (m_zoomLabel)
        m_zoomLabel->setText(QStringLiteral("%1%").arg(qRound(m_zoom * 100.0)));
}

void PdfEditorWidget::applyZoom(double zoom, bool fitWidth)
{
    // Changing the zoom re-lays out the canvas and can clamp the scroll bars;
    // keep the scroll handler quiet while that happens.
    const bool oldGuard = m_programmaticScroll;
    m_programmaticScroll = true;
    const double oldZoom = m_zoom;
    const bool keepPlace = hasDocument() && m_canvas && m_scroll;
    double pageOffset = 0.0;
    if (keepPlace) {
        const QRectF oldPage = m_canvas->pageRectFor(m_pageIndex);
        if (!oldPage.isEmpty())
            pageOffset = m_scroll->verticalScrollBar()->value() - oldPage.top();
    }
    m_zoom = std::clamp(zoom, 0.20, 6.0);
    m_fitWidth = fitWidth;
    if (!fitWidth)
        m_customZoom = m_zoom;
    if (m_canvas)
        m_canvas->setZoom(m_zoom);
    updateZoomLabel();
    if (keepPlace && oldZoom > 0.0) {
        const QRectF newPage = m_canvas->pageRectFor(m_pageIndex);
        if (!newPage.isEmpty()) {
            // Stay at the same spot inside the page while the pages rescale.
            const double scale = m_zoom / oldZoom;
            const int targetY = int(std::floor(newPage.top() + pageOffset * scale));
            const int vw = m_scroll->viewport()->width();
            const int targetX = m_canvas->width() > vw ? (m_canvas->width() - vw) / 2 : 0;
            m_programmaticScroll = true;
            m_scroll->verticalScrollBar()->setValue(std::clamp(targetY, 0, m_scroll->verticalScrollBar()->maximum()));
            m_scroll->horizontalScrollBar()->setValue(std::clamp(targetX, 0, m_scroll->horizontalScrollBar()->maximum()));
        }
    }
    m_programmaticScroll = oldGuard;
}

// Pinch zoom: the page point under the two fingers stays under them while the
// page grows or shrinks.
void PdfEditorWidget::applyZoomAt(double zoom, const QPointF &viewportPos)
{
    if (!hasDocument() || !m_canvas || !m_scroll) {
        applyZoom(zoom, false);
        return;
    }
    const double oldZoom = m_zoom;
    const double clamped = std::clamp(zoom, 0.20, 6.0);
    if (std::abs(clamped - oldZoom) < 1e-4)
        return;
    const int vx = int(std::lround(viewportPos.x()));
    const int vy = int(std::lround(viewportPos.y()));
    const double canvasX = m_scroll->horizontalScrollBar()->value() + vx;
    const double canvasY = m_scroll->verticalScrollBar()->value() + vy;
    int pageIdx = m_canvas->pageIndexAt(QPointF(canvasX, canvasY));
    if (pageIdx < 0)
        pageIdx = std::clamp(m_pageIndex, 0, int(m_model.pages().size()) - 1);
    const QRectF oldPage = m_canvas->pageRectFor(pageIdx);
    double fx = 0.5;
    double fy = 0.5;
    if (!oldPage.isEmpty() && oldPage.width() > 0.0 && oldPage.height() > 0.0) {
        fx = (canvasX - oldPage.left()) / oldPage.width();
        fy = (canvasY - oldPage.top()) / oldPage.height();
    }
    applyZoom(clamped, false);
    const QRectF newPage = m_canvas->pageRectFor(pageIdx);
    if (newPage.isEmpty())
        return;
    const double targetX = newPage.left() + fx * newPage.width() - vx;
    const double targetY = newPage.top() + fy * newPage.height() - vy;
    const bool oldGuard = m_programmaticScroll;
    m_programmaticScroll = true;
    m_scroll->horizontalScrollBar()->setValue(
            std::clamp(int(std::lround(targetX)), 0, m_scroll->horizontalScrollBar()->maximum()));
    m_scroll->verticalScrollBar()->setValue(
            std::clamp(int(std::lround(targetY)), 0, m_scroll->verticalScrollBar()->maximum()));
    m_programmaticScroll = oldGuard;
}

void PdfEditorWidget::updateFitWidth()
{
    if (!m_scroll || !m_canvas)
        return;
    const int viewWidth = m_scroll->viewport()->width();
    m_canvas->setViewportWidth(viewWidth);
    if (!hasDocument() || m_pageIndex < 0 || m_pageIndex >= m_model.pages().size())
        return;
    const int available = viewWidth - 56;
    if (available < 120)
        return;
    double needed = 0.0;
    if (m_twoPage) {
        const int count = int(m_model.pages().size());
        const int first = (m_pageIndex / 2) * 2;
        const int last = std::min(first + 1, count - 1);
        needed = m_model.displayedSize(m_model.pages()[first]).width();
        if (last > first)
            needed += m_model.displayedSize(m_model.pages()[last]).width() + PdfPageCanvas::kPageGap;
    } else {
        needed = m_model.displayedSize(m_model.pages()[m_pageIndex]).width();
    }
    if (needed <= 0.0)
        return;
    applyZoom(double(available) / needed, true);
}

void PdfEditorWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_fitWidth && hasDocument()) {
        QTimer::singleShot(0, this, [this] {
            if (m_fitWidth && hasDocument()) {
                updateFitWidth();
                scrollToPage(m_pageIndex);
            }
        });
    }
}

bool PdfEditorWidget::eventFilter(QObject *watched, QEvent *event)
{
    // A pinch that starts over the empty margin of the viewport (outside the
    // page canvas) still zooms the document.
    if (m_scroll && watched == m_scroll->viewport() && event->type() == QEvent::NativeGesture && hasDocument()) {
        auto *gesture = static_cast<QNativeGestureEvent *>(event);
        if (gesture->gestureType() == Qt::ZoomNativeGesture) {
            const double delta = gesture->value();
            if (std::isfinite(delta) && std::abs(delta) > 1e-6)
                applyZoomAt(m_zoom * std::clamp(1.0 + delta, 0.5, 2.0),
                            m_scroll->viewport()->mapFromGlobal(gesture->globalPosition().toPoint()));
            event->accept();
            return true;
        }
    }
    if (m_scroll && watched == m_scroll->viewport() && event->type() == QEvent::Resize && hasDocument()) {
        QTimer::singleShot(0, this, [this] {
            if (!hasDocument() || !m_scroll || !m_canvas)
                return;
            if (m_fitWidth) {
                updateFitWidth();
                scrollToPage(m_pageIndex);
            } else {
                m_canvas->setViewportWidth(m_scroll->viewport()->width());
            }
        });
    }
    if (m_thumbList && watched == m_thumbList->viewport() && event->type() == QEvent::Resize) {
        QTimer::singleShot(0, this, [this] { ensureVisibleThumbnails(); });
    }
    return QWidget::eventFilter(watched, event);
}

bool PdfEditorWidget::openPdf(const QString &path)
{
    if (path.isEmpty())
        return false;
    if (m_model.hasDocument())
        m_model.saveSidecar();
    PdfDocumentModel loaded;
    QString error;
    if (!loaded.loadPdfBase(path, &error)) {
        emit statusMessage(error);
        return false;
    }
    const bool restored = loaded.loadSidecar();
    m_model = std::move(loaded);
    m_loading = true;
    m_pageIndex = 0;
    m_undoStack.clear();
    m_redoStack.clear();
    clearSearchState();
    m_signatureStrokes.clear();
    // The document is shown continuously from the first page.
    m_twoPage = m_twoPageButton && m_twoPageButton->isChecked();
    m_canvas->setTwoPage(m_twoPage);
    m_canvas->setModel(&m_model);
    m_canvas->setPageIndex(0);
    m_canvas->clearSelection();
    m_fitWidth = true;
    m_loading = false;
    setDocumentEnabled(true);
    updateTitle();
    updatePageLabel();
    updateThumbnails();
    syncThumbnailSelection();
    updateControlsState();
    if (m_scroll) {
        m_canvas->setViewportWidth(m_scroll->viewport()->width());
        m_programmaticScroll = true;
        m_scroll->verticalScrollBar()->setValue(0);
        m_scroll->horizontalScrollBar()->setValue(0);
        m_programmaticScroll = false;
    }
    updateFitWidth();
    scrollToPage(0);
    QTimer::singleShot(60, this, [this] {
        if (m_fitWidth && hasDocument()) {
            updateFitWidth();
            scrollToPage(m_pageIndex);
        }
    });
    emit statusMessage(restored
                               ? QStringLiteral("Opened %1 · restored your annotations").arg(displayName())
                               : QStringLiteral("Opened %1 · %2 page%3").arg(displayName())
                                         .arg(m_model.pages().size())
                                         .arg(m_model.pages().size() == 1 ? QString() : QStringLiteral("s")));
    emit documentTitleChanged(displayName());
    return true;
}

bool PdfEditorWidget::save()
{
    if (!hasDocument())
        return false;
    const QString target = m_model.filePath();
    QString error;
    // A big book takes many seconds to write: say so and show a busy cursor.
    emit statusMessage(QStringLiteral("Saving %1\u2026").arg(displayName()));
    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    const bool exported = PdfExporter::exportDocument(m_model, target, &error);
    QGuiApplication::restoreOverrideCursor();
    if (!exported) {
        emit statusMessage(error);
        return false;
    }
    rebaseToSavedFile(target);
    emit statusMessage(QStringLiteral("Saved %1").arg(displayName()));
    return true;
}

bool PdfEditorWidget::saveAs(const QString &path)
{
    if (!hasDocument() || path.isEmpty())
        return false;
    const QString target = QFileInfo(path).absoluteFilePath();
    QString error;
    emit statusMessage(QStringLiteral("Saving %1\u2026").arg(QFileInfo(target).fileName()));
    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    const bool exported = PdfExporter::exportDocument(m_model, target, &error);
    QGuiApplication::restoreOverrideCursor();
    if (!exported) {
        emit statusMessage(error);
        return false;
    }
    // The copy now holds every annotation. Make it the current file and start
    // from its pages, so later edits never stack onto what is already saved.
    rebaseToSavedFile(target);
    updateTitle();
    emit statusMessage(QStringLiteral("Saved a copy as %1").arg(displayName()));
    return true;
}

void PdfEditorWidget::rebaseToSavedFile(const QString &path)
{
    const QString absolute = QFileInfo(path).absoluteFilePath();
    const int keepPage = m_pageIndex;
    const bool keepFit = m_fitWidth;
    const double keepZoom = m_zoom;
    const QString sidecar = absolute + QStringLiteral(".cfstudy.json");
    if (QFileInfo::exists(sidecar)) {
        QFile::setPermissions(sidecar, QFile::permissions(sidecar) | QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        for (int attempt = 0; attempt < 5 && QFileInfo::exists(sidecar); ++attempt) {
            QFile::remove(sidecar);
            if (!QFileInfo::exists(sidecar))
                break;
            QThread::msleep(40);
        }
        if (QFileInfo::exists(sidecar))
            qWarning("PdfEditorWidget: could not remove sidecar %s", qPrintable(sidecar));
    }
    PdfDocumentModel fresh;
    QString error;
    // The exported PDF already holds every annotation and page rotation.
    // Reload it as the new base so a second Save can never apply them twice.
    if (!fresh.loadPdfBase(absolute, &error)) {
        emit statusMessage(QStringLiteral("Saved, but the new file could not be reloaded: %1").arg(error));
        return;
    }
    m_model = std::move(fresh);
    m_pageIndex = std::clamp(keepPage, 0, int(m_model.pages().size()) - 1);
    m_undoStack.clear();
    m_redoStack.clear();
    m_signatureStrokes.clear();
    clearSearchState();
    m_canvas->setTwoPage(m_twoPage);
    m_canvas->setModel(&m_model);
    m_canvas->setPageIndex(m_pageIndex);
    m_canvas->clearSelection();
    updateThumbnails();
    if (keepFit) {
        m_fitWidth = true;
        updateFitWidth();
    } else {
        m_zoom = keepZoom;
        m_canvas->setZoom(m_zoom);
        updateZoomLabel();
    }
    scrollToPage(m_pageIndex);
    updatePageLabel();
    updateControlsState();
    updateTitle();
}

bool PdfEditorWidget::goToPage(int index)
{
    if (!hasDocument() || index < 0 || index >= m_model.pages().size())
        return false;
    setCurrentPage(index);
    return true;
}

int PdfEditorWidget::pageCount() const
{
    return hasDocument() ? int(m_model.pages().size()) : 0;
}

int PdfEditorWidget::renderedThumbnailCount() const
{
    int done = 0;
    for (bool rendered : m_thumbRendered) {
        if (rendered)
            ++done;
    }
    return done;
}

bool PdfEditorWidget::exportCopy(const QString &path)
{
    if (!hasDocument() || path.isEmpty())
        return false;
    QString error;
    emit statusMessage(QStringLiteral("Exporting %1\u2026").arg(QFileInfo(path).fileName()));
    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    const bool exported = PdfExporter::exportDocument(m_model, path, &error);
    QGuiApplication::restoreOverrideCursor();
    if (!exported) {
        emit statusMessage(error);
        return false;
    }
    emit statusMessage(QStringLiteral("Exported %1").arg(QFileInfo(path).fileName()));
    return true;
}

bool PdfEditorWidget::maybeSaveAnnotations()
{
    if (!hasDocument())
        return true;
    return m_model.saveSidecar();
}

void PdfEditorWidget::addToolbarWidget(QWidget *widget)
{
    if (!widget)
        return;
    // The shell toggles belong in the top row on the right, next to the page
    // toggles, so they never disappear with the navigation sidebar.
    if (m_headerLayout)
        m_headerLayout->addWidget(widget);
    else if (m_toolbarLayout)
        m_toolbarLayout->addWidget(widget);
}

void PdfEditorWidget::setThumbnailSidebarVisible(bool visible)
{
    if (!m_thumbsPanel)
        return;
    m_thumbsPanel->setVisible(visible);
    if (visible) {
        QTimer::singleShot(0, this, [this] { ensureVisibleThumbnails(); });
    }
    if (m_fitWidth && hasDocument()) {
        QTimer::singleShot(0, this, [this] {
            if (m_fitWidth && hasDocument())
                updateFitWidth();
        });
    }
}

bool PdfEditorWidget::isThumbnailSidebarVisible() const
{
    return m_thumbsPanel && !m_thumbsPanel->isHidden();
}

void PdfEditorWidget::setCurrentPage(int index)
{
    if (!hasDocument())
        return;
    const int count = m_model.pages().size();
    const int clamped = std::clamp(index, 0, count - 1);
    m_pageIndex = clamped;
    m_canvas->setPageIndex(m_pageIndex);
    if (m_fitWidth)
        updateFitWidth();
    scrollToPage(m_pageIndex);
    updatePageLabel();
    syncThumbnailSelection();
    ensureVisibleThumbnails();
}

// Scroll the continuous view so that a page starts just under the toolbar.
void PdfEditorWidget::scrollToPage(int index)
{
    if (!m_canvas || !m_scroll || !hasDocument())
        return;
    const QRectF r = m_canvas->pageRectFor(index);
    if (r.isEmpty())
        return;
    m_programmaticScroll = true;
    QScrollBar *vbar = m_scroll->verticalScrollBar();
    const int targetY = std::max(0, int(std::floor(r.top())) - 8);
    vbar->setValue(std::clamp(targetY, 0, vbar->maximum()));
    QScrollBar *hbar = m_scroll->horizontalScrollBar();
    const int viewWidth = m_scroll->viewport()->width();
    const int targetX = m_canvas->width() > viewWidth ? (m_canvas->width() - viewWidth) / 2 : 0;
    hbar->setValue(std::clamp(targetX, 0, hbar->maximum()));
    m_programmaticScroll = false;
}

// Follow the scroll position: the page that reaches the top third of the
// viewport becomes the current page.
void PdfEditorWidget::onScrollChanged()
{
    if (m_programmaticScroll || m_loading || !hasDocument() || !m_scroll || !m_canvas)
        return;
    const int viewWidth = m_scroll->viewport()->width();
    const int viewHeight = m_scroll->viewport()->height();
    const QPointF probe(m_scroll->horizontalScrollBar()->value() + viewWidth * 0.5,
                        m_scroll->verticalScrollBar()->value() + std::min(double(viewHeight) * 0.35, 140.0));
    int idx = m_canvas->pageIndexAt(probe);
    if (idx < 0)
        idx = m_canvas->firstPageAtY(probe.y());
    if (idx < 0 || idx >= m_model.pages().size() || idx == m_pageIndex)
        return;
    m_pageIndex = idx;
    m_canvas->setPrimaryPage(idx);
    updatePageLabel();
    syncThumbnailSelection();
    // Thumbnail rendering is short but not free: while the page is scrolling
    // wait until the scroll rests, so scrolling stays perfectly smooth.
    if (m_thumbDelay)
        m_thumbDelay->start();
}

void PdfEditorWidget::setTwoPageMode(bool on)
{
    if (m_twoPage == on)
        return;
    m_twoPage = on;
    if (m_twoPageButton && m_twoPageButton->isChecked() != on) {
        const QSignalBlocker blocker(m_twoPageButton);
        m_twoPageButton->setChecked(on);
    }
    const bool oldGuard = m_programmaticScroll;
    m_programmaticScroll = true;
    if (m_canvas)
        m_canvas->setTwoPage(on);
    if (m_fitWidth)
        updateFitWidth();
    if (hasDocument()) {
        updatePageLabel();
        scrollToPage(m_pageIndex);
    }
    m_programmaticScroll = oldGuard;
}

void PdfEditorWidget::updateThumbnails()
{
    if (!m_thumbList)
        return;
    const QSignalBlocker blocker(m_thumbList);
    m_thumbList->clear();
    m_thumbRendered.clear();
    m_thumbPending.clear();
    if (!hasDocument())
        return;

    // Only blank rows are created here. The page pictures are drawn when a
    // row scrolls into view, so a 1000-page book opens at once and keeps its
    // memory flat.
    const int count = m_model.pages().size();
    m_thumbRendered.fill(false, count);
    for (int i = 0; i < count; ++i) {
        auto *item = new QListWidgetItem(m_thumbPlaceholder, QString::number(i + 1));
        item->setTextAlignment(Qt::AlignHCenter | Qt::AlignBottom);
        item->setSizeHint(QSize(120, 162));
        item->setData(Qt::UserRole, m_model.pages()[i].id);
        m_thumbList->addItem(item);
    }
    syncThumbnailSelection();
    ensureVisibleThumbnails();
}

void PdfEditorWidget::ensureVisibleThumbnails()
{
    if (!m_thumbList || !m_thumbList->isVisible() || !hasDocument() || m_thumbRendered.isEmpty())
        return;
    const int count = int(m_model.pages().size());
    QVector<int> rows;
    const auto addRange = [&](int from, int to) {
        from = std::clamp(from, 0, count - 1);
        to = std::clamp(to, 0, count - 1);
        for (int r = from; r <= to; ++r) {
            if (!rows.contains(r))
                rows.push_back(r);
        }
    };
    const QModelIndex top = m_thumbList->indexAt(QPoint(8, 4));
    const QModelIndex bottom = m_thumbList->indexAt(QPoint(8, std::max(8, m_thumbList->viewport()->height() - 4)));
    if (top.isValid())
        addRange(top.row() - 1, (bottom.isValid() ? bottom.row() : top.row()) + 1);
    else
        addRange(0, 3);
    addRange(m_pageIndex - 2, m_pageIndex + 2);
    std::sort(rows.begin(), rows.end());
    for (int r : rows) {
        if (r >= 0 && r < m_thumbRendered.size() && !m_thumbRendered[r] && !m_thumbPending.contains(r))
            m_thumbPending.push_back(r);
    }
    if (!m_thumbPending.isEmpty())
        scheduleThumbWork();
}

void PdfEditorWidget::scheduleThumbWork()
{
    if (m_thumbScheduled)
        return;
    m_thumbScheduled = true;
    QTimer::singleShot(0, this, [this] {
        m_thumbScheduled = false;
        processThumbWork();
    });
}

void PdfEditorWidget::processThumbWork()
{
    // One thumbnail per event-loop turn keeps the window clickable while a
    // whole shelf of thumbnails is drawn.
    while (!m_thumbPending.isEmpty()) {
        const int row = m_thumbPending.takeFirst();
        if (row < 0 || row >= m_thumbRendered.size() || m_thumbRendered.at(row))
            continue;
        renderThumbnail(row);
        break;
    }
    if (!m_thumbPending.isEmpty())
        scheduleThumbWork();
}

void PdfEditorWidget::trimThumbnailCache()
{
    // Thumbnails far away from the current page are dropped again so reading
    // through a 1000-page book does not grow memory without a limit.
    constexpr int kKeep = 300;
    int count = renderedThumbnailCount();
    if (count <= kKeep)
        return;
    const int keepFrom = std::max(0, m_pageIndex - 30);
    const int keepTo = std::min(int(m_thumbRendered.size()) - 1, m_pageIndex + 30);
    for (int r = 0; r < m_thumbRendered.size() && count > kKeep - 20; ++r) {
        if (!m_thumbRendered.at(r) || (r >= keepFrom && r <= keepTo))
            continue;
        m_thumbRendered[r] = false;
        if (QListWidgetItem *item = m_thumbList ? m_thumbList->item(r) : nullptr)
            item->setIcon(m_thumbPlaceholder);
        --count;
    }
}

void PdfEditorWidget::renderThumbnail(int row)
{
    if (!m_thumbList || !hasDocument() || row < 0 || row >= m_model.pages().size()
        || row >= m_thumbList->count() || row >= m_thumbRendered.size() || m_thumbRendered[row])
        return;
    const PdfPageRef &pageRef = m_model.pages()[row];
    auto doc = m_model.documentFor(pageRef.sourcePath);
    std::unique_ptr<Poppler::Page> page;
    if (doc && pageRef.sourcePage >= 0 && pageRef.sourcePage < doc->numPages())
        page = doc->page(pageRef.sourcePage);
    const QSizeF size = m_model.displayedSize(pageRef);
    constexpr double kDpr = 2.0;
    // Logical icon canvas 108x146; page box 98x132.
    QPixmap pixmap(QSize(int(108 * kDpr), int(146 * kDpr)));
    pixmap.setDevicePixelRatio(kDpr);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    const QRectF shadow(7, 6, 96, 126);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(24, 40, 68, 22));
    p.drawRoundedRect(shadow.translated(0, 1.5), 5, 5);
    const QRectF pageBox(6, 5, 96, 126);
    p.setBrush(Qt::white);
    p.drawRoundedRect(pageBox, 4, 4);
    p.setPen(QPen(QColor(QStringLiteral("#D5DEEC")), 0.8));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(pageBox, 4, 4);

    if (page && !size.isEmpty()) {
        const double fit = std::min((pageBox.width() - 8) / size.width(),
                                    (pageBox.height() - 8) / size.height());
        const double dpi = 72.0 * fit * kDpr;
        QImage image = page->renderToImage(dpi, dpi, -1, -1, -1, -1, popplerRotation(pageRef.rotation));
        if (!image.isNull()) {
            image.setDevicePixelRatio(kDpr);
            const QSizeF logical(image.width() / kDpr, image.height() / kDpr);
            QRectF target(QPointF(0, 0), logical);
            target.moveCenter(pageBox.center());
            p.save();
            p.setClipRect(pageBox.adjusted(2, 2, -2, -2));
            p.drawImage(target, image);
            p.restore();
        }
    }
    p.end();
    m_thumbRendered[row] = true;
    if (QListWidgetItem *item = m_thumbList->item(row))
        item->setIcon(QIcon(pixmap));
    trimThumbnailCache();
}

void PdfEditorWidget::syncThumbnailSelection()
{
    if (!m_thumbList || !hasDocument())
        return;
    const QSignalBlocker blocker(m_thumbList);
    const bool oldSync = m_syncingThumbs;
    m_syncingThumbs = true;
    if (m_pageIndex >= 0 && m_pageIndex < m_thumbList->count())
        m_thumbList->setCurrentRow(m_pageIndex);
    m_syncingThumbs = oldSync;
}

void PdfEditorWidget::refreshAfterChange(bool rebuildThumbnails)
{
    if (!hasDocument())
        return;
    if (rebuildThumbnails) {
        updateThumbnails();
        ++m_searchGeneration;
        m_searchQueue.clear();
        m_searchMatches.clear();
        m_searchText.clear();
        m_lastSearchPage = -1;
        if (m_searchInfo)
            m_searchInfo->clear();
        m_canvas->setSearchMatches({});
    }
    const bool oldGuard = m_programmaticScroll;
    m_programmaticScroll = true;
    m_canvas->refreshRender(false);
    if (hasDocument())
        scrollToPage(m_pageIndex);
    m_programmaticScroll = oldGuard;
    updatePageLabel();
    updateControlsState();
    m_model.saveSidecar();
}

void PdfEditorWidget::afterCanvasChanged()
{
    if (!hasDocument())
        return;
    m_model.saveSidecar();
    updateControlsState();
}

void PdfEditorWidget::chooseTool(int toolId)
{
    auto tool = PdfPageCanvas::Tool(toolId);
    if (m_canvas) {
        // Back to the pen's stroke width: the eraser may have left its own here.
        m_canvas->setStrokeWidth(tool == PdfPageCanvas::Tool::Signature ? std::max(1.8, m_strokeWidth) : m_strokeWidth);
        if (tool == PdfPageCanvas::Tool::Signature)
            m_canvas->setColor(QColor(QStringLiteral("#1B1F2A")));
        else
            m_canvas->setColor(m_color);
        m_canvas->setTool(tool);
    }
    // A text button was clicked: put every pen back into the tray.
    if (m_penTray && m_penTray->activeIndex() != -1)
        m_penTray->setActiveIndex(-1);
    if (m_toolGroup) {
        QAbstractButton *b = m_toolGroup->button(toolId);
        if (b && !b->isChecked()) {
            m_toolGroup->setExclusive(false);
            for (QAbstractButton *other : m_toolGroup->buttons())
                other->setChecked(other == b);
            m_toolGroup->setExclusive(true);
        }
    }
}

void PdfEditorWidget::pickPen(int index)
{
    if (!m_penTray || index < 0 || index >= m_penTray->count())
        return;
    m_penTray->setActiveIndex(index);
    // The pen is the active tool now: uncheck the plain tool buttons.
    if (m_toolGroup && m_toolGroup->checkedButton()) {
        m_toolGroup->setExclusive(false);
        for (QAbstractButton *b : m_toolGroup->buttons())
            b->setChecked(false);
        m_toolGroup->setExclusive(true);
    }
    applyPen(index);
}

void PdfEditorWidget::applyPen(int index)
{
    if (!m_penTray || !m_canvas)
        return;
    const PenTray::PenInfo &pen = m_penTray->pen(index);
    switch (pen.kind) {
    case PenTray::Kind::Pen:
        m_color = pen.color;
        m_strokeWidth = pen.width;
        m_canvas->setColor(m_color);
        m_canvas->setStrokeWidth(m_strokeWidth);
        m_canvas->setTool(PdfPageCanvas::Tool::Ink);
        break;
    case PenTray::Kind::Highlighter:
        m_color = pen.color;
        m_canvas->setColor(m_color);
        m_canvas->setTool(PdfPageCanvas::Tool::Highlight);
        break;
    case PenTray::Kind::Eraser:
        // The eraser diameter travels as the stroke width; m_strokeWidth keeps
        // the last pen width for the next tool.
        m_canvas->setStrokeWidth(pen.width);
        m_canvas->setTool(PdfPageCanvas::Tool::Eraser);
        break;
    }
}

PdfEditorWidget::Snapshot PdfEditorWidget::makeSnapshot() const
{
    Snapshot s;
    // Deep copies: a Qt implicit-sharing copy would still see later edits made
    // through the canvas's raw annotation pointer, corrupting the undo entry.
    s.pages.reserve(m_model.pages().size());
    for (const PdfPageRef &p : m_model.pages())
        s.pages.push_back(p);
    s.annotations.reserve(m_model.annotations().size());
    for (const PdfAnnotation &a : m_model.annotations())
        s.annotations.push_back(a);
    s.nextPageId = m_model.nextPageId;
    s.nextAnnotationId = m_model.nextAnnotationId;
    s.pageIndex = m_pageIndex;
    return s;
}

void PdfEditorWidget::pushUndo()
{
    if (!hasDocument())
        return;
    m_undoStack.push_back(makeSnapshot());
    while (m_undoStack.size() > 60)
        m_undoStack.removeFirst();
    m_redoStack.clear();
    updateControlsState();
}

void PdfEditorWidget::restoreSnapshot(const Snapshot &snap)
{
    if (snap.pages.isEmpty())
        return;
    m_model.pagesRef() = snap.pages;
    m_model.annotationsRef() = snap.annotations;
    m_model.nextPageId = snap.nextPageId;
    m_model.nextAnnotationId = snap.nextAnnotationId;
    m_pageIndex = std::clamp(snap.pageIndex, 0, int(m_model.pages().size()) - 1);
    m_canvas->setTwoPage(m_twoPage);
    m_canvas->setModel(&m_model);
    m_canvas->setPageIndex(m_pageIndex);
    m_canvas->clearSelection();
    if (m_fitWidth)
        updateFitWidth();
    scrollToPage(m_pageIndex);
    updateThumbnails();
    updatePageLabel();
    updateControlsState();
    m_searchMatches.clear();
    m_searchText.clear();
    m_lastSearchPage = -1;
    m_canvas->setSearchMatches({});
    if (m_searchInfo)
        m_searchInfo->clear();
    m_model.saveSidecar();
}

void PdfEditorWidget::undo()
{
    if (m_undoStack.isEmpty() || !hasDocument())
        return;
    m_redoStack.push_back(makeSnapshot());
    const Snapshot snap = m_undoStack.takeLast();
    restoreSnapshot(snap);
    emit statusMessage(QStringLiteral("Undone"));
}

void PdfEditorWidget::redo()
{
    if (m_redoStack.isEmpty() || !hasDocument())
        return;
    m_undoStack.push_back(makeSnapshot());
    const Snapshot snap = m_redoStack.takeLast();
    restoreSnapshot(snap);
    emit statusMessage(QStringLiteral("Redone"));
}

void PdfEditorWidget::rotateCurrentPage()
{
    if (!hasDocument())
        return;
    pushUndo();
    m_canvas->clearSelection();
    m_model.rotatePageClockwise(m_pageIndex);
    m_canvas->setPageIndex(m_pageIndex);
    if (m_fitWidth)
        updateFitWidth();
    refreshAfterChange(true);
    emit statusMessage(QStringLiteral("Rotated page %1").arg(m_pageIndex + 1));
}

void PdfEditorWidget::deleteCurrentPage()
{
    if (!hasDocument())
        return;
    if (m_model.pages().size() <= 1) {
        emit statusMessage(QStringLiteral("A PDF needs at least one page."));
        return;
    }
    pushUndo();
    const int removedId = m_model.pages()[m_pageIndex].id;
    m_model.pagesRef().removeAt(m_pageIndex);
    QVector<PdfAnnotation> &anns = m_model.annotationsRef();
    anns.erase(std::remove_if(anns.begin(), anns.end(),
                              [removedId](const PdfAnnotation &a) { return a.pageId == removedId; }),
               anns.end());
    m_pageIndex = std::clamp(m_pageIndex, 0, int(m_model.pages().size()) - 1);
    m_canvas->setPageIndex(m_pageIndex);
    refreshAfterChange(true);
    emit statusMessage(QStringLiteral("Deleted page · %1 pages left").arg(m_model.pages().size()));
}

void PdfEditorWidget::moveCurrentPage(int delta)
{
    if (!hasDocument())
        return;
    const int target = m_pageIndex + delta;
    if (target < 0 || target >= m_model.pages().size())
        return;
    pushUndo();
    QVector<PdfPageRef> &pages = m_model.pagesRef();
    std::swap(pages[m_pageIndex], pages[target]);
    m_pageIndex = target;
    m_canvas->setPageIndex(m_pageIndex);
    refreshAfterChange(true);
    emit statusMessage(QStringLiteral("Moved page to position %1").arg(m_pageIndex + 1));
}

void PdfEditorWidget::insertPdf()
{
    if (!hasDocument())
        return;
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Insert PDF"), QString(),
                                                      QStringLiteral("PDF files (*.pdf);;All files (*)"));
    if (path.isEmpty())
        return;
    const Snapshot before = makeSnapshot();
    QString error;
    if (!m_model.appendPdf(path, &error)) {
        emit statusMessage(error);
        return;
    }
    m_undoStack.push_back(before);
    while (m_undoStack.size() > 60)
        m_undoStack.removeFirst();
    m_redoStack.clear();
    refreshAfterChange(true);
    emit statusMessage(QStringLiteral("Inserted %1 pages from %2").arg(m_model.pages().size() - before.pages.size())
                               .arg(QFileInfo(path).fileName()));
}

void PdfEditorWidget::extractPages()
{
    if (!hasDocument())
        return;
    bool ok = false;
    const QString range = QInputDialog::getText(
            this, QStringLiteral("Extract pages"),
            QStringLiteral("Pages to save (for example 1-3,5):"), QLineEdit::Normal,
            QString::number(m_pageIndex + 1), &ok);
    if (!ok || range.trimmed().isEmpty())
        return;
    QVector<int> indices;
    if (!parsePageRange(range, m_model.pages().size(), &indices)) {
        emit statusMessage(QStringLiteral("Invalid page range. Use numbers like 1-3,5."));
        return;
    }
    const QString suggested = QFileInfo(filePath()).absolutePath() + QLatin1Char('/')
            + QFileInfo(filePath()).completeBaseName() + QStringLiteral("-pages.pdf");
    QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Save extracted pages"), suggested,
                                                QStringLiteral("PDF files (*.pdf)"));
    if (path.isEmpty())
        return;
    if (!path.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive))
        path += QStringLiteral(".pdf");
    PdfDocumentModel subset = m_model;
    QVector<PdfPageRef> pages;
    for (int index : indices)
        pages.push_back(m_model.pages().value(index));
    subset.pagesRef() = pages;
    QString error;
    if (!PdfExporter::exportDocument(subset, path, &error)) {
        emit statusMessage(error);
        return;
    }
    emit statusMessage(QStringLiteral("Extracted %1 pages to %2").arg(pages.size()).arg(QFileInfo(path).fileName()));
}

void PdfEditorWidget::clearSearchState()
{
    ++m_searchGeneration;
    m_searchQueue.clear();
    m_searchMatches.clear();
    m_searchText.clear();
    m_lastSearchPage = -1;
    if (m_searchEdit)
        m_searchEdit->clear();
    if (m_searchInfo)
        m_searchInfo->clear();
    if (m_canvas)
        m_canvas->setSearchMatches({});
}

void PdfEditorWidget::advanceSearch()
{
    if (!hasDocument() || m_searchMatches.isEmpty())
        return;
    const int count = int(m_model.pages().size());
    const int start = m_lastSearchPage >= 0 ? (m_lastSearchPage + 1) % count : m_pageIndex;
    for (int k = 0; k < count; ++k) {
        const int idx = (start + k) % count;
        if (!m_searchMatches.contains(m_model.pages()[idx].id))
            continue;
        m_lastSearchPage = idx;
        m_canvas->setSearchMatches(m_searchMatches);
        setCurrentPage(idx);
        return;
    }
}

void PdfEditorWidget::runSearch()
{
    if (!hasDocument())
        return;
    const QString text = m_searchEdit->text().trimmed();
    if (text.isEmpty()) {
        clearSearchState();
        m_canvas->setSearchMatches({});
        return;
    }
    // Enter again with the same text jumps to the next page with a match.
    if (text == m_searchText && m_searchQueue.isEmpty() && !m_searchMatches.isEmpty()) {
        advanceSearch();
        return;
    }
    ++m_searchGeneration;
    m_searchText = text;
    m_lastSearchPage = -1;
    m_searchMatches.clear();
    m_searchQueue.clear();
    m_searchQueue.reserve(m_model.pages().size());
    for (int i = 0; i < m_model.pages().size(); ++i)
        m_searchQueue.push_back(i);
    m_canvas->setSearchMatches({});
    m_searchInfo->setText(QStringLiteral("Searching\u2026"));
    const quint64 generation = m_searchGeneration;
    QTimer::singleShot(0, this, [this, generation] { searchChunk(generation); });
}

void PdfEditorWidget::searchChunk(quint64 generation)
{
    if (generation != m_searchGeneration || !hasDocument())
        return;
    QElapsedTimer timer;
    timer.start();
    const int count = int(m_model.pages().size());
    // Work in short slices so the window answers clicks and scrolling even
    // while a 1000-page book is being searched.
    while (!m_searchQueue.isEmpty()) {
        const int idx = m_searchQueue.takeFirst();
        if (idx < 0 || idx >= count)
            continue;
        const PdfPageRef &pageRef = m_model.pages()[idx];
        auto doc = m_model.documentFor(pageRef.sourcePath);
        if (doc && pageRef.sourcePage >= 0 && pageRef.sourcePage < doc->numPages()) {
            std::unique_ptr<Poppler::Page> page = doc->page(pageRef.sourcePage);
            if (page) {
                const QList<QRectF> matches = page->search(m_searchText, Poppler::Page::IgnoreCase,
                                                            popplerRotation(pageRef.rotation));
                if (!matches.isEmpty())
                    m_searchMatches.insert(pageRef.id, matches.toVector());
            }
        }
        if (timer.elapsed() >= 25)
            break;
    }
    if (!m_searchQueue.isEmpty()) {
        m_searchInfo->setText(QStringLiteral("Searching\u2026 %1%")
                                      .arg(100 * (count - m_searchQueue.size()) / std::max(1, count)));
        QTimer::singleShot(0, this, [this, generation] { searchChunk(generation); });
        return;
    }
    int total = 0;
    for (auto it = m_searchMatches.constBegin(); it != m_searchMatches.constEnd(); ++it)
        total += it.value().size();
    m_canvas->setSearchMatches(m_searchMatches);
    if (total == 0) {
        m_searchInfo->setText(QStringLiteral("No matches"));
        m_canvas->setSearchMatches({});
        emit statusMessage(QStringLiteral("No matches for \"%1\"").arg(m_searchText));
        return;
    }
    m_lastSearchPage = -1;
    advanceSearch();
    m_searchInfo->setText(QStringLiteral("%1 on %2 page%3")
                                  .arg(total)
                                  .arg(m_searchMatches.size())
                                  .arg(m_searchMatches.size() == 1 ? QString() : QStringLiteral("s")));
}

void PdfEditorWidget::addAnnotation(PdfAnnotation annotation)
{
    if (!hasDocument() || m_pageIndex < 0 || m_pageIndex >= m_model.pages().size())
        return;
    pushUndo();
    annotation.id = m_model.nextAnnotationId++;
    annotation.pageId = m_model.pages()[m_pageIndex].id;
    m_model.annotationsRef().push_back(annotation);
    m_canvas->selectAnnotation(annotation.id);
    afterCanvasChanged();
    m_canvas->update();
}

void PdfEditorWidget::onTextRequested(int annotationType, const QPointF &pagePoint)
{
    if (!hasDocument())
        return;
    const PdfPageRef &pageRef = m_model.pages()[m_pageIndex];
    const QSizeF pageSize = m_model.displayedSize(pageRef);
    PdfAnnotation ann;
    ann.type = annotationType == int(PdfAnnotationType::Note) ? PdfAnnotationType::Note
                                                              : PdfAnnotationType::TextBox;
    if (ann.type == PdfAnnotationType::Note) {
        bool ok = false;
        const QString text = QInputDialog::getMultiLineText(
                this, QStringLiteral("Sticky note"), QStringLiteral("Note text:"), QString(), &ok).trimmed();
        if (!ok || text.isEmpty())
            return;
        ann.text = text;
        ann.color = QColor(QStringLiteral("#FFE066"));
        ann.fontSize = 10.5;
        const double w = 150.0;
        const double h = 66.0;
        ann.rect = QRectF(std::clamp(pagePoint.x(), 2.0, std::max(2.0, pageSize.width() - w - 2.0)),
                          std::clamp(pagePoint.y(), 2.0, std::max(2.0, pageSize.height() - h - 2.0)), w, h);
    } else {
        bool ok = false;
        const QString text = QInputDialog::getMultiLineText(
                this, QStringLiteral("Text box / fill form"),
                QStringLiteral("Text to place on the page:"), QString(), &ok).trimmed();
        if (!ok || text.isEmpty())
            return;
        ann.text = text;
        ann.color = m_color.lightnessF() > 0.72 ? QColor(QStringLiteral("#1B1F2A")) : m_color;
        ann.fontSize = 11.0;
        int longest = 0;
        const QStringList lines = text.split(QLatin1Char('\n'));
        for (const QString &line : lines)
            longest = std::max(longest, int(line.size()));
        const double w = std::clamp(longest * ann.fontSize * 0.58 + 14.0, 64.0, 280.0);
        const double h = std::clamp(double(lines.size()) * ann.fontSize * 1.34 + 11.0, 24.0, 260.0);
        const double x = std::clamp(pagePoint.x(), 2.0, std::max(2.0, pageSize.width() - w - 2.0));
        const double y = std::clamp(pagePoint.y() - h * 0.55, 2.0, std::max(2.0, pageSize.height() - h - 2.0));
        ann.rect = QRectF(x, y, w, h);
    }
    addAnnotation(ann);
    emit statusMessage(ann.type == PdfAnnotationType::Note ? QStringLiteral("Sticky note added")
                                                           : QStringLiteral("Text box added"));
}

void PdfEditorWidget::onSignatureRequested(const QPointF &pagePoint)
{
    if (!hasDocument())
        return;
    if (m_signatureStrokes.isEmpty()) {
        SignatureDialog dialog(this);
        if (dialog.exec() != QDialog::Accepted || dialog.isEmpty())
            return;
        m_signatureStrokes = dialog.normalizedStrokes();
    }
    const QSizeF pageSize = m_model.displayedSize(m_model.pages()[m_pageIndex]);
    const double w = std::min(160.0, std::max(80.0, pageSize.width() - 8.0));
    const double h = 56.0;
    PdfAnnotation ann;
    ann.type = PdfAnnotationType::Signature;
    ann.color = QColor(QStringLiteral("#1B1F2A"));
    ann.width = 1.8;
    ann.strokes = m_signatureStrokes;
    ann.rect = QRectF(std::clamp(pagePoint.x(), 2.0, std::max(2.0, pageSize.width() - w - 2.0)),
                      std::clamp(pagePoint.y(), 2.0, std::max(2.0, pageSize.height() - h - 2.0)), w, h);
    addAnnotation(ann);
    m_signatureStrokes.clear();
    emit statusMessage(QStringLiteral("Signature placed"));
}

void PdfEditorWidget::deleteSelectedAnnotation()
{
    if (m_canvas && m_canvas->selectedId() != -1) {
        QKeyEvent event(QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier);
        QCoreApplication::sendEvent(m_canvas, &event);
    }
}

void PdfEditorWidget::dragEnterEvent(QDragEnterEvent *event)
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

void PdfEditorWidget::dropEvent(QDropEvent *event)
{
    if (!event->mimeData()->hasUrls())
        return;
    for (const QUrl &url : event->mimeData()->urls()) {
        if (url.isLocalFile() && url.toLocalFile().endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive)) {
            event->acceptProposedAction();
            openPdf(url.toLocalFile());
            return;
        }
    }
}
