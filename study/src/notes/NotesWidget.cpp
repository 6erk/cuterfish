#include "NotesWidget.h"

#include "FlowLayout.h"
#include "LatexRenderer.h"
#include "MarkdownExport.h"
#include "MathSyntax.h"
#include "Icons.h"
#include "../ui/SmoothScroll.h"
#include "../ui/Theme.h"

#include <QAbstractItemView>
#include <QContextMenuEvent>
#include <QMouseEvent>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QEvent>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QInputDialog>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMap>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QScreen>
#include <QSaveFile>
#include <QScrollBar>
#include <QSettings>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStyle>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>
#include <QTextFrame>
#include <QTextList>
#include <QTextListFormat>
#include <QTextTable>
#include <QTextImageFormat>
#include <QTextOption>
#include <QTimer>
#include <QToolButton>
#include <QPaintEvent>
#include <QPainter>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <functional>
#include <system_error>
#include <thread>

// ------------------------------------------------------- NotesTreeWidget

NotesTreeWidget::NotesTreeWidget(QWidget *parent)
    : QTreeWidget(parent)
{
}

void NotesTreeWidget::paintEvent(QPaintEvent *event)
{
    QTreeWidget::paintEvent(event);
    if (!model() || !selectionModel())
        return;
    QPainter p(viewport());
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor side = Theme::sidebar(); // notesTreePanel background
    const int step = indentation();
    for (QModelIndex idx = model()->index(0, 0); idx.isValid(); idx = indexBelow(idx)) {
        const QRect vr = visualRect(idx);
        if (vr.isEmpty())
            continue;
        // The native row fill leaks into the indent strip; repaint that strip
        // with the panel colour so the selection is one clean capsule.
        if (selectionModel()->isSelected(idx))
            p.fillRect(QRect(0, vr.top(), vr.left(), vr.height()), side);
        if (!model()->hasChildren(idx))
            continue;
        const bool expanded = isExpanded(idx);
        const QPointF c(vr.left() - step / 2.0, vr.top() + vr.height() / 2.0);
        p.setPen(QPen(Theme::muted(), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        if (expanded) {
            p.drawLine(QPointF(c.x() - 4.0, c.y() - 2.0), QPointF(c.x(), c.y() + 2.0));
            p.drawLine(QPointF(c.x(), c.y() + 2.0), QPointF(c.x() + 4.0, c.y() - 2.0));
        } else {
            p.drawLine(QPointF(c.x() - 2.0, c.y() - 4.0), QPointF(c.x() + 2.0, c.y()));
            p.drawLine(QPointF(c.x() + 2.0, c.y()), QPointF(c.x() - 2.0, c.y() + 4.0));
        }
    }
}

namespace {

constexpr int NoteRelRole = Qt::UserRole;
constexpr int ItemKindRole = Qt::UserRole + 1;
constexpr int DirRelRole = Qt::UserRole + 2;

QFont uiFont(int pixelSize, QFont::Weight weight = QFont::Normal)
{
    static const QStringList families = QFontDatabase::families();
    QString family = QStringLiteral("Inter");
    if (!families.contains(family)) {
        family = families.contains(QStringLiteral("Noto Sans")) ? QStringLiteral("Noto Sans")
                                                                 : QStringLiteral("DejaVu Sans");
    }
    QFont font(family);
    font.setPixelSize(pixelSize);
    font.setWeight(weight);
    font.setStyleStrategy(QFont::PreferAntialias);
    return font;
}

// Heading sizes, scaled from the user's body text size (14 px -> 26/21/17/...).
int headingFontPx(int basePx, int level)
{
    static const int sizes[] = {26, 21, 17, 15, 14, 13};
    return std::max(8, int(std::lround(double(sizes[qBound(0, level - 1, 5)]) * double(basePx) / 14.0)));
}

// The notes stylesheet follows the system light/dark mode. Tokens such as
// %INK% are replaced with the current Theme colours.
QString styleSheetText()
{
    const bool dark = Theme::dark();
    const QString hairline = Theme::css(Theme::hairline());
    const QString accent = Theme::css(Theme::accent());
    const QString accentHover = Theme::css(Theme::accentHover());
    QString qss = QStringLiteral(R"QSS(
QWidget#notesRoot { background: transparent; }
QWidget#notesTreePanel { background-color: %SIDEBAR%; border-right: 1px solid %HAIRLINE%; }
QLabel#notesHeading, QLabel#noteTitle, QLabel#notesEmptyTitle { color: %INK%; }
QLabel#sideLabel, QLabel#notesEmptyBody, QLabel#noteStatus, QLabel#noteCount { color: %MUTED%; }
QFrame#notesSeparator, QFrame#toolSeparator { background: %HAIRLINE%; border: none; }
QLineEdit#notesSearch {
    background: %FIELDBG%; border: 1px solid %HAIRLINE%; border-radius: 10px;
    padding: 6px 10px; color: %INK%; selection-background-color: %ACCENT%; selection-color: #FFFFFF;
}
QLineEdit#notesSearch:focus { background: %FIELDFOCUS%; border: 1px solid %ACCENT%; }
QToolButton#formatButton, QToolButton[role="format"], QToolButton[role="primary"], QToolButton[role="secondary"] {
    background: transparent; border: 1px solid transparent; border-radius: 9px; padding: 0px; color: %INK%;
}
QToolButton#formatButton:hover, QToolButton[role="format"]:hover, QToolButton[role="secondary"]:hover { background: %SOFTHOVER%; border-color: %HOVERBORDER%; color: %INK%; }
QToolButton#formatButton:pressed, QToolButton[role="format"]:pressed { background: %SOFTPRESS%; }
QToolButton#formatButton:checked, QToolButton[role="format"]:checked { background: %ACCENT%; border-color: %ACCENT%; color: #FFFFFF; }
QToolButton[role="format"]:checked:hover { background: %ACCENTHOVER%; border-color: %ACCENTHOVER%; }
QToolButton[role="format"]:checked:pressed { background: %ACCENTHOVER%; border-color: %ACCENTHOVER%; }
QToolButton[role="primary"] { background: %ACCENT%; border-color: %ACCENT%; }
QToolButton[role="primary"]:hover { background: %ACCENTHOVER%; border-color: %ACCENTHOVER%; }
QToolButton[role="primary"]:pressed { background: %ACCENTHOVER%; border-color: %ACCENTHOVER%; }
QToolButton[role="secondary"] { background: %SOFTBTN%; border-color: %HAIRLINE%; }
QToolButton[role="mini"] {
    background: %MINIBG%; border: 1px solid %MINIBORDER%; border-radius: 8px;
    padding: 5px 8px; color: %MINIINK%;
}
QToolButton[role="mini"]:hover { background: %SOFTHOVER%; }
QToolButton[role="miniAccent"] {
    background: %ACCENT%; border: none; border-radius: 8px; padding: 6px 10px; color: #FFFFFF;
}
QToolButton[role="miniAccent"]:hover { background: %ACCENTHOVER%; }
QFrame#notesToolbarCard {
    background: %HALO%; border: 1px solid %HALOBORDER%; border-radius: 12px;
}
QComboBox#textSizeCombo {
    background: %COMBOBG%; border: 1px solid %HAIRLINE%; border-radius: 8px;
    padding: 4px 6px 4px 9px; color: %INK%; min-width: 44px;
}
QComboBox#textSizeCombo:hover { background: %SOFTHOVER%; border-color: %HOVERBORDER%; }
QComboBox#textSizeCombo::drop-down { border: none; width: 18px; }
QComboBox#textSizeCombo QAbstractItemView {
    background: %CARD%; border: 1px solid %HAIRLINE%; selection-background-color: %ACCENT%;
    selection-color: #FFFFFF; color: %INK%; outline: 0;
}
QToolButton#openVaultInExplorerButton { padding: 6px; }
QFrame#notesCard {
    background: %CARDBG%; border: 1px solid %HALOBORDER%; border-radius: 14px;
}
QFrame#notesEmptyCard {
    background: %EMPTYCARDBG%; border: 1px solid %HALOBORDER%; border-radius: 16px;
}
QTextEdit#noteEditor {
    border: none; background: transparent; color: %INK%; padding: 4px 6px;
    selection-background-color: rgba(47,124,246,0.24); selection-color: %INK%;
}
QTreeWidget#notesTree, QListWidget#recentList, QListWidget#searchResults {
    background: transparent; border: none; outline: 0; color: %INK%;
}
QTreeWidget#notesTree::item { height: 30px; border-radius: 8px; padding-left: 2px; }
QTreeWidget#notesTree::item:hover { background: %HOVERBG%; }
QTreeWidget#notesTree::item:selected { background: %ACCENT%; color: #FFFFFF; }
QListWidget#recentList::item, QListWidget#searchResults::item { padding: 7px 9px; border-radius: 8px; color: %INK%; }
QListWidget#recentList::item:hover, QListWidget#searchResults::item:hover { background: %HOVERBG%; }
QListWidget#recentList::item:selected, QListWidget#searchResults::item:selected { background: %ACCENT%; color: #FFFFFF; }
QSplitter#notesSplitter::handle { background: transparent; }
QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar::handle:vertical { background: %SCROLL%; border-radius: 3px; min-height: 28px; }
QScrollBar::handle:vertical:hover { background: %SCROLLHOVER%; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; background: transparent; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
QScrollBar:horizontal { background: transparent; height: 10px; margin: 2px; }
QScrollBar::handle:horizontal { background: %SCROLL%; border-radius: 3px; min-width: 28px; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; background: transparent; }
QPushButton#emptyPrimary {
    background: %ACCENT%; color: #FFFFFF; border: none; border-radius: 10px; padding: 9px 18px;
}
QPushButton#emptyPrimary:hover { background: %ACCENTHOVER%; }
QPushButton#emptyPrimary:pressed { background: %ACCENTHOVER%; }
)QSS");
    qss.replace(QStringLiteral("%FIELDFOCUS%"), dark ? QStringLiteral("#2C3340") : QStringLiteral("#FFFFFF"));
    qss.replace(QStringLiteral("%FIELDBG%"), dark ? QStringLiteral("rgba(255,255,255,0.06)") : QStringLiteral("rgba(255,255,255,0.78)"));
    qss.replace(QStringLiteral("%SOFTHOVER%"), dark ? QStringLiteral("rgba(255,255,255,0.10)") : QStringLiteral("#EAF1FD"));
    qss.replace(QStringLiteral("%SOFTPRESS%"), dark ? QStringLiteral("rgba(76,147,255,0.22)") : QStringLiteral("#D6E4FD"));
    qss.replace(QStringLiteral("%HOVERBORDER%"), dark ? QStringLiteral("#4A5570") : QStringLiteral("#D3E2FB"));
    qss.replace(QStringLiteral("%HOVERBG%"), dark ? QStringLiteral("rgba(255,255,255,0.08)") : QStringLiteral("rgba(255,255,255,0.55)"));
    qss.replace(QStringLiteral("%HALOBORDER%"), dark ? hairline : QStringLiteral("rgba(213,222,236,0.95)"));
    qss.replace(QStringLiteral("%HALO%"), dark ? QStringLiteral("rgba(255,255,255,0.05)") : QStringLiteral("rgba(255,255,255,0.74)"));
    qss.replace(QStringLiteral("%CARDBG%"), dark ? QStringLiteral("rgba(34,40,51,0.92)") : QStringLiteral("rgba(255,255,255,0.90)"));
    qss.replace(QStringLiteral("%EMPTYCARDBG%"), dark ? QStringLiteral("rgba(34,40,51,0.90)") : QStringLiteral("rgba(255,255,255,0.88)"));
    qss.replace(QStringLiteral("%SOFTBTN%"), dark ? QStringLiteral("rgba(255,255,255,0.07)") : QStringLiteral("rgba(255,255,255,0.76)"));
    qss.replace(QStringLiteral("%MINIBG%"), dark ? QStringLiteral("rgba(255,255,255,0.07)") : QStringLiteral("rgba(255,255,255,0.55)"));
    qss.replace(QStringLiteral("%MINIBORDER%"), dark ? hairline : QStringLiteral("rgba(213,222,236,0.9)"));
    qss.replace(QStringLiteral("%MINIINK%"), dark ? QStringLiteral("#D5DBE6") : QStringLiteral("#344054"));
    qss.replace(QStringLiteral("%COMBOBG%"), dark ? QStringLiteral("#2C3340") : QStringLiteral("#FFFFFF"));
    qss.replace(QStringLiteral("%SCROLLHOVER%"), dark ? QStringLiteral("rgba(220,228,240,0.52)") : QStringLiteral("#A9B9D0"));
    qss.replace(QStringLiteral("%SCROLL%"), dark ? QStringLiteral("rgba(220,228,240,0.32)") : QStringLiteral("#C3CEDF"));
    qss.replace(QStringLiteral("%SIDEBAR%"), Theme::css(Theme::sidebar()));
    qss.replace(QStringLiteral("%HAIRLINE%"), hairline);
    qss.replace(QStringLiteral("%ACCENTHOVER%"), accentHover);
    qss.replace(QStringLiteral("%ACCENT%"), accent);
    qss.replace(QStringLiteral("%CARD%"), Theme::css(Theme::card()));
    qss.replace(QStringLiteral("%MUTED%"), Theme::css(Theme::muted()));
    qss.replace(QStringLiteral("%INK%"), Theme::css(Theme::ink()));
    return qss;
}

QString menuStyleSheet()
{
    const bool dark = Theme::dark();
    return QStringLiteral(R"QSS(
QMenu { background: %MENUBG%; border: 1px solid %HAIRLINE%; border-radius: 10px; padding: 6px; color: %INK%; }
QMenu::item { padding: 6px 22px 6px 12px; border-radius: 7px; color: %INK%; }
QMenu::item:selected { background: %ACCENTSOFT%; color: %SELECTEDINK%; }
QMenu::item:disabled { color: %FAINT%; }
QMenu::separator { height: 1px; background: %HAIRLINE%; margin: 5px 8px; }
QMenu::right-arrow { width: 10px; height: 10px; }
)QSS")
            .arg(dark ? QStringLiteral("#262C37") : QStringLiteral("#FFFFFF"), Theme::css(Theme::hairline()),
                 Theme::css(Theme::ink()), Theme::css(Theme::accentSoft()),
                 dark ? QStringLiteral("#9CC4FF") : QStringLiteral("#1F5FC4"), Theme::css(Theme::faint()));
}

void styleMenu(QMenu *menu)
{
    if (!menu)
        return;
    menu->setStyleSheet(menuStyleSheet());
}

// A Google-Docs-like table size picker: hover or click a cell in the grid to
// choose how many rows (height) and columns (width) the new table gets.
class TableSizePicker final : public QFrame
{
public:
    static constexpr int kColumns = 10;
    static constexpr int kRows = 8;
    static constexpr int kCell = 20;
    static constexpr int kGap = 4;
    static constexpr int kPad = 14;

    explicit TableSizePicker(QWidget *parent = nullptr)
        : QFrame(parent, Qt::Popup | Qt::FramelessWindowHint)
    {
        setObjectName(QStringLiteral("tableSizePicker"));
        setAttribute(Qt::WA_StyledBackground, true);
        setFocusPolicy(Qt::StrongFocus);
        setStyleSheet(QStringLiteral(R"QSS(
QFrame#tableSizePicker { background: %1; border: 1px solid %2; border-radius: 12px; }
QToolButton[tableCell="true"] { background: %1; border: 1px solid %2; border-radius: 4px; padding: 0px; }
QToolButton[tableCell="true"][active="true"] { background: %3; border: 1px solid %4; }
QLabel#tableSizePickerLabel { color: %5; font-size: 12px; font-weight: 600; }
)QSS").arg(Theme::css(Theme::card()),
                                   Theme::dark() ? QStringLiteral("#4A5570") : QStringLiteral("#C9D6E8"),
                                   Theme::css(Theme::accentSoft()), Theme::css(Theme::accent()),
                                   Theme::css(Theme::ink())));
        auto *outer = new QVBoxLayout(this);
        outer->setContentsMargins(kPad, kPad, kPad, kPad - 2);
        outer->setSpacing(8);
        auto *grid = new QGridLayout;
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setHorizontalSpacing(kGap);
        grid->setVerticalSpacing(kGap);
        for (int r = 0; r < kRows; ++r) {
            for (int c = 0; c < kColumns; ++c) {
                auto *cell = new QToolButton(this);
                cell->setObjectName(QStringLiteral("tablePickerCell_%1_%2").arg(r).arg(c));
                cell->setFixedSize(kCell, kCell);
                cell->setProperty("tableCell", true);
                cell->setProperty("active", false);
                cell->setFocusPolicy(Qt::NoFocus);
                cell->setCursor(Qt::PointingHandCursor);
                cell->setAutoRaise(true);
                cell->setToolTip(tr("Insert a table with %1 rows and %2 columns").arg(r + 1).arg(c + 1));
                cell->setAccessibleName(tr("Insert a table with %1 rows and %2 columns").arg(r + 1).arg(c + 1));
                cell->installEventFilter(this);
                connect(cell, &QToolButton::clicked, this, [this, r, c] {
                    if (onPicked)
                        onPicked(r + 1, c + 1);
                });
                m_cells[r][c] = cell;
                grid->addWidget(cell, r, c);
            }
        }
        outer->addLayout(grid);
        m_label = new QLabel(this);
        m_label->setObjectName(QStringLiteral("tableSizePickerLabel"));
        m_label->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);
        m_label->setFixedHeight(18);
        outer->addWidget(m_label);
        setFixedSize(2 * kPad + kColumns * kCell + (kColumns - 1) * kGap,
                     2 * kPad + kRows * kCell + (kRows - 1) * kGap + 8 + 18 - 2);
    }

    std::function<void(int rows, int columns)> onPicked;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Enter) {
            for (int r = 0; r < kRows; ++r) {
                for (int c = 0; c < kColumns; ++c) {
                    if (m_cells[r][c] == watched) {
                        setHover(r, c);
                        return QFrame::eventFilter(watched, event);
                    }
                }
            }
        }
        return QFrame::eventFilter(watched, event);
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_Escape) {
            close();
            return;
        }
        QFrame::keyPressEvent(event);
    }

private:
    void setHover(int row, int column)
    {
        if (row == m_hoverRow && column == m_hoverColumn)
            return;
        m_hoverRow = row;
        m_hoverColumn = column;
        for (int r = 0; r < kRows; ++r) {
            for (int c = 0; c < kColumns; ++c) {
                const bool active = r <= row && c <= column;
                QToolButton *cell = m_cells[r][c];
                if (cell->property("active").toBool() == active)
                    continue;
                cell->setProperty("active", active);
                cell->style()->unpolish(cell);
                cell->style()->polish(cell);
                cell->update();
            }
        }
        // Like Google Docs: columns x rows.
        m_label->setText(QStringLiteral("%1 x %2").arg(column + 1).arg(row + 1));
    }

    QToolButton *m_cells[kRows][kColumns] {};
    QLabel *m_label = nullptr;
    int m_hoverRow = -1;
    int m_hoverColumn = -1;
};

QString welcomeNoteText()
{
    return QStringLiteral(R"MD(# Welcome to Study

This folder is your private study vault. Every note is a plain Markdown file on your computer, saved automatically while you type. Right-click a note or folder to rename it, delete it or add something inside it.

## One page, like a word processor

Write directly on the page. The toolbar formats text where it stands: heading levels, bold, italic, strikethrough, text size, lists, checklists, quotes and links. You can also type #, ## or ### and then Space to turn a line into a heading. To add a table, click the table button and pick the number of rows and columns in the grid. Then click any cell to type in it, press Tab for the next cell, and right-click the table to add or delete rows and columns.

## Writing mathematics

Type formulas in LaTeX between single dollar signs, like $a^2 + b^2 = c^2$, or use the Math menu in the toolbar. Display formulas stand on their own line:

$$
x_{1,2} = \frac{-b \pm \sqrt{b^2 - 4ac}}{2a}
$$

The app compiles real LaTeX with Tectonic and shows the formula right in the page. Right-click a formula to edit or remove it. The same formula works in the exported PDF.

## Keyboard shortcuts

| Action | Shortcut |
| --- | --- |
| Bold | Ctrl+B |
| Italic | Ctrl+I |
| Inline formula | Ctrl+E |
| Display formula | Ctrl+Shift+E |
| Save now | Ctrl+S |
| New note | Ctrl+N |
| Add link | Ctrl+K |
| Quick open | Ctrl+P |

## A small worked example

Solve $2x^2 - 5x + 2 = 0$. The discriminant is

$$
\Delta = (-5)^2 - 4 \cdot 2 \cdot 2 = 9
$$

so the roots are $x = \frac{5 \pm 3}{4}$, that is $x = 2$ or $x = \frac{1}{2}$.

- [ ] Insert a table with the table button, pick its size and click a cell to edit it
- [ ] Right-click the table to add a row or a column
- [ ] Export this note with the Export PDF button

Link related notes with double brackets around a note title, like [[Backlink]], and group them in folders in the sidebar.
)MD").trimmed() + QLatin1Char('\n');
}

QString markdownLinkLabel(QString text)
{
    text.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    text.replace(QLatin1Char('['), QStringLiteral("\\["));
    text.replace(QLatin1Char(']'), QStringLiteral("\\]"));
    return text;
}

QString noteUrlFor(const QString &title)
{
    return QStringLiteral("note:") + QString::fromLatin1(QUrl::toPercentEncoding(title.trimmed()));
}

QString noteTitleFromUrl(const QUrl &url)
{
    const QString encoded = url.toString(QUrl::None);
    const int colon = encoded.indexOf(QLatin1Char(':'));
    const QString payload = colon >= 0 ? encoded.mid(colon + 1) : encoded;
    return QUrl::fromPercentEncoding(payload.toUtf8()).trimmed();
}

QString cleanTitle(const QString &title)
{
    QString value = title.trimmed();
    if (value.isEmpty())
        value = QStringLiteral("Untitled");
    return value;
}

// Keeps the useful TeX line of a Tectonic error and drops the "note:" noise.
QString shortLatexError(const QString &raw)
{
    QString best = raw.simplified();
    const QStringList parts = raw.split(QStringLiteral(" · "));
    for (const QString &part : parts) {
        const QString t = part.trimmed();
        if (t.contains(QStringLiteral("error:"), Qt::CaseInsensitive) || t.startsWith(QLatin1Char('!'))
            || t.contains(QStringLiteral("Undefined control")) || t.contains(QStringLiteral("File ended"))) {
            best = t;
            break;
        }
    }
    static const QRegularExpression prefix(QStringLiteral("^(error:|!)\\s*"), QRegularExpression::CaseInsensitiveOption);
    best.remove(prefix);
    if (best.size() > 64)
        best = best.left(61) + QStringLiteral("…");
    return best;
}


} // namespace

NotesWidget::NotesWidget(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("notesRoot"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFont(uiFont(13));

    m_latex = new LatexRenderer(this);

    m_saveTimer = new QTimer(this);
    m_saveTimer->setSingleShot(true);
    m_saveTimer->setInterval(800);
    // Used to refresh formula images shortly after a compile finishes.
    m_previewTimer = new QTimer(this);
    m_previewTimer->setSingleShot(true);
    m_previewTimer->setInterval(60);

    buildUi();
    applyStyle();
    connect(Theme::notifier(), &ThemeNotifier::changed, this, &NotesWidget::applyStyle);

    connect(m_saveTimer, &QTimer::timeout, this, &NotesWidget::saveWithTimer);
    connect(m_previewTimer, &QTimer::timeout, this, &NotesWidget::onPreviewTimer);
    connect(m_latex, &LatexRenderer::rendered, this, &NotesWidget::onMathRendered);
    connect(m_latex, &LatexRenderer::failed, this, &NotesWidget::onMathFailed);
    connect(m_latex, &LatexRenderer::busyChanged, this, &NotesWidget::onLatexBusy);

    const auto addShortcut = [this](const QKeySequence &key, auto &&slot) {
        auto *shortcut = new QShortcut(key, this);
        shortcut->setContext(Qt::WidgetWithChildrenShortcut);
        connect(shortcut, &QShortcut::activated, this, slot);
    };
    addShortcut(QKeySequence(Qt::CTRL | Qt::Key_B), [this] { toggleBold(); });
    addShortcut(QKeySequence(Qt::CTRL | Qt::Key_I), [this] { toggleItalic(); });
    addShortcut(QKeySequence(Qt::CTRL | Qt::Key_E), [this] { insertMathDialog(false); });
    addShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_E), [this] { insertMathDialog(true); });
    addShortcut(QKeySequence(Qt::CTRL | Qt::Key_S), [this] { maybeSave(); if (m_modified == false) setStatus(QStringLiteral("Saved locally")); });
    addShortcut(QKeySequence(Qt::CTRL | Qt::Key_N), [this] { newNote(); });
    addShortcut(QKeySequence(Qt::CTRL | Qt::Key_K), [this] { insertLink(); });
    addShortcut(QKeySequence(Qt::CTRL | Qt::Key_P), [this] { quickOpen(); });

    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] { maybeSave(); });
}

NotesWidget::~NotesWidget()
{
    if (m_saveTimer)
        m_saveTimer->stop();
    maybeSave();
}

void NotesWidget::buildUi()
{
    auto *rootLayout = new QHBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // ------------------------------------------------------------------ tree
    m_treePanel = new QWidget(this);
    m_treePanel->setObjectName(QStringLiteral("notesTreePanel"));
    m_treePanel->setAttribute(Qt::WA_StyledBackground, true);
    m_treePanel->setFixedWidth(236);
    auto *treeLayout = new QVBoxLayout(m_treePanel);
    treeLayout->setContentsMargins(14, 14, 12, 12);
    treeLayout->setSpacing(9);

    auto *headingRow = new QHBoxLayout;
    headingRow->setContentsMargins(2, 0, 2, 0);
    auto *heading = new QLabel(tr("Notes"), m_treePanel);
    heading->setObjectName(QStringLiteral("notesHeading"));
    heading->setFont(uiFont(18, QFont::DemiBold));
    headingRow->addWidget(heading);
    headingRow->addStretch();
    treeLayout->addLayout(headingRow);

    m_search = new QLineEdit(m_treePanel);
    m_search->setObjectName(QStringLiteral("notesSearch"));
    m_search->setPlaceholderText(tr("Search notes"));
    m_search->setClearButtonEnabled(true);
    m_search->setFixedHeight(34);
    m_search->setFont(uiFont(12));
    treeLayout->addWidget(m_search);

    auto *buttonRow = new QHBoxLayout;
    buttonRow->setContentsMargins(0, 0, 0, 0);
    buttonRow->setSpacing(6);
    auto *newNoteButton = new QToolButton(m_treePanel);
    newNoteButton->setObjectName(QStringLiteral("newNoteButton"));
    newNoteButton->setText(tr("New note"));
    newNoteButton->setProperty("role", QStringLiteral("miniAccent"));
    newNoteButton->setFont(uiFont(12, QFont::DemiBold));
    newNoteButton->setCursor(Qt::PointingHandCursor);
    newNoteButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    newNoteButton->setToolTip(tr("Create a new note (Ctrl+N)"));
    auto *newFolderButton = new QToolButton(m_treePanel);
    newFolderButton->setObjectName(QStringLiteral("newFolderButton"));
    newFolderButton->setText(tr("New folder"));
    newFolderButton->setProperty("role", QStringLiteral("mini"));
    newFolderButton->setFont(uiFont(12));
    newFolderButton->setCursor(Qt::PointingHandCursor);
    newFolderButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    newFolderButton->setToolTip(tr("Create a folder"));
    buttonRow->addWidget(newNoteButton);
    buttonRow->addWidget(newFolderButton);
    auto *openVaultButton = new QToolButton(m_treePanel);
    openVaultButton->setObjectName(QStringLiteral("openVaultInExplorerButton"));
    openVaultButton->setIcon(makeIcon(Icon::OpenFolder, Theme::dark() ? QColor(0xE3, 0xE8, 0xF1) : QColor(0x2A, 0x34, 0x45)));
    openVaultButton->setIconSize(QSize(20, 20));
    openVaultButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    openVaultButton->setProperty("role", QStringLiteral("mini"));
    openVaultButton->setFixedSize(34, 34);
    openVaultButton->setCursor(Qt::PointingHandCursor);
    openVaultButton->setToolTip(tr("Open the notes folder in Explorer"));
    openVaultButton->setAccessibleName(tr("Open notes folder in Explorer"));
    buttonRow->addWidget(openVaultButton);
    treeLayout->addLayout(buttonRow);

    m_recentLabel = new QLabel(tr("Recent"), m_treePanel);
    m_recentLabel->setObjectName(QStringLiteral("sideLabel"));
    m_recentLabel->setFont(uiFont(11, QFont::DemiBold));
    m_recentLabel->setContentsMargins(2, 4, 0, 0);
    treeLayout->addWidget(m_recentLabel);

    m_recentList = new QListWidget(m_treePanel);
    m_recentList->setObjectName(QStringLiteral("recentList"));
    m_recentList->setFont(uiFont(12));
    m_recentList->setFrameShape(QFrame::NoFrame);
    m_recentList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_recentList->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_recentList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_recentList->setFocusPolicy(Qt::NoFocus);
    m_recentList->setUniformItemSizes(true);
    treeLayout->addWidget(m_recentList);

    m_recentSeparator = new QFrame(m_treePanel);
    m_recentSeparator->setObjectName(QStringLiteral("notesSeparator"));
    m_recentSeparator->setFixedHeight(1);
    m_recentSeparator->hide();
    treeLayout->addWidget(m_recentSeparator);

    m_sideStack = new QStackedWidget(m_treePanel);
    m_sideStack->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    m_browsePane = new QWidget(m_sideStack);
    auto *browseLayout = new QVBoxLayout(m_browsePane);
    browseLayout->setContentsMargins(0, 0, 0, 0);
    browseLayout->setSpacing(0);
    m_tree = new NotesTreeWidget(m_browsePane);
    m_tree->setObjectName(QStringLiteral("notesTree"));
    m_tree->setHeaderHidden(true);
    m_tree->setFrameShape(QFrame::NoFrame);
    m_tree->setIndentation(14);
    m_tree->setRootIsDecorated(true);
    m_tree->setUniformRowHeights(true);
    m_tree->setAnimated(false);
    m_tree->setFont(uiFont(12));
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_tree->setTextElideMode(Qt::ElideRight);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tree->setExpandsOnDoubleClick(true);
    browseLayout->addWidget(m_tree);
    m_sideStack->addWidget(m_browsePane);

    m_searchPage = new QWidget(m_sideStack);
    auto *searchLayout = new QVBoxLayout(m_searchPage);
    searchLayout->setContentsMargins(0, 0, 0, 0);
    searchLayout->setSpacing(6);
    m_resultHint = new QLabel(tr("Search your vault"), m_searchPage);
    m_resultHint->setObjectName(QStringLiteral("sideLabel"));
    m_resultHint->setFont(uiFont(11));
    m_resultHint->setContentsMargins(2, 2, 0, 0);
    m_resultHint->setWordWrap(true);
    searchLayout->addWidget(m_resultHint);
    m_searchResults = new QListWidget(m_searchPage);
    m_searchResults->setObjectName(QStringLiteral("searchResults"));
    m_searchResults->setFont(uiFont(12));
    m_searchResults->setFrameShape(QFrame::NoFrame);
    m_searchResults->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_searchResults->setSelectionMode(QAbstractItemView::SingleSelection);
    m_searchResults->setWordWrap(true);
    m_searchResults->setSpacing(1);
    searchLayout->addWidget(m_searchResults);
    m_sideStack->addWidget(m_searchPage);
    treeLayout->addWidget(m_sideStack, 1);

    auto *footNote = new QLabel(tr("Local vault · saved on this device"), m_treePanel);
    footNote->setObjectName(QStringLiteral("sideLabel"));
    footNote->setFont(uiFont(10));
    footNote->setContentsMargins(2, 2, 0, 0);
    treeLayout->addWidget(footNote);

    rootLayout->addWidget(m_treePanel);

    // ------------------------------------------------------------- workspace
    auto *workspace = new QWidget(this);
    auto *workspaceLayout = new QVBoxLayout(workspace);
    workspaceLayout->setContentsMargins(16, 10, 16, 10);
    workspaceLayout->setSpacing(10);

    m_workspaceStack = new QStackedWidget(workspace);

    // Empty state.
    m_emptyPage = new QWidget(m_workspaceStack);
    auto *emptyLayout = new QVBoxLayout(m_emptyPage);
    emptyLayout->setContentsMargins(20, 20, 20, 20);
    emptyLayout->addStretch(1);
    auto *emptyCard = new QFrame(m_emptyPage);
    emptyCard->setObjectName(QStringLiteral("notesEmptyCard"));
    emptyCard->setAttribute(Qt::WA_StyledBackground, true);
    emptyCard->setMaximumWidth(460);
    auto *emptyCardLayout = new QVBoxLayout(emptyCard);
    emptyCardLayout->setContentsMargins(28, 26, 28, 26);
    emptyCardLayout->setSpacing(10);
    auto *emptyTitle = new QLabel(tr("A calm place for your notes"), emptyCard);
    emptyTitle->setFont(uiFont(21, QFont::DemiBold));
    emptyTitle->setObjectName(QStringLiteral("notesEmptyTitle"));
    auto *emptyBody = new QLabel(tr("Write Markdown notes with real LaTeX math, keep them in folders and export any note to PDF. Your files stay on this computer."), emptyCard);
    emptyBody->setFont(uiFont(13));
    emptyBody->setWordWrap(true);
    emptyBody->setObjectName(QStringLiteral("notesEmptyBody"));
    auto *emptyButton = new QPushButton(tr("New note"), emptyCard);
    emptyButton->setObjectName(QStringLiteral("emptyPrimary"));
    emptyButton->setFont(uiFont(13, QFont::DemiBold));
    emptyButton->setCursor(Qt::PointingHandCursor);
    emptyButton->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    emptyButton->setMinimumHeight(38);
    emptyCardLayout->addWidget(emptyTitle);
    emptyCardLayout->addWidget(emptyBody);
    emptyCardLayout->addSpacing(6);
    emptyCardLayout->addWidget(emptyButton, 0, Qt::AlignLeft);
    emptyLayout->addWidget(emptyCard, 0, Qt::AlignHCenter);
    emptyLayout->addStretch(1);
    m_workspaceStack->addWidget(m_emptyPage);

    // Editor / preview page.
    m_editorPage = new QWidget(m_workspaceStack);
    auto *editorPageLayout = new QVBoxLayout(m_editorPage);
    editorPageLayout->setContentsMargins(0, 0, 0, 0);
    editorPageLayout->setSpacing(9);

    auto *titleRow = new QHBoxLayout;
    titleRow->setContentsMargins(4, 0, 2, 0);
    titleRow->setSpacing(10);
    m_editorHeaderLayout = titleRow;
    m_titleLabel = new QLabel(tr("Note"), m_editorPage);
    m_titleLabel->setObjectName(QStringLiteral("noteTitle"));
    m_titleLabel->setFont(uiFont(24, QFont::DemiBold));
    m_titleLabel->setMinimumWidth(0);
    m_titleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    titleRow->addWidget(m_titleLabel, 1);
    editorPageLayout->addLayout(titleRow);

    // Glass icon toolbar that wraps at narrow widths. Every button is an icon
    // button with a tooltip, 32 px high, like the shell buttons.
    m_toolbarCard = new QFrame(m_editorPage);
    m_toolbarCard->setObjectName(QStringLiteral("notesToolbarCard"));
    m_toolbarCard->setAttribute(Qt::WA_StyledBackground, true);
    auto *flow = new FlowLayout(m_toolbarCard, 4, 4);
    flow->setContentsMargins(8, 5, 8, 5);
    const QColor toolbarInk(0x2A, 0x34, 0x45);

    const auto makeIconButton = [this, toolbarInk](Icon icon, const QString &tooltip, const QString &name,
                                                   const QString &role = QString()) {
        auto *button = new QToolButton(m_toolbarCard);
        const QString styleRole = role.isEmpty() ? QStringLiteral("format") : role;
        button->setObjectName(name.isEmpty() ? QStringLiteral("formatButton") : name);
        button->setProperty("role", styleRole);
        button->setToolTip(tooltip);
        button->setAccessibleName(tooltip);
        button->setProperty("noteIcon", int(icon));
        button->setIcon(makeIcon(icon, styleRole == QStringLiteral("primary") ? QColor(Qt::white) : toolbarInk,
                                 QColor(Qt::white)));
        button->setIconSize(QSize(22, 22));
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::TabFocus);
        button->setAutoRaise(true);
        button->setFixedSize(32, 32);
        button->setFont(uiFont(12, QFont::Medium));
        return button;
    };
    const auto addSeparator = [&] {
        auto *sep = new QFrame(m_toolbarCard);
        sep->setObjectName(QStringLiteral("toolSeparator"));
        sep->setFixedSize(1, 20);
        flow->addWidget(sep);
    };

    m_boldButton = makeIconButton(Icon::Bold, tr("Bold (Ctrl+B)"), QStringLiteral("formatBold"));
    m_boldButton->setCheckable(true);
    m_italicButton = makeIconButton(Icon::Italic, tr("Italic (Ctrl+I)"), QStringLiteral("formatItalic"));
    m_italicButton->setCheckable(true);
    m_strikeButton = makeIconButton(Icon::Strike, tr("Strikethrough"), QStringLiteral("formatStrike"));
    m_strikeButton->setCheckable(true);
    m_h1Button = makeIconButton(Icon::Heading1, tr("Heading 1"), QStringLiteral("formatHeading1"));
    m_h2Button = makeIconButton(Icon::Heading2, tr("Heading 2"), QStringLiteral("formatHeading2"));
    m_listButton = makeIconButton(Icon::BulletList, tr("Bulleted list"), QStringLiteral("formatList"));
    m_checkButton = makeIconButton(Icon::Checklist, tr("Checklist"), QStringLiteral("formatChecklist"));
    m_quoteButton = makeIconButton(Icon::Quote, tr("Quote"), QStringLiteral("formatQuote"));
    m_linkButton = makeIconButton(Icon::Link, tr("Insert link (Ctrl+K)"), QStringLiteral("formatLink"));
    m_tableButton = makeIconButton(Icon::Table, tr("Insert a table — click any cell to edit it"), QStringLiteral("tableButton"));
    m_mathButton = makeIconButton(Icon::Math, tr("Math: formulas, fractions, roots, integrals and Greek letters"), QStringLiteral("mathButton"));
    m_sizeCombo = new QComboBox(m_toolbarCard);
    m_sizeCombo->setObjectName(QStringLiteral("textSizeCombo"));
    m_sizeCombo->setToolTip(tr("Text size"));
    m_sizeCombo->setAccessibleName(tr("Text size"));
    m_sizeCombo->setFont(uiFont(12, QFont::Medium));
    m_sizeCombo->setFixedHeight(32);
    for (int px : {12, 14, 16, 18, 22, 26, 32})
        m_sizeCombo->addItem(QString::number(px), px);
    m_sizeCombo->setCurrentIndex(m_sizeCombo->findData(m_baseFontPx));
    flow->addWidget(m_boldButton);
    flow->addWidget(m_italicButton);
    flow->addWidget(m_strikeButton);
    flow->addWidget(m_h1Button);
    flow->addWidget(m_h2Button);
    flow->addWidget(m_sizeCombo);
    flow->addWidget(m_listButton);
    flow->addWidget(m_checkButton);
    flow->addWidget(m_quoteButton);
    flow->addWidget(m_linkButton);
    addSeparator();
    flow->addWidget(m_tableButton);
    flow->addWidget(m_mathButton);
    addSeparator();

    m_exportPdfButton = makeIconButton(Icon::Download, tr("Export this note as a PDF"), QStringLiteral("exportPdfButton"), QStringLiteral("primary"));
    m_exportLatexButton = makeIconButton(Icon::Code, tr("Export the generated LaTeX source"), QStringLiteral("exportLatexButton"), QStringLiteral("secondary"));
    flow->addWidget(m_exportPdfButton);
    flow->addWidget(m_exportLatexButton);
    editorPageLayout->addWidget(m_toolbarCard);

    buildTableMenu();

    // One Word-like page: formatted rich text and rendered formulas are edited
    // directly, there is no separate Markdown source or preview pane.
    m_editorCard = new QFrame(m_editorPage);
    m_editorCard->setObjectName(QStringLiteral("notesCard"));
    m_editorCard->setAttribute(Qt::WA_StyledBackground, true);
    auto *editorCardLayout = new QVBoxLayout(m_editorCard);
    editorCardLayout->setContentsMargins(1, 1, 1, 1);
    editorCardLayout->setSpacing(0);
    m_editor = new NoteTextEdit(m_editorCard);
    m_editor->setObjectName(QStringLiteral("noteEditor"));
    m_editor->setFrameShape(QFrame::NoFrame);
    m_editor->setFont(uiFont(m_baseFontPx));
    m_editor->baseFontPx = m_baseFontPx;
    m_editor->setPlaceholderText(tr("Start writing… Headings, tables and formulas are in the toolbar."));
    m_editor->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    m_editor->setCursorWidth(2);
    m_editor->setAcceptRichText(true);
    m_editor->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_editor->setTabChangesFocus(false);
    m_editor->document()->setDocumentMargin(14);
    QPalette editorPalette = m_editor->palette();
    editorPalette.setColor(QPalette::Base, Qt::transparent);
    editorPalette.setColor(QPalette::Text, Theme::ink());
    editorPalette.setColor(QPalette::Link, Theme::accent());
    m_editor->setPalette(editorPalette);
    m_editor->viewport()->setAutoFillBackground(false);
    // Two-finger touchpad scrolling: pixel deltas, sped up 2.75x.
    new SmoothScrollFilter(m_editor, 2.75, this);
    editorCardLayout->addWidget(m_editor);
    editorPageLayout->addWidget(m_editorCard, 1);

    auto *statusRow = new QHBoxLayout;
    statusRow->setContentsMargins(4, 0, 4, 0);
    statusRow->setSpacing(8);
    m_statusLabel = new QLabel(tr("Ready"), m_editorPage);
    m_statusLabel->setObjectName(QStringLiteral("noteStatus"));
    m_statusLabel->setFont(uiFont(11));
    m_statusLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_countLabel = new QLabel(QString(), m_editorPage);
    m_countLabel->setObjectName(QStringLiteral("noteCount"));
    m_countLabel->setFont(uiFont(11));
    m_countLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    statusRow->addWidget(m_statusLabel, 1);
    statusRow->addWidget(m_countLabel, 0);
    editorPageLayout->addLayout(statusRow);

    m_workspaceStack->addWidget(m_emptyPage);
    m_workspaceStack->addWidget(m_editorPage);
    m_workspaceStack->setCurrentWidget(m_emptyPage);
    workspaceLayout->addWidget(m_workspaceStack, 1);
    rootLayout->addWidget(workspace, 1);

    // Signal wiring.
    connect(m_search, &QLineEdit::textChanged, this, &NotesWidget::onSearchChanged);
    connect(newNoteButton, &QToolButton::clicked, this, &NotesWidget::newNote);
    connect(newFolderButton, &QToolButton::clicked, this, &NotesWidget::newFolder);
    connect(openVaultButton, &QToolButton::clicked, this, &NotesWidget::openVaultInExplorer);
    connect(emptyButton, &QPushButton::clicked, this, &NotesWidget::newNote);
    connect(m_recentList, &QListWidget::itemClicked, this, &NotesWidget::onRecentActivated);
    connect(m_searchResults, &QListWidget::itemClicked, this, &NotesWidget::onSearchResultActivated);
    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, &NotesWidget::onTreeSelectionChanged);
    connect(m_tree, &QTreeWidget::customContextMenuRequested, this, &NotesWidget::onTreeContextMenu);
    connect(m_editor, &QTextEdit::textChanged, this, &NotesWidget::onEditorChanged);
    connect(m_editor, &QTextEdit::cursorPositionChanged, this, [this] {
        const QTextCharFormat cf = m_editor->currentCharFormat();
        if (m_boldButton) {
            const QSignalBlocker blocker(m_boldButton);
            m_boldButton->setChecked(cf.fontWeight() >= QFont::Bold);
        }
        if (m_italicButton) {
            const QSignalBlocker blocker(m_italicButton);
            m_italicButton->setChecked(cf.fontItalic());
        }
        if (m_strikeButton) {
            const QSignalBlocker blocker(m_strikeButton);
            m_strikeButton->setChecked(cf.fontStrikeOut());
        }
    });
    m_editor->contextMenuHandler = [this](QContextMenuEvent *event) { showEditorContextMenu(event); };
    m_editor->linkActivated = [this](const QUrl &url) { onAnchorClicked(url); };

    connect(m_boldButton, &QToolButton::clicked, this, &NotesWidget::toggleBold);
    connect(m_italicButton, &QToolButton::clicked, this, &NotesWidget::toggleItalic);
    connect(m_strikeButton, &QToolButton::clicked, this, &NotesWidget::toggleStrike);
    connect(m_sizeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (index >= 0 && m_sizeCombo)
            setBaseFontSize(m_sizeCombo->itemData(index).toInt());
    });
    connect(m_h1Button, &QToolButton::clicked, this, [this] { toggleHeading(1); });
    connect(m_h2Button, &QToolButton::clicked, this, [this] { toggleHeading(2); });
    connect(m_listButton, &QToolButton::clicked, this, &NotesWidget::toggleList);
    connect(m_checkButton, &QToolButton::clicked, this, &NotesWidget::toggleChecklist);
    connect(m_quoteButton, &QToolButton::clicked, this, &NotesWidget::toggleQuote);
    connect(m_linkButton, &QToolButton::clicked, this, &NotesWidget::insertLink);
    connect(m_tableButton, &QToolButton::clicked, this, &NotesWidget::showTableSizePicker);
    connect(m_mathButton, &QToolButton::clicked, this, &NotesWidget::showMathMenu);
    connect(m_exportPdfButton, &QToolButton::clicked, this, &NotesWidget::exportPdf);
    connect(m_exportLatexButton, &QToolButton::clicked, this, &NotesWidget::exportLatex);
}

void NotesWidget::applyStyle()
{
    setStyleSheet(styleSheetText());
    // The toolbar icons are painted pixmaps: redraw them in the ink colour of
    // the current mode (a dark glyph on the dark toolbar would vanish).
    if (m_toolbarCard) {
        const QColor ink = Theme::dark() ? QColor(0xE3, 0xE8, 0xF1) : QColor(0x2A, 0x34, 0x45);
        for (QToolButton *b : m_toolbarCard->findChildren<QToolButton *>()) {
            const QVariant iconValue = b->property("noteIcon");
            if (!iconValue.isValid())
                continue;
            const bool primary = b->property("role").toString() == QStringLiteral("primary");
            b->setIcon(makeIcon(Icon(iconValue.toInt()), primary ? QColor(Qt::white) : ink, QColor(Qt::white)));
        }
    }
    if (auto *openVault = findChild<QToolButton *>(QStringLiteral("openVaultInExplorerButton")))
        openVault->setIcon(makeIcon(Icon::OpenFolder, Theme::dark() ? QColor(0xE3, 0xE8, 0xF1) : QColor(0x2A, 0x34, 0x45)));
    if (m_statusLabel)
        m_statusLabel->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::css(Theme::muted())));
    if (m_countLabel)
        m_countLabel->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::css(Theme::muted())));
    if (m_editor) {
        QPalette pal = m_editor->palette();
        pal.setColor(QPalette::Text, Theme::ink());
        pal.setColor(QPalette::Link, Theme::accent());
        m_editor->setPalette(pal);
        // An open note keeps the ink colour it was written with. Move its
        // plain text, table borders and header cells to the new mode so the
        // text stays readable when the system switches while editing.
        const bool dark = Theme::dark();
        const QColor newInk = Theme::ink();
        const QColor oldInk = dark ? QColor(0x1B, 0x1F, 0x2A) : QColor(0xE8, 0xEC, 0xF3);
        const QColor newAlt = Theme::cardAlt();
        // The header cell was #F5F8FD in earlier builds, #F2F6FC in older notes.
        const QColor oldAlt = dark ? QColor(0xF5, 0xF8, 0xFD) : QColor(0x2D, 0x34, 0x41);
        const QColor legacyAlt(0xF2, 0xF6, 0xFC);
        const QColor newHair = Theme::hairline();
        const QColor oldHair = dark ? QColor(0xD5, 0xDE, 0xEC) : QColor(0x3A, 0x42, 0x52);
        QTextDocument *doc = m_editor->document();
        QTextCursor blockCursor(doc);
        blockCursor.beginEditBlock();
        for (QTextBlock block = doc->begin(); block.isValid(); block = block.next()) {
            for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
                const QTextFragment fragment = it.fragment();
                if (!fragment.isValid() || !fragment.charFormat().hasProperty(QTextFormat::ForegroundBrush))
                    continue;
                const QColor fc = fragment.charFormat().foreground().color();
                if (fc == oldInk) {
                    QTextCursor c(doc);
                    c.setPosition(fragment.position());
                    c.setPosition(fragment.position() + fragment.length(), QTextCursor::KeepAnchor);
                    QTextCharFormat cf;
                    cf.setForeground(newInk);
                    c.mergeCharFormat(cf);
                }
            }
        }
        QTextFrame *rootFrame = doc->rootFrame();
        if (rootFrame) {
            for (QTextFrame *frame : rootFrame->childFrames()) {
                QTextTable *table = qobject_cast<QTextTable *>(frame);
                if (!table)
                    continue;
                QTextTableFormat tf = table->format();
                if (tf.borderBrush().color() == oldHair) {
                    tf.setBorderBrush(newHair);
                    table->setFormat(tf);
                }
                for (int r = 0; r < table->rows(); ++r) {
                    for (int c = 0; c < table->columns(); ++c) {
                        QTextTableCell cell = table->cellAt(r, c);
                        if (!cell.isValid())
                            continue;
                        QTextTableCellFormat cfmt = cell.format().toTableCellFormat();
                        const QColor cellBg = cfmt.background().color();
                        if (cellBg == oldAlt || cellBg == legacyAlt) {
                            cfmt.setBackground(newAlt);
                            cell.setFormat(cfmt);
                        }
                    }
                }
            }
        }
        blockCursor.endEditBlock();
    }
    update();
}

QString NotesWidget::defaultVaultPath() const
{
    return QDir::homePath() + QStringLiteral("/.local/share/cutefish-study/vault");
}

// --------------------------------------------------------------------- vault

void NotesWidget::setVaultPath(const QString &path)
{
    QString target = path.trimmed();
    if (target.isEmpty())
        target = defaultVaultPath();
    if (!m_currentPath.isEmpty() && !maybeSave())
        return;

    QDir dir(target);
    const QString absolute = dir.isAbsolute() ? dir.absolutePath() : QDir::current().absoluteFilePath(target);
    if (!QDir().mkpath(absolute)) {
        setStatus(tr("Could not create the vault folder: %1").arg(absolute), true);
        return;
    }
    const QString canonical = QDir(absolute).canonicalPath();
    m_vaultPath = canonical.isEmpty() ? QDir::cleanPath(absolute) : canonical;

    m_saveTimer->stop();
    m_previewTimer->stop();
    m_currentPath.clear();
    m_currentRel.clear();
    m_currentTitle.clear();
    m_expandedFolders.clear();
    m_renderedKeys.clear();
    m_failedKeys.clear();
    m_formulas.clear();
    if (m_latex)
        m_latex->clearFailures();

    m_loading = true;
    if (m_editor)
        m_editor->clear();
    m_loading = false;
    m_modified = false;

    ensureWelcomeNote();
    rebuildIndex();
    seedRecentForPath();
    {
        const QSignalBlocker blocker(m_search);
        m_search->clear();
    }
    if (m_sideStack)
        m_sideStack->setCurrentWidget(m_browsePane);
    refreshRecent();
    refreshTree();
    if (m_sideStack)
        m_sideStack->setCurrentWidget(m_browsePane);

    emit titleChanged(QString());
    updateCounts();

    // Open the most recent note that still exists, otherwise the welcome note
    // or the first note in the vault.
    bool opened = false;
    const QList<NoteEntry> recent = recentEntries();
    for (const NoteEntry &entry : recent) {
        if (openRelativePath(entry.relPath, false)) {
            opened = true;
            break;
        }
    }
    if (!opened) {
        for (const QString &welcomeRel : {QStringLiteral("Welcome to Study.md"),
                                          QStringLiteral("Welcome to Cutefish Study.md")}) {
            if (QFileInfo::exists(absolutePath(welcomeRel))) {
                opened = openRelativePath(welcomeRel, false);
                if (opened)
                    break;
            }
        }
    }
    if (!opened && !m_notes.isEmpty())
        opened = openRelativePath(m_notes.first().relPath, false);
    if (!opened) {
        clearCurrentNote();
        refreshTree();
    }
    updateResponsive();
}

QString NotesWidget::vaultPath() const
{
    return m_vaultPath;
}

QString NotesWidget::currentNoteTitle() const
{
    return m_currentTitle;
}

bool NotesWidget::maybeSave()
{
    if (m_saveTimer)
        m_saveTimer->stop();
    if (m_currentPath.isEmpty())
        return true;
    if (!m_modified)
        return true;
    return saveCurrentNow();
}

void NotesWidget::setTreeVisible(bool visible)
{
    m_treeVisible = visible;
    if (m_treePanel)
        m_treePanel->setVisible(visible);
    updateResponsive();
}

bool NotesWidget::isTreeVisible() const
{
    return m_treeVisible;
}

void NotesWidget::ensureWelcomeNote()
{
    if (m_vaultPath.isEmpty())
        return;
    QDirIterator it(m_vaultPath, {QStringLiteral("*.md")}, QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QString rel = relativePath(it.filePath());
        if (!rel.startsWith(QLatin1Char('.')) && !rel.contains(QStringLiteral("/.")))
            return;
    }
    const QString path = absolutePath(QStringLiteral("Welcome to Study.md"));
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(welcomeNoteText().toUtf8());
        file.commit();
    }
}

QString NotesWidget::relativePath(const QString &absPath) const
{
    QString rel = QDir(m_vaultPath).relativeFilePath(absPath);
    rel.replace(QLatin1Char('\\'), QLatin1Char('/'));
    return rel;
}

QString NotesWidget::absolutePath(const QString &relPath) const
{
    return QDir::cleanPath(QDir(m_vaultPath).absoluteFilePath(relPath));
}

void NotesWidget::rebuildIndex()
{
    m_notes.clear();
    if (m_vaultPath.isEmpty())
        return;

    QDirIterator it(m_vaultPath, {QStringLiteral("*.md")}, QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QString abs = it.filePath();
        const QString rel = relativePath(abs);
        if (rel.startsWith(QLatin1Char('.')) || rel.contains(QStringLiteral("/."))
            || rel == QStringLiteral(".") || rel.startsWith(QStringLiteral("../")))
            continue;
        const QFileInfo info(abs);
        NoteEntry entry;
        entry.absPath = info.absoluteFilePath();
        entry.relPath = rel;
        entry.title = info.completeBaseName();
        const int slash = rel.lastIndexOf(QLatin1Char('/'));
        entry.folder = slash > 0 ? rel.left(slash) : QString();
        m_notes.append(entry);
    }
    std::sort(m_notes.begin(), m_notes.end(), [](const NoteEntry &a, const NoteEntry &b) {
        const int folderCompare = a.folder.compare(b.folder, Qt::CaseInsensitive);
        if (folderCompare != 0)
            return folderCompare < 0;
        return a.title.compare(b.title, Qt::CaseInsensitive) < 0;
    });

    // Drop recent entries whose files disappeared.
    QStringList valid;
    for (const QString &rel : m_recentRel) {
        const auto found = std::find_if(m_notes.cbegin(), m_notes.cend(),
                                        [&rel](const NoteEntry &entry) { return entry.relPath == rel; });
        if (found != m_notes.cend())
            valid.append(rel);
    }
    m_recentRel = valid;
}

void NotesWidget::refreshTree()
{
    if (!m_tree)
        return;
    if (m_currentRel.isEmpty() && m_currentPath.isEmpty())
        m_expandedFolders.clear();

    // Remember which folders the user has expanded.
    std::function<void(QTreeWidgetItem *)> collectExpanded = [&](QTreeWidgetItem *item) {
        for (int i = 0; i < item->childCount(); ++i) {
            QTreeWidgetItem *child = item->child(i);
            if (child->data(0, ItemKindRole).toString() == QStringLiteral("dir")) {
                if (child->isExpanded())
                    m_expandedFolders.insert(child->data(0, DirRelRole).toString());
                collectExpanded(child);
            }
        }
    };
    collectExpanded(m_tree->invisibleRootItem());

    const bool wasEmpty = m_tree->topLevelItemCount() == 0;
    const QSignalBlocker blocker(m_tree);
    m_tree->clear();
    m_expandedFolders.remove(QString());

    QMap<QString, QTreeWidgetItem *> folderItems;
    std::function<QTreeWidgetItem *(const QString &)> ensureFolder = [&](const QString &folderRel) -> QTreeWidgetItem * {
        if (folderRel.isEmpty())
            return m_tree->invisibleRootItem();
        if (folderItems.contains(folderRel))
            return folderItems.value(folderRel);
        const int slash = folderRel.lastIndexOf(QLatin1Char('/'));
        const QString parentRel = slash > 0 ? folderRel.left(slash) : QString();
        const QString name = slash > 0 ? folderRel.mid(slash + 1) : folderRel;
        QTreeWidgetItem *parent = ensureFolder(parentRel);
        auto *item = new QTreeWidgetItem(parent);
        item->setText(0, name);
        item->setData(0, ItemKindRole, QStringLiteral("dir"));
        item->setData(0, DirRelRole, folderRel);
        item->setToolTip(0, tr("Folder: %1 — right-click to rename, delete or add a note").arg(folderRel));
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        folderItems.insert(folderRel, item);
        return item;
    };

    for (const NoteEntry &entry : m_notes) {
        QTreeWidgetItem *parent = ensureFolder(entry.folder);
        auto *item = new QTreeWidgetItem(parent);
        item->setText(0, entry.title);
        item->setData(0, ItemKindRole, QStringLiteral("note"));
        item->setData(0, NoteRelRole, entry.relPath);
        item->setToolTip(0, entry.folder.isEmpty() ? entry.title : entry.relPath);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    }

    // Expand everything on the first fill; afterwards keep the user's state.
    for (auto it = folderItems.begin(); it != folderItems.end(); ++it)
        it.value()->setExpanded(wasEmpty || m_expandedFolders.contains(it.key()));

    if (!m_currentRel.isEmpty()) {
        std::function<QTreeWidgetItem *(QTreeWidgetItem *)> findNote = [&](QTreeWidgetItem *parent) -> QTreeWidgetItem * {
            for (int i = 0; i < parent->childCount(); ++i) {
                QTreeWidgetItem *child = parent->child(i);
                if (child->data(0, ItemKindRole).toString() == QStringLiteral("note")
                    && child->data(0, NoteRelRole).toString() == m_currentRel)
                    return child;
                if (QTreeWidgetItem *found = findNote(child))
                    return found;
            }
            return nullptr;
        };
        if (QTreeWidgetItem *item = findNote(m_tree->invisibleRootItem())) {
            m_tree->setCurrentItem(item);
            m_tree->scrollToItem(item);
        }
    } else {
        m_tree->setCurrentItem(nullptr);
    }
}

QList<NotesWidget::NoteEntry> NotesWidget::recentEntries() const
{
    QList<NoteEntry> result;
    for (const QString &rel : m_recentRel) {
        for (const NoteEntry &entry : m_notes) {
            if (entry.relPath == rel) {
                result.append(entry);
                break;
            }
        }
    }
    return result;
}

QString NotesWidget::recentSettingsPath() const
{
    const QByteArray hash = QCryptographicHash::hash(m_vaultPath.toUtf8(), QCryptographicHash::Sha1).toHex();
    return QDir::homePath() + QStringLiteral("/.config/cutefish-study/recent-") + QString::fromLatin1(hash)
            + QStringLiteral(".ini");
}

void NotesWidget::seedRecentForPath()
{
    m_recentRel.clear();
    if (m_vaultPath.isEmpty())
        return;
    QSettings settings(recentSettingsPath(), QSettings::IniFormat);
    m_recentRel = settings.value(QStringLiteral("recent")).toStringList();
}

void NotesWidget::rememberRecent(const QString &relPath)
{
    if (relPath.isEmpty())
        return;
    m_recentRel.removeAll(relPath);
    m_recentRel.prepend(relPath);
    while (m_recentRel.size() > 8)
        m_recentRel.removeLast();
    QSettings settings(recentSettingsPath(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("recent"), m_recentRel);
    settings.sync();
}

void NotesWidget::refreshRecent()
{
    if (!m_recentList || !m_recentLabel)
        return;
    m_recentList->clear();
    int shown = 0;
    for (const NoteEntry &entry : recentEntries()) {
        if (entry.relPath == m_currentRel)
            continue;
        auto *item = new QListWidgetItem(entry.title, m_recentList);
        item->setData(NoteRelRole, entry.relPath);
        item->setToolTip(entry.folder.isEmpty() ? entry.title : entry.relPath);
        if (++shown >= 4)
            break;
    }
    const bool any = shown > 0;
    m_recentLabel->setVisible(any);
    m_recentList->setVisible(any);
    if (m_recentSeparator)
        m_recentSeparator->setVisible(any);
    if (any)
        m_recentList->setFixedHeight(shown * 30 + 4);
}

// ------------------------------------------------------------- file actions

void NotesWidget::clearCurrentNote()
{
    m_saveTimer->stop();
    m_previewTimer->stop();
    m_currentPath.clear();
    m_currentRel.clear();
    m_currentTitle.clear();
    m_modified = false;
    m_loading = true;
    if (m_editor)
        m_editor->clear();
    m_formulas.clear();
    m_loading = false;
    if (m_titleLabel)
        m_titleLabel->setText(tr("Note"));
    if (m_workspaceStack)
        m_workspaceStack->setCurrentWidget(m_emptyPage);
    updateCounts();
    emit titleChanged(QString());
}

void NotesWidget::newNote()
{
    newNoteInFolder(selectedFolderRel());
}

void NotesWidget::newNoteInFolder(const QString &relFolder)
{
    if (m_vaultPath.isEmpty())
        setVaultPath(defaultVaultPath());
    if (m_vaultPath.isEmpty())
        return;
    if (!maybeSave())
        return;

    QString folder = relFolder;
    folder.replace(QLatin1Char('\\'), QLatin1Char('/'));
    folder.remove(QRegularExpression(QStringLiteral("^/+")));
    const QString folderAbs = folder.isEmpty() ? m_vaultPath : absolutePath(folder);
    if (!QDir().mkpath(folderAbs)) {
        setStatus(tr("Could not create the folder for the new note."), true);
        return;
    }

    const QString rel = uniqueChildPath(folder, QStringLiteral("Untitled"), QStringLiteral(".md"));
    const QString abs = absolutePath(rel);
    QSaveFile file(abs);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setStatus(tr("Could not create the new note."), true);
        return;
    }
    file.write("# Untitled\n\n");
    if (!file.commit()) {
        setStatus(tr("Could not save the new note."), true);
        return;
    }
    if (!folder.isEmpty())
        m_expandedFolders.insert(folder);
    rebuildIndex();
    refreshTree();
    if (openRelativePath(rel)) {
        m_editor->setFocus();
        QTextCursor cursor = m_editor->textCursor();
        cursor.movePosition(QTextCursor::End);
        m_editor->setTextCursor(cursor);
        setStatus(tr("New note created. Right-click a note to rename it."));
    }
}

QString NotesWidget::uniqueChildPath(const QString &folderRel, const QString &baseName, const QString &extension) const
{
    const QString cleanFolder = folderRel.trimmed().isEmpty() ? QString() : QDir::cleanPath(folderRel);
    for (int number = 1; number < 100000; ++number) {
        const QString name = number == 1 ? baseName : QStringLiteral("%1 %2").arg(baseName).arg(number);
        const QString rel = cleanFolder.isEmpty() || cleanFolder == QStringLiteral(".")
                ? name + extension
                : cleanFolder + QLatin1Char('/') + name + extension;
        if (!QFileInfo::exists(absolutePath(rel)))
            return rel;
    }
    return (cleanFolder.isEmpty() ? QString() : cleanFolder + QLatin1Char('/')) + baseName
            + QString::number(QDateTime::currentMSecsSinceEpoch()) + extension;
}

QString NotesWidget::selectedFolderRel() const
{
    if (!m_tree || !m_sideStack || m_sideStack->currentWidget() != m_browsePane)
        return QString();
    QTreeWidgetItem *item = m_tree->currentItem();
    if (!item)
        return QString();
    if (item->data(0, ItemKindRole).toString() == QStringLiteral("dir"))
        return item->data(0, DirRelRole).toString();
    const QString rel = item->data(0, NoteRelRole).toString();
    const int slash = rel.lastIndexOf(QLatin1Char('/'));
    return slash > 0 ? rel.left(slash) : QString();
}

void NotesWidget::newFolder()
{
    if (m_vaultPath.isEmpty())
        setVaultPath(defaultVaultPath());
    if (m_vaultPath.isEmpty())
        return;
    const QString parentRel = selectedFolderRel();
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("New folder"), tr("Folder name"),
                                               QLineEdit::Normal, QString(), &ok).trimmed();
    if (!ok || name.isEmpty())
        return;
    if (name.contains(QLatin1Char('/')) || name.contains(QLatin1Char('\\')) || name == QStringLiteral(".")
        || name == QStringLiteral("..") || name.startsWith(QLatin1Char('.'))) {
        setStatus(tr("Use a simple folder name without slashes or a leading dot."), true);
        return;
    }
    const QString rel = parentRel.isEmpty() ? name : parentRel + QLatin1Char('/') + name;
    if (QFileInfo::exists(absolutePath(rel))) {
        setStatus(tr("A folder with that name already exists."), true);
        return;
    }
    if (!QDir().mkpath(absolutePath(rel))) {
        setStatus(tr("Could not create the folder."), true);
        return;
    }
    m_expandedFolders.insert(parentRel);
    m_expandedFolders.insert(rel);
    rebuildIndex();
    refreshTree();
    setStatus(tr("Folder “%1” created.").arg(name));
}

void NotesWidget::setBaseFontSize(int pixelSize)
{
    pixelSize = qBound(10, pixelSize, 48);
    if (pixelSize == m_baseFontPx)
        return;
    m_baseFontPx = pixelSize;
    if (m_editor) {
        m_editor->baseFontPx = pixelSize;
        m_editor->setFont(uiFont(pixelSize));
        styleDocument();
    }
    if (m_sizeCombo) {
        const QSignalBlocker blocker(m_sizeCombo);
        const int index = m_sizeCombo->findData(pixelSize);
        if (index >= 0)
            m_sizeCombo->setCurrentIndex(index);
    }
    emit baseFontSizeChanged(pixelSize);
}

void NotesWidget::openVaultInExplorer()
{
    if (m_vaultPath.isEmpty())
        setVaultPath(defaultVaultPath());
    if (m_vaultPath.isEmpty())
        return;
    if (!QProcess::startDetached(QStringLiteral("cutefish-filemanager"), QStringList {m_vaultPath})) {
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(m_vaultPath)))
            setStatus(tr("Could not open Explorer."), true);
    }
}

void NotesWidget::refreshAfterFileChange(const QString &selectRel)
{
    rebuildIndex();
    refreshTree();
    refreshRecent();
    if (!m_search->text().trimmed().isEmpty())
        refreshSearch();
    if (!selectRel.isEmpty()) {
        const QSignalBlocker blocker(m_tree);
        std::function<QTreeWidgetItem *(QTreeWidgetItem *)> find = [&](QTreeWidgetItem *parent) -> QTreeWidgetItem * {
            for (int i = 0; i < parent->childCount(); ++i) {
                QTreeWidgetItem *child = parent->child(i);
                if (child->data(0, ItemKindRole).toString() == QStringLiteral("note")
                    && child->data(0, NoteRelRole).toString() == selectRel)
                    return child;
                if (QTreeWidgetItem *found = find(child))
                    return found;
            }
            return nullptr;
        };
        if (QTreeWidgetItem *item = find(m_tree->invisibleRootItem())) {
            m_tree->setCurrentItem(item);
            m_tree->scrollToItem(item);
        }
    }
}

void NotesWidget::renameTreeItem(QTreeWidgetItem *item)
{
    if (!item)
        return;
    const bool isNote = item->data(0, ItemKindRole).toString() == QStringLiteral("note");
    const QString oldRel = isNote ? item->data(0, NoteRelRole).toString() : item->data(0, DirRelRole).toString();
    const QString oldAbs = absolutePath(oldRel);
    const QString oldName = QFileInfo(oldAbs).fileName();
    const QString shownName = isNote ? QFileInfo(oldAbs).completeBaseName() : oldName;
    if (!maybeSave())
        return;
    bool ok = false;
    const QString newName = QInputDialog::getText(this, isNote ? tr("Rename note") : tr("Rename folder"),
                                                  tr("New name"), QLineEdit::Normal, shownName, &ok).trimmed();
    if (!ok || newName.isEmpty() || newName == shownName)
        return;
    if (newName.contains(QLatin1Char('/')) || newName.contains(QLatin1Char('\\')) || newName == QStringLiteral(".")
        || newName == QStringLiteral("..") || newName.startsWith(QLatin1Char('.'))) {
        setStatus(tr("Use a simple name without slashes or a leading dot."), true);
        return;
    }
    const QString parentDir = QFileInfo(oldAbs).absolutePath();
    const QString newAbs = QDir(parentDir).absoluteFilePath(isNote ? newName + QStringLiteral(".md") : newName);
    if (QFileInfo::exists(newAbs)) {
        setStatus(tr("Something with that name already exists."), true);
        return;
    }
    if (!QDir().rename(oldAbs, newAbs)) {
        setStatus(tr("Could not rename “%1”.").arg(shownName), true);
        return;
    }

    const bool renamedCurrent = !m_currentPath.isEmpty()
            && (m_currentPath == oldAbs || m_currentPath.startsWith(oldAbs + QLatin1Char('/')));
    if (renamedCurrent) {
        const QString suffix = m_currentPath == oldAbs ? QString() : m_currentPath.mid(oldAbs.length());
        m_currentPath = QDir::cleanPath(newAbs + suffix);
        m_currentRel = relativePath(m_currentPath);
        m_currentTitle = QFileInfo(m_currentPath).completeBaseName();
        updateNoteTitle();
        emit titleChanged(m_currentTitle);
    }
    rebuildIndex();
    refreshTree();
    refreshRecent();
    if (!m_search->text().trimmed().isEmpty())
        refreshSearch();
    setStatus(isNote ? tr("Note renamed to “%1”.").arg(newName) : tr("Folder renamed to “%1”.").arg(newName));
}

namespace {

// Clear read-only bits on a file or a whole folder tree, so removal never
// fails just because a file came back read-only from a sync or a restore.
void makeWritableRecursive(const QString &path)
{
    const QFileInfo info(path);
    if (!info.exists() || info.isSymLink())
        return;
    if (info.isDir()) {
        QFile::setPermissions(path, info.permissions() | QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                          | QFileDevice::ExeOwner);
        const QFileInfoList entries = QDir(path).entryInfoList(
                QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        for (const QFileInfo &entry : entries) {
            if (!entry.isSymLink())
                makeWritableRecursive(entry.absoluteFilePath());
        }
    } else {
        QFile::setPermissions(path, info.permissions() | QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
}

// Delete a note file or a folder with everything in it. Retries, makes the
// tree writable, and confirms the path is really gone. Returns true when the
// path no longer exists.
bool removePathForcefully(const QString &path)
{
    const auto stillThere = [&path] {
        const QFileInfo check(path);
        return check.exists() || check.isSymLink();
    };
    if (!stillThere())
        return true;
    bool ok = false;
    for (int attempt = 0; attempt < 4 && stillThere(); ++attempt) {
        if (attempt > 0) {
            makeWritableRecursive(path);
            std::this_thread::sleep_for(std::chrono::milliseconds(40));
        }
        const QFileInfo info(path);
        if (info.isDir() && !info.isSymLink())
            ok = QDir(path).removeRecursively();
        else
            ok = QFile::remove(path);
    }
    if (!stillThere())
        return true;
    // Last resort: std::filesystem removes symlinks and trees the same way.
    std::error_code ec;
    std::filesystem::remove_all(std::filesystem::path(path.toStdString()), ec);
    if (!stillThere())
        return true;
    qWarning("NotesWidget: could not delete %s (qt=%d, fs=%s)", qPrintable(path), int(ok),
             ec ? ec.message().c_str() : "ok");
    return false;
}

} // namespace

void NotesWidget::deleteTreeItem(QTreeWidgetItem *item)
{
    if (!item)
        return;
    const bool isNote = item->data(0, ItemKindRole).toString() == QStringLiteral("note");
    const QString rel = isNote ? item->data(0, NoteRelRole).toString() : item->data(0, DirRelRole).toString();
    const QString abs = absolutePath(rel);
    const QString name = isNote ? QFileInfo(abs).completeBaseName() : QFileInfo(abs).fileName();
    const bool affectsCurrent = !m_currentPath.isEmpty()
            && (m_currentPath == abs || m_currentPath.startsWith(abs + QLatin1Char('/')));
    const auto answer = QMessageBox::question(this, tr("Delete"),
                                              isNote ? tr("Delete the note “%1”? This cannot be undone.").arg(name)
                                                     : tr("Delete the folder “%1” and everything in it? This cannot be undone.").arg(name),
                                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;
    const QString oldCurrentRel = m_currentRel;
    if (affectsCurrent) {
        // Do not let a pending autosave recreate the file after deletion.
        m_saveTimer->stop();
        m_previewTimer->stop();
        m_modified = false;
    } else if (!maybeSave()) {
        return;
    }

    // Close the editor first when the open note is the one being deleted, so
    // no late save can recreate the file.
    if (affectsCurrent)
        clearCurrentNote();
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (removePathForcefully(abs))
            break;
        std::this_thread::sleep_for(std::chrono::milliseconds(60));
    }
    if (QFileInfo::exists(abs) || QFileInfo(abs).isSymLink()) {
        qWarning("NotesWidget: delete failed for %s", qPrintable(abs));
        if (affectsCurrent && !oldCurrentRel.isEmpty())
            openRelativePath(oldCurrentRel, false);
        refreshAfterFileChange();
        setStatus(tr("Could not delete “%1”").arg(name), true);
        return;
    }
    // Forget deleted notes in recents and folders that no longer exist.
    const QString prefix = rel + QLatin1Char('/');
    m_recentRel.erase(std::remove_if(m_recentRel.begin(), m_recentRel.end(), [&](const QString &recent) {
                          return recent == rel || recent.startsWith(prefix);
                      }),
                      m_recentRel.end());
    for (auto it = m_expandedFolders.begin(); it != m_expandedFolders.end();) {
        if (*it == rel || it->startsWith(prefix))
            it = m_expandedFolders.erase(it);
        else
            ++it;
    }
    refreshAfterFileChange();
    setStatus(isNote ? tr("Note deleted.") : tr("Folder deleted."));
}

void NotesWidget::onTreeSelectionChanged()
{
    if (m_loading || !m_tree)
        return;
    QTreeWidgetItem *item = m_tree->currentItem();
    if (!item)
        return;
    if (item->data(0, ItemKindRole).toString() != QStringLiteral("note"))
        return;
    const QString rel = item->data(0, NoteRelRole).toString();
    if (!rel.isEmpty() && rel != m_currentRel)
        openRelativePath(rel);
}

void NotesWidget::onTreeContextMenu(const QPoint &pos)
{
    QTreeWidgetItem *item = m_tree->itemAt(pos);
    QMenu menu(this);
    styleMenu(&menu);
    QAction *newNoteHere = nullptr;
    QAction *newFolderHere = nullptr;
    QAction *renameAction = nullptr;
    QAction *deleteAction = nullptr;
    if (!item) {
        newNoteHere = menu.addAction(tr("New note"));
        newFolderHere = menu.addAction(tr("New folder"));
    } else if (item->data(0, ItemKindRole).toString() == QStringLiteral("dir")) {
        newNoteHere = menu.addAction(tr("New note here"));
        newFolderHere = menu.addAction(tr("New folder here"));
        menu.addSeparator();
        renameAction = menu.addAction(tr("Rename…"));
        deleteAction = menu.addAction(tr("Delete…"));
    } else {
        QAction *openAction = menu.addAction(tr("Open"));
        connect(openAction, &QAction::triggered, this, [this, item] {
            const QString rel = item->data(0, NoteRelRole).toString();
            if (!rel.isEmpty())
                openRelativePath(rel);
        });
        menu.addSeparator();
        renameAction = menu.addAction(tr("Rename…"));
        deleteAction = menu.addAction(tr("Delete…"));
    }
    if (newNoteHere) {
        connect(newNoteHere, &QAction::triggered, this, [this, item] {
            QString folder;
            if (item) {
                if (item->data(0, ItemKindRole).toString() == QStringLiteral("dir"))
                    folder = item->data(0, DirRelRole).toString();
                else {
                    const QString rel = item->data(0, NoteRelRole).toString();
                    const int slash = rel.lastIndexOf(QLatin1Char('/'));
                    folder = slash > 0 ? rel.left(slash) : QString();
                }
            } else {
                folder = selectedFolderRel();
            }
            newNoteInFolder(folder);
        });
    }
    if (newFolderHere) {
        connect(newFolderHere, &QAction::triggered, this, [this] { newFolder(); });
    }
    if (renameAction) {
        connect(renameAction, &QAction::triggered, this, [this, item] { renameTreeItem(item); });
    }
    if (deleteAction) {
        connect(deleteAction, &QAction::triggered, this, [this, item] { deleteTreeItem(item); });
    }
    menu.exec(m_tree->viewport()->mapToGlobal(pos));
}

// -------------------------------------------------------------- open / save

bool NotesWidget::openRelativePath(const QString &relPath, bool remember)
{
    QString rel = QDir::cleanPath(relPath);
    rel.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (rel.isEmpty() || rel.startsWith(QStringLiteral("../")) || rel == QStringLiteral("..") || QDir::isAbsolutePath(rel)) {
        setStatus(tr("Invalid note path."), true);
        return false;
    }
    const QString abs = absolutePath(rel);
    QFile file(abs);
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        setStatus(tr("Could not open “%1”.").arg(rel), true);
        return false;
    }
    if (m_currentPath == abs) {
        if (remember)
            rememberRecent(rel);
        refreshRecent();
        return true;
    }
    if (!maybeSave())
        return false;
    const QString text = QString::fromUtf8(file.readAll());
    file.close();

    m_saveTimer->stop();
    m_previewTimer->stop();
    m_currentPath = QFileInfo(abs).absoluteFilePath();
    m_currentRel = relativePath(m_currentPath);
    m_currentTitle = QFileInfo(m_currentPath).completeBaseName();
    m_modified = false;
    m_loading = true;
    loadMarkdownIntoEditor(text);
    m_loading = false;

    updateNoteTitle();
    updateCounts();
    m_workspaceStack->setCurrentWidget(m_editorPage);
    if (remember) {
        rememberRecent(m_currentRel);
        refreshRecent();
    }
    {
        const QSignalBlocker blocker(m_tree);
        refreshTree();
    }
    emit titleChanged(m_currentTitle);
    bool failedFormula = false;
    QString failedError;
    for (auto it = m_formulas.cbegin(); it != m_formulas.cend(); ++it) {
        if (m_latex->isFailed(it.key())) {
            failedFormula = true;
            failedError = m_latex->errorFor(it.key());
            break;
        }
    }
    if (failedFormula)
        setStatus(tr("LaTeX error: %1").arg(shortLatexError(failedError)), true);
    else
        setStatus(tr("Opened “%1”").arg(m_currentTitle));
    updateResponsive();
    return true;
}

void NotesWidget::openNoteByTitle(const QString &title)
{
    const QString wanted = title.trimmed();
    if (wanted.isEmpty())
        return;
    if (m_vaultPath.isEmpty()) {
        setStatus(tr("No vault is open."), true);
        return;
    }
    rebuildIndex();
    for (const NoteEntry &entry : m_notes) {
        if (entry.title.compare(wanted, Qt::CaseInsensitive) == 0) {
            openRelativePath(entry.relPath);
            return;
        }
    }
    for (const NoteEntry &entry : m_notes) {
        if (entry.title.compare(cleanTitle(wanted), Qt::CaseInsensitive) == 0) {
            openRelativePath(entry.relPath);
            return;
        }
    }
    setStatus(tr("No note named “%1”.").arg(wanted), true);
}

bool NotesWidget::saveCurrentNow()
{
    if (m_currentPath.isEmpty())
        return true;
    if (!m_modified)
        return true;
    QSaveFile file(m_currentPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setStatus(tr("Could not save “%1”.").arg(m_currentTitle), true);
        return false;
    }
    const QByteArray data = serializeDocumentToMarkdown().toUtf8();
    if (file.write(data) != data.size() || !file.commit()) {
        setStatus(tr("Could not save “%1”.").arg(m_currentTitle), true);
        return false;
    }
    m_modified = false;
    m_editor->document()->setModified(false);
    updateCounts();
    return true;
}

void NotesWidget::saveWithTimer()
{
    if (m_currentPath.isEmpty())
        return;
    if (saveCurrentNow())
        setStatus(tr("Saved locally"));
}

void NotesWidget::onEditorChanged()
{
    if (m_loading || m_refreshingFormula || m_currentPath.isEmpty())
        return;
    setModified(true);
    updateCounts();
    m_saveTimer->start();
}

void NotesWidget::onPreviewTimer()
{
    refreshFormulaImages();
}

void NotesWidget::setModified(bool modified)
{
    m_modified = modified;
    if (m_editor)
        m_editor->document()->setModified(modified);
}

void NotesWidget::updateNoteTitle()
{
    if (!m_titleLabel)
        return;
    m_titleLabel->setText(m_currentTitle.isEmpty() ? tr("Note") : m_currentTitle);
    m_titleLabel->setToolTip(m_currentRel);
}

void NotesWidget::updateCounts()
{
    if (!m_countLabel)
        return;
    if (m_currentPath.isEmpty() || !m_editor) {
        m_countLabel->clear();
        return;
    }
    const QString text = m_editor->toPlainText();
    static const QRegularExpression wordRe(QStringLiteral("[\\p{L}\\p{N}]+(?:['’\\-][\\p{L}\\p{N}]+)*"));
    int words = 0;
    auto it = wordRe.globalMatch(text);
    while (it.hasNext()) {
        it.next();
        ++words;
    }
    m_countLabel->setText(tr("%1 words · %2 characters").arg(words).arg(text.size()));
}

void NotesWidget::setStatus(const QString &text, bool error)
{
    if (m_statusLabel) {
        m_statusLabel->setText(text);
        m_statusLabel->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::css(error ? Theme::danger() : Theme::muted())));
        m_statusLabel->setToolTip(text);
    }
    emit statusMessage(text);
}

// ------------------------------------------------------------------- search

void NotesWidget::focusSearch()
{
    if (!m_treeVisible)
        setTreeVisible(true);
    if (m_sideStack)
        m_sideStack->setCurrentWidget(m_browsePane);
    if (m_search) {
        m_search->setFocus();
        m_search->selectAll();
    }
}

void NotesWidget::onSearchChanged(const QString &text)
{
    if (!m_sideStack)
        return;
    if (text.trimmed().isEmpty()) {
        m_sideStack->setCurrentWidget(m_browsePane);
        if (m_searchResults)
            m_searchResults->clear();
        return;
    }
    m_sideStack->setCurrentWidget(m_searchPage);
    refreshSearch();
}

void NotesWidget::refreshSearch()
{
    if (!m_searchResults || !m_resultHint)
        return;
    m_searchResults->clear();
    const QString query = m_search->text().trimmed();
    if (query.isEmpty()) {
        m_resultHint->setText(tr("Search your vault"));
        return;
    }
    const QStringList terms = query.toLower().split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    struct Hit
    {
        int score = 0;
        bool titleMatch = false;
        QString snippet;
        NoteEntry entry;
    };
    QVector<Hit> hits;
    for (const NoteEntry &entry : m_notes) {
        QFile file(entry.absPath);
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString content = QString::fromUtf8(file.readAll());
        const QString haystack = entry.title + QLatin1Char('\n') + content;
        const QString lower = haystack.toLower();
        bool all = true;
        for (const QString &term : terms) {
            if (!lower.contains(term)) {
                all = false;
                break;
            }
        }
        if (!all)
            continue;
        Hit hit;
        hit.entry = entry;
        hit.titleMatch = entry.title.toLower().contains(terms.first());
        hit.score = (hit.titleMatch ? 20 : 0) + (lower.count(terms.first()) > 1 ? 3 : 1);
        const int pos = content.toLower().indexOf(terms.first());
        if (pos >= 0) {
            const int lineStart = content.lastIndexOf(QLatin1Char('\n'), pos) + 1;
            int lineEnd = content.indexOf(QLatin1Char('\n'), pos);
            if (lineEnd < 0)
                lineEnd = content.size();
            QString line = content.mid(lineStart, lineEnd - lineStart).simplified();
            if (line.size() > 64)
                line = line.left(61) + QStringLiteral("…");
            hit.snippet = line;
        } else {
            hit.snippet = entry.folder;
        }
        hits.append(hit);
    }
    std::sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) {
        if (a.score != b.score)
            return a.score > b.score;
        return a.entry.title.compare(b.entry.title, Qt::CaseInsensitive) < 0;
    });

    const int limit = qMin(int(hits.size()), 80);
    for (int i = 0; i < limit; ++i) {
        const Hit &hit = hits.at(i);
        const QString text = hit.snippet.isEmpty() ? hit.entry.title
                                                   : hit.entry.title + QLatin1Char('\n') + hit.snippet;
        auto *item = new QListWidgetItem(text, m_searchResults);
        item->setData(NoteRelRole, hit.entry.relPath);
        item->setToolTip(hit.entry.folder.isEmpty() ? hit.entry.title : hit.entry.relPath);
    }
    if (hits.isEmpty())
        m_resultHint->setText(tr("No notes match “%1”.").arg(query));
    else
        m_resultHint->setText(hits.size() == 1 ? tr("1 note found") : tr("%1 notes found").arg(hits.size()));
}

void NotesWidget::onRecentActivated()
{
    if (!m_recentList || !m_recentList->currentItem())
        return;
    const QString rel = m_recentList->currentItem()->data(NoteRelRole).toString();
    if (!rel.isEmpty())
        openRelativePath(rel);
}

void NotesWidget::onSearchResultActivated()
{
    if (!m_searchResults || !m_searchResults->currentItem())
        return;
    const QString rel = m_searchResults->currentItem()->data(NoteRelRole).toString();
    if (rel.isEmpty())
        return;
    {
        const QSignalBlocker blocker(m_search);
        m_search->clear();
    }
    if (m_sideStack)
        m_sideStack->setCurrentWidget(m_browsePane);
    openRelativePath(rel);
}

// ------------------------------------------------------------------ preview

QStringList NotesWidget::availableTitles() const
{
    QStringList titles;
    for (const NoteEntry &entry : m_notes)
        titles.append(entry.title);
    return titles;
}

QStringList NotesWidget::backlinksFor(const QString &title) const
{
    QStringList result;
    if (title.trimmed().isEmpty())
        return result;
    const QString escaped = QRegularExpression::escape(title.trimmed());
    const QRegularExpression pattern(QStringLiteral("\\[\\[\\s*") + escaped
                                     + QStringLiteral("\\s*(?:\\|[^\\]]*)?\\]\\]"),
                                     QRegularExpression::CaseInsensitiveOption);
    for (const NoteEntry &entry : m_notes) {
        if (entry.title.compare(title, Qt::CaseInsensitive) == 0)
            continue;
        QFile file(entry.absPath);
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString content = QString::fromUtf8(file.readAll());
        if (pattern.match(content).hasMatch())
            result.append(entry.title);
    }
    std::sort(result.begin(), result.end(), [](const QString &a, const QString &b) {
        return a.compare(b, Qt::CaseInsensitive) < 0;
    });
    return result;
}

// -------------------------------------------------------------- editor model

NoteTextEdit::NoteTextEdit(QWidget *parent)
    : QTextEdit(parent)
{
    setAcceptRichText(true);
}

void NoteTextEdit::contextMenuEvent(QContextMenuEvent *event)
{
    if (contextMenuHandler) {
        contextMenuHandler(event);
        event->accept();
        return;
    }
    QTextEdit::contextMenuEvent(event);
}

void NoteTextEdit::mouseReleaseEvent(QMouseEvent *event)
{
    QTextEdit::mouseReleaseEvent(event);
    if (linkActivated && event->button() == Qt::LeftButton && (event->modifiers() & Qt::ControlModifier)) {
        const QTextCursor cursor = cursorForPosition(event->position().toPoint());
        const QTextCharFormat cf = cursor.charFormat();
        if (cf.isAnchor() && !cf.anchorHref().isEmpty())
            linkActivated(QUrl(cf.anchorHref()));
    }
}

void NoteTextEdit::keyPressEvent(QKeyEvent *event)
{
    QTextCursor cursor = textCursor();
    // Tab and Shift+Tab move between table cells, like in Word.
    if (cursor.currentTable() && (event->key() == Qt::Key_Tab || event->key() == Qt::Key_Backtab)) {
        if (event->key() == Qt::Key_Tab)
            cursor.movePosition(QTextCursor::NextCell);
        else
            cursor.movePosition(QTextCursor::PreviousCell);
        setTextCursor(cursor);
        event->accept();
        return;
    }
    const int basePx = baseFontPx > 0 ? baseFontPx : 14;
    // Markdown heading input rule: "# ", "## " or "### " at the start of a
    // plain line turns that line into a heading and removes the hashes. The
    // heading stays until Return starts the next paragraph.
    if (event->key() == Qt::Key_Space && !cursor.hasSelection() && !cursor.currentTable()
        && !(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
        const QTextBlock block = cursor.block();
        const QString text = block.text();
        const int pos = cursor.positionInBlock();
        int hashes = 0;
        while (hashes < text.size() && text.at(hashes) == QLatin1Char('#'))
            ++hashes;
        if (hashes >= 1 && hashes <= 3 && hashes == text.size() && pos == text.size()
            && block.blockFormat().headingLevel() == 0) {
            const int level = hashes;
            QTextBlockFormat bf = block.blockFormat();
            bf.setHeadingLevel(level);
            bf.setTopMargin(level == 1 ? 10 : 12);
            bf.setBottomMargin(level <= 2 ? 6 : 4);
            QTextCharFormat cf;
            cf.setProperty(QTextFormat::FontPixelSize, headingFontPx(basePx, level));
            cf.setFontWeight(level <= 2 ? QFont::Bold : QFont::DemiBold);
            cf.setForeground(Theme::ink());
            QTextCursor edit(document());
            edit.beginEditBlock();
            edit.setPosition(block.position());
            edit.setPosition(block.position() + qMax(0, block.length() - 1), QTextCursor::KeepAnchor);
            edit.removeSelectedText();
            edit.setBlockFormat(bf);
            edit.setBlockCharFormat(cf);
            edit.endEditBlock();
            edit.setPosition(block.position());
            setTextCursor(edit);
            event->accept();
            return;
        }
    }
    QTextEdit::keyPressEvent(event);
    const bool plainEnter = (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
            && !(event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier));
    // Enter after a heading starts a normal body paragraph, and formatting
    // that was toggled off (or belonged to the previous line) never becomes
    // the default for the new line.
    if (plainEnter) {
        QTextCursor c = textCursor();
        const QTextBlock block = c.block();
        const QTextBlock previous = block.previous();
        const bool startedFromHeading = previous.isValid() && previous.blockFormat().headingLevel() > 0;
        if (block.blockFormat().headingLevel() > 0 && startedFromHeading) {
            c.beginEditBlock();
            QTextBlockFormat bf = block.blockFormat();
            bf.setHeadingLevel(0);
            bf.setTopMargin(2);
            bf.setBottomMargin(6);
            c.setBlockFormat(bf);
            QTextCharFormat cf;
            cf.setProperty(QTextFormat::FontPixelSize, basePx);
            cf.setFontWeight(QFont::Normal);
            cf.setFontItalic(false);
            cf.setFontStrikeOut(false);
            cf.setForeground(Theme::ink());
            c.setBlockCharFormat(cf);
            c.endEditBlock();
            setTextCursor(c);
        } else if (c.block().text().isEmpty()) {
            const QTextCharFormat bcf = c.blockCharFormat();
            if (startedFromHeading || bcf.fontWeight() >= QFont::Bold || bcf.fontItalic()
                || bcf.fontStrikeOut() || bcf.intProperty(QTextFormat::FontPixelSize) != basePx) {
                QTextCharFormat body;
                body.setProperty(QTextFormat::FontPixelSize, basePx);
                body.setFontWeight(QFont::Normal);
                body.setFontItalic(false);
                body.setFontStrikeOut(false);
                body.setForeground(Theme::ink());
                QTextCursor fix(document());
                fix.setPosition(c.position());
                fix.setBlockCharFormat(body);
                setTextCursor(fix);
            }
        }
    }
}

namespace {

constexpr int kMaxFormulaWidth = 620;

// Characters that would turn plain text into Markdown syntax on the next load.
QString escapeMarkdownText(const QString &text, bool inTable)
{
    QString out;
    out.reserve(text.size() + 8);
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (c == QLatin1Char('\\') || c == QLatin1Char('*') || c == QLatin1Char('_')
            || c == QLatin1Char('`') || c == QLatin1Char('[') || c == QLatin1Char(']')
            || c == QLatin1Char('$') || (inTable && c == QLatin1Char('|'))) {
            out += QLatin1Char('\\');
            out += c;
        } else if (c == QChar::LineSeparator) {
            out += inTable ? QStringLiteral(" ") : QStringLiteral("  \n");
        } else {
            out += c;
        }
    }
    return out;
}

struct InlineRun
{
    QString text;
    bool bold = false;
    bool italic = false;
    bool strike = false;
    bool code = false;
    QString href;
    bool isImage = false;
    QString imageTex;
    bool imageDisplay = false;
    QString imageName;
};

bool sameRunStyle(const InlineRun &a, const InlineRun &b)
{
    return !a.isImage && !b.isImage && a.bold == b.bold && a.italic == b.italic
            && a.strike == b.strike && a.code == b.code && a.href == b.href;
}

QString runToMarkdown(const InlineRun &run, bool inHeading, bool inTable)
{
    if (run.isImage) {
        if (!run.imageTex.isEmpty()) {
            if (run.imageDisplay)
                return QStringLiteral("$$\n") + run.imageTex + QStringLiteral("\n$$");
            return QStringLiteral("$") + run.imageTex + QLatin1Char('$');
        }
        return QStringLiteral("![](") + run.imageName + QLatin1Char(')');
    }
    if (!run.href.isEmpty()) {
        if (run.href.startsWith(QStringLiteral("note:"), Qt::CaseInsensitive)) {
            const QString title = noteTitleFromUrl(QUrl(run.href));
            const QString label = run.text.trimmed();
            if (label.compare(title, Qt::CaseInsensitive) == 0 || label.isEmpty())
                return QStringLiteral("[[") + title + QStringLiteral("]]");
            return QStringLiteral("[[") + title + QLatin1Char('|') + label + QStringLiteral("]]");
        }
        return QStringLiteral("[") + run.text + QStringLiteral("](") + run.href + QLatin1Char(')');
    }
    QString core = run.text;
    QString lead;
    QString tail;
    while (!core.isEmpty() && core.at(0).isSpace()) {
        lead += core.at(0);
        core.remove(0, 1);
    }
    while (!core.isEmpty() && core.at(core.size() - 1).isSpace()) {
        tail.prepend(core.at(core.size() - 1));
        core.chop(1);
    }
    if (core.isEmpty())
        return run.text;
    QString body = escapeMarkdownText(core, inTable);
    if (run.code)
        body = QStringLiteral("`") + body + QLatin1Char('`');
    if (run.strike)
        body = QStringLiteral("~~") + body + QStringLiteral("~~");
    if (run.italic)
        body = QLatin1Char('*') + body + QLatin1Char('*');
    if (run.bold && !inHeading)
        body = QStringLiteral("**") + body + QStringLiteral("**");
    return lead + body + tail;
}

QString inlineMarkdown(const QTextBlock &block, bool inTable)
{
    const bool inHeading = block.blockFormat().headingLevel() > 0;
    QVector<InlineRun> runs;
    for (auto it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        if (!fragment.isValid())
            continue;
        const QTextCharFormat cf = fragment.charFormat();
        if (cf.isImageFormat()) {
            InlineRun run;
            run.isImage = true;
            const QVariant tex = cf.property(NotesWidget::FormulaTexProperty);
            if (tex.isValid()) {
                run.imageTex = tex.toString();
                run.imageDisplay = cf.property(NotesWidget::FormulaDisplayProperty).toBool();
            } else {
                run.imageName = cf.toImageFormat().name();
            }
            runs.append(run);
            continue;
        }
        const QString text = fragment.text();
        if (text.isEmpty())
            continue;
        InlineRun run;
        run.text = text;
        run.bold = cf.fontWeight() >= QFont::Bold;
        run.italic = cf.fontItalic();
        run.strike = cf.fontStrikeOut();
        run.code = cf.fontFixedPitch();
        if (cf.isAnchor())
            run.href = cf.anchorHref();
        if (!runs.isEmpty() && sameRunStyle(runs.last(), run))
            runs.last().text += text;
        else
            runs.append(run);
    }
    QString out;
    for (const InlineRun &run : runs)
        out += runToMarkdown(run, inHeading, inTable);
    return out;
}

QString tableToMarkdown(QTextTable *table)
{
    if (!table || table->rows() <= 0 || table->columns() <= 0)
        return QString();
    const int rows = table->rows();
    const int cols = table->columns();
    QString out;
    for (int r = 0; r < rows; ++r) {
        QStringList cells;
        for (int c = 0; c < cols; ++c) {
            const QTextTableCell cell = table->cellAt(r, c);
            QStringList parts;
            const QTextBlock lastBlock = cell.lastCursorPosition().block();
            for (QTextBlock b = cell.firstCursorPosition().block(); b.isValid(); b = b.next()) {
                parts << inlineMarkdown(b, true).trimmed();
                if (b == lastBlock)
                    break;
            }
            QString text = parts.join(QStringLiteral(" ")).trimmed();
            text.replace(QLatin1Char('\n'), QLatin1Char(' '));
            cells << (text.isEmpty() ? QStringLiteral(" ") : text);
        }
        out += QStringLiteral("| ") + cells.join(QStringLiteral(" | ")) + QStringLiteral(" |\n");
        if (r == 0) {
            QStringList seps;
            for (int c = 0; c < cols; ++c)
                seps << QStringLiteral(" --- ");
            out += QStringLiteral("|") + seps.join(QStringLiteral("|")) + QStringLiteral("|\n");
        }
    }
    return out;
}

struct FormulaHit
{
    int start = -1;
    int length = 0;
    QString key;
    QString tex;
    bool display = false;
};

FormulaHit formulaAtPosition(QTextDocument *doc, int position)
{
    FormulaHit hit;
    if (!doc)
        return hit;
    const QTextBlock block = doc->findBlock(qBound(0, position, qMax(0, doc->characterCount() - 1)));
    if (!block.isValid())
        return hit;
    for (auto it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        if (!fragment.isValid())
            continue;
        const QTextCharFormat cf = fragment.charFormat();
        if (!cf.isImageFormat())
            continue;
        const QVariant tex = cf.property(NotesWidget::FormulaTexProperty);
        if (!tex.isValid())
            continue;
        if (position >= fragment.position() && position <= fragment.position() + fragment.length()) {
            hit.start = int(fragment.position());
            hit.length = int(fragment.length());
            hit.key = cf.property(NotesWidget::FormulaKeyProperty).toString();
            hit.tex = tex.toString();
            hit.display = cf.property(NotesWidget::FormulaDisplayProperty).toBool();
            return hit;
        }
    }
    return hit;
}

QString formulaPlaceholderUrl(const QString &key, bool failed)
{
    return (failed ? QStringLiteral("formula-failed:") : QStringLiteral("formula-pending:")) + key;
}

} // namespace

QString NotesWidget::currentMarkdown() const
{
    return serializeDocumentToMarkdown();
}

bool NotesWidget::activateLink(const QUrl &url)
{
    onAnchorClicked(url);
    return true;
}

// ------------------------------------------------------- document <-> text

void NotesWidget::registerFormulaPlaceholder(const QString &key, bool failed, const QString &error)
{
    if (!m_editor)
        return;
    QString label = failed ? tr("LaTeX error") : tr("Compiling formula…");
    if (failed && !error.trimmed().isEmpty())
        label = tr("LaTeX error: %1").arg(shortLatexError(error));
    const QFont f = uiFont(11, QFont::DemiBold);
    const QFontMetrics fm(f);
    const int width = qBound(60, fm.horizontalAdvance(label) + 22, 420);
    QPixmap pm(width, 24);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const bool dark = Theme::dark();
    p.setPen(QPen(failed ? QColor(0xD9, 0x53, 0x4F, 140) : (dark ? Theme::hairline() : QColor(0xB9, 0xC8, 0xDC)), 1.0));
    p.setBrush(failed ? (dark ? QColor(0x4A, 0x27, 0x28) : QColor(0xFD, 0xEC, 0xEC))
                      : (dark ? QColor(0x2D, 0x34, 0x41) : QColor(0xF2, 0xF5, 0xFA)));
    p.drawRoundedRect(QRectF(0.5, 0.5, width - 1.0, 23.0), 7.0, 7.0);
    p.setFont(f);
    p.setPen(failed ? QColor(0xB0, 0x38, 0x34) : Theme::muted());
    p.drawText(QRectF(0, 0, width, 24), Qt::AlignCenter, fm.elidedText(label, Qt::ElideRight, width - 14));
    p.end();
    m_editor->document()->addResource(QTextDocument::ImageResource,
                                      QUrl(formulaPlaceholderUrl(key, failed)), pm.toImage());
}

QTextImageFormat NotesWidget::formulaImageFormat(const QString &key, const QString &tex, bool display)
{
    QTextImageFormat f;
    f.setProperty(FormulaTexProperty, tex);
    f.setProperty(FormulaDisplayProperty, display);
    f.setProperty(FormulaKeyProperty, key);
    const QString png = m_latex->imagePath(key);
    const bool cached = QFileInfo(png).exists() && QFileInfo(png).size() > 0;
    if (cached) {
        const QString url = QUrl::fromLocalFile(png).toString(QUrl::FullyEncoded);
        const QImage image(png);
        if (!image.isNull() && m_editor) {
            m_editor->document()->addResource(QTextDocument::ImageResource, QUrl(url), image);
            double w = image.width();
            double h = image.height();
            if (w > kMaxFormulaWidth) {
                const double ratio = kMaxFormulaWidth / w;
                w *= ratio;
                h *= ratio;
            }
            f.setWidth(std::round(w));
            f.setHeight(std::round(h));
        }
        f.setName(url);
    } else if (m_latex->isFailed(key)) {
        registerFormulaPlaceholder(key, true, m_latex->errorFor(key));
        f.setName(formulaPlaceholderUrl(key, true));
    } else {
        registerFormulaPlaceholder(key, false);
        f.setName(formulaPlaceholderUrl(key, false));
    }
    return f;
}

void NotesWidget::loadMarkdownIntoEditor(const QString &markdown)
{
    if (!m_editor)
        return;
    const bool previousLoading = m_loading;
    m_loading = true;
    QTextDocument *doc = m_editor->document();
    doc->clear();
    doc->setDocumentMargin(14);
    doc->setDefaultFont(uiFont(m_baseFontPx));
    m_formulas.clear();

    QString source = markdown;
    while (source.endsWith(QLatin1Char('\n')))
        source.chop(1);

    // [[Wiki links]] become internal note: links.
    {
        static const QRegularExpression wiki(QStringLiteral("\\[\\[([^\\]\\|\\n]+)(?:\\|([^\\]\\n]+))?\\]\\]"));
        QString replaced;
        replaced.reserve(source.size() + 32);
        int pos = 0;
        auto it = wiki.globalMatch(source);
        while (it.hasNext()) {
            const auto match = it.next();
            replaced += source.mid(pos, match.capturedStart() - pos);
            const QString target = match.captured(1).trimmed();
            const QString label = match.captured(2).trimmed().isEmpty() ? target : match.captured(2).trimmed();
            replaced += QStringLiteral("[") + markdownLinkLabel(label) + QStringLiteral("](") + noteUrlFor(target)
                    + QLatin1Char(')');
            pos = match.capturedEnd();
        }
        replaced += source.mid(pos);
        source = replaced;
    }

    // Formulas become images: a cached PNG, a compiling pill or an error pill.
    // Qt's Markdown importer loses the first header cell of a table that comes
    // directly after a block quote. A zero-width paragraph between the two
    // avoids that importer bug; it is invisible and is not saved back.
    {
        const QStringList lines = source.split(QLatin1Char('\n'));
        QStringList fixed;
        static const QRegularExpression tableRule(QStringLiteral("^\\s*\\|?\\s*:?-{3,}"));
        for (int i = 0; i < lines.size(); ++i) {
            const QString line = lines.at(i);
            const QString next = i + 1 < lines.size() ? lines.at(i + 1) : QString();
            if (line.trimmed().startsWith(QLatin1Char('|')) && tableRule.match(next).hasMatch()) {
                int j = fixed.size() - 1;
                while (j >= 0 && fixed.at(j).trimmed().isEmpty())
                    --j;
                if (j >= 0 && fixed.at(j).trimmed().startsWith(QLatin1Char('>'))) {
                    fixed << QStringLiteral("\u200B") << QString();
                }
            }
            fixed << line;
        }
        source = fixed.join(QLatin1Char('\n'));
    }

    const QVector<MathSpan> spans = findMathSpans(source);
    QString substituted;
    substituted.reserve(source.size() + 128);
    int last = 0;
    for (const MathSpan &span : spans) {
        substituted += source.mid(last, span.start - last);
        const QString key = m_latex->keyFor(span.tex, span.display);
        m_formulas.insert(key, FormulaDef {span.tex, span.display});
        const QString png = m_latex->imagePath(key);
        const bool cached = QFileInfo(png).exists() && QFileInfo(png).size() > 0;
        QString name;
        if (cached) {
            name = QUrl::fromLocalFile(png).toString(QUrl::FullyEncoded);
        } else if (m_latex->isFailed(key)) {
            name = formulaPlaceholderUrl(key, true);
        } else {
            if (!m_latex->isPending(key))
                m_latex->request(span.tex, span.display);
            name = formulaPlaceholderUrl(key, false);
        }
        const QString imageMd = QStringLiteral("![formula](") + name + QLatin1Char(')');
        if (span.display)
            substituted += QStringLiteral("\n\n") + imageMd + QStringLiteral("\n\n");
        else
            substituted += imageMd;
        last = span.start + span.length;
    }
    substituted += source.mid(last);

    doc->setMarkdown(substituted, QTextDocument::MarkdownDialectGitHub);
    m_loading = previousLoading;
    styleDocument();
    m_loading = true;
    doc->setModified(false);
    m_modified = false;
    QTextCursor cursor(doc);
    cursor.movePosition(QTextCursor::Start);
    m_editor->setTextCursor(cursor);
    m_loading = previousLoading;
}

void NotesWidget::styleDocument()
{
    if (!m_editor)
        return;
    const bool previousLoading = m_loading;
    m_loading = true;
    QTextDocument *doc = m_editor->document();
    doc->setDefaultFont(uiFont(m_baseFontPx));
    QVector<int> centeredBlocks;

    for (QTextBlock block = doc->begin(); block.isValid(); block = block.next()) {
        const QTextBlockFormat blockFormat = block.blockFormat();
        const int level = blockFormat.headingLevel();
        if (level > 0) {
            QTextCursor c(doc);
            c.setPosition(block.position());
            c.setPosition(block.position() + qMax(0, block.length() - 1), QTextCursor::KeepAnchor);
            QTextCharFormat cf;
            cf.setProperty(QTextFormat::FontPixelSize, headingFontPx(m_baseFontPx, level));
            cf.setFontWeight(level <= 2 ? QFont::Bold : QFont::DemiBold);
            cf.setForeground(Theme::ink());
            c.mergeCharFormat(cf);
            QTextBlockFormat headingFormat = blockFormat;
            headingFormat.setTopMargin(level == 1 ? 10 : 12);
            headingFormat.setBottomMargin(level <= 2 ? 6 : 4);
            c.setBlockFormat(headingFormat);
        } else {
            QTextBlockFormat bodyFormat = blockFormat;
            bodyFormat.setTopMargin(2);
            bodyFormat.setBottomMargin(block.textList() ? 3 : 6);
            if (bodyFormat.lineHeightType() == QTextBlockFormat::SingleHeight)
                bodyFormat.setLineHeight(3, QTextBlockFormat::LineDistanceHeight);
            QTextCursor c(doc);
            c.setPosition(block.position());
            c.setBlockFormat(bodyFormat);
        }
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (!fragment.isValid())
                continue;
            const QTextCharFormat cf = fragment.charFormat();
            if (cf.isImageFormat()) {
                const QTextImageFormat imageFormat = cf.toImageFormat();
                const QString name = imageFormat.name();
                QString key;
                QString localPath;
                if (name.startsWith(QStringLiteral("file:")))
                    localPath = QFileInfo(QUrl(name).toLocalFile()).canonicalFilePath();
                else if (name.startsWith(QLatin1Char('/')))
                    localPath = QFileInfo(name).canonicalFilePath();
                if (!localPath.isEmpty()
                    && QFileInfo(localPath).absolutePath() == QDir(m_latex->cacheDirectory()).absolutePath()
                    && localPath.endsWith(QStringLiteral(".png"))) {
                    key = QFileInfo(localPath).completeBaseName();
                } else if (name.startsWith(QStringLiteral("formula-pending:"))
                           || name.startsWith(QStringLiteral("formula-failed:"))) {
                    key = name.mid(name.indexOf(QLatin1Char(':')) + 1);
                }
                if (key.isEmpty() || !m_formulas.contains(key))
                    continue;
                const FormulaDef def = m_formulas.value(key);
                QTextCursor c(doc);
                c.setPosition(fragment.position());
                c.setPosition(fragment.position() + fragment.length(), QTextCursor::KeepAnchor);
                c.setCharFormat(formulaImageFormat(key, def.tex, def.display));
                if (def.display)
                    centeredBlocks.append(block.position());
            } else {
                // Body text follows the text size option; bold, italic and
                // strikethrough on the fragment stay as they are.
                const int wantedPx = level > 0 ? headingFontPx(m_baseFontPx, level) : m_baseFontPx;
                if (cf.intProperty(QTextFormat::FontPixelSize) != wantedPx || cf.isAnchor()) {
                    QTextCursor c(doc);
                    c.setPosition(fragment.position());
                    c.setPosition(fragment.position() + fragment.length(), QTextCursor::KeepAnchor);
                    QTextCharFormat sizeFmt;
                    sizeFmt.setProperty(QTextFormat::FontPixelSize, wantedPx);
                    if (cf.isAnchor()) {
                        sizeFmt.setForeground(Theme::accent());
                        sizeFmt.setFontUnderline(false);
                    }
                    c.mergeCharFormat(sizeFmt);
                }
            }
        }
    }
    for (int position : centeredBlocks) {
        QTextCursor c(doc);
        c.setPosition(qBound(0, position, qMax(0, doc->characterCount() - 1)));
        QTextBlockFormat bf = c.blockFormat();
        bf.setAlignment(Qt::AlignHCenter);
        bf.setTopMargin(4);
        bf.setBottomMargin(4);
        c.setBlockFormat(bf);
    }
    const QTextFrameFormat rootFormat = doc->rootFrame()->frameFormat();
    Q_UNUSED(rootFormat);
    const auto frames = doc->rootFrame()->childFrames();
    for (QTextFrame *frame : frames) {
        if (auto *table = qobject_cast<QTextTable *>(frame))
            styleTable(table);
    }
    // setMarkdown may drop image resources, so register every placeholder again.
    for (auto it = m_formulas.cbegin(); it != m_formulas.cend(); ++it) {
        const QString key = it.key();
        const QFileInfo png(m_latex->imagePath(key));
        if (png.exists() && png.size() > 0)
            continue;
        if (m_latex->isFailed(key)) {
            registerFormulaPlaceholder(key, true, m_latex->errorFor(key));
            setStatus(tr("LaTeX error: %1").arg(shortLatexError(m_latex->errorFor(key))), true);
        } else {
            registerFormulaPlaceholder(key, false);
        }
    }
    m_loading = previousLoading;
}

void NotesWidget::styleTable(QTextTable *table)
{
    if (!table)
        return;
    QTextTableFormat fmt = table->format();
    fmt.setBorder(1.0);
    fmt.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
    fmt.setBorderBrush(Theme::hairline());
    fmt.setCellPadding(8);
    fmt.setCellSpacing(0);
    fmt.setWidth(QTextLength(QTextLength::PercentageLength, 100));
    table->setFormat(fmt);
    if (table->rows() > 0) {
        for (int c = 0; c < table->columns(); ++c) {
            QTextTableCell cell = table->cellAt(0, c);
            if (!cell.isValid())
                continue;
            QTextTableCellFormat cellFormat = cell.format().toTableCellFormat();
            cellFormat.setBackground(Theme::cardAlt());
            cell.setFormat(cellFormat);
            QTextCursor cc(cell.firstCursorPosition());
            cc.setPosition(cell.lastCursorPosition().position(), QTextCursor::KeepAnchor);
            QTextCharFormat cf;
            cf.setFontWeight(QFont::DemiBold);
            cf.setForeground(Theme::ink());
            cc.mergeCharFormat(cf);
        }
    }
}

void NotesWidget::refreshFormulaImages()
{
    if (!m_editor || m_currentPath.isEmpty())
        return;
    QTextDocument *doc = m_editor->document();
    struct Change
    {
        int position = 0;
        int length = 0;
        QTextImageFormat format;
    };
    QVector<Change> changes;
    bool failedFound = false;
    QString failedText;
    for (QTextBlock block = doc->begin(); block.isValid(); block = block.next()) {
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (!fragment.isValid() || !fragment.charFormat().isImageFormat())
                continue;
            const QTextCharFormat cf = fragment.charFormat();
            const QVariant keyVar = cf.property(FormulaKeyProperty);
            if (!keyVar.isValid())
                continue;
            const QString key = keyVar.toString();
            if (!m_formulas.contains(key))
                continue;
            const FormulaDef def = m_formulas.value(key);
            const QFileInfo png(m_latex->imagePath(key));
            const bool cached = png.exists() && png.size() > 0;
            if (cached) {
                const QString url = QUrl::fromLocalFile(png.absoluteFilePath()).toString(QUrl::FullyEncoded);
                const QImage image(png.absoluteFilePath());
                if (!image.isNull())
                    doc->addResource(QTextDocument::ImageResource, QUrl(url), image);
            } else if (m_latex->isFailed(key)) {
                failedFound = true;
                failedText = m_latex->errorFor(key);
                registerFormulaPlaceholder(key, true, failedText);
            } else {
                registerFormulaPlaceholder(key, false);
            }
            const QTextImageFormat current = cf.toImageFormat();
            const QString wantedName = cached
                    ? QUrl::fromLocalFile(png.absoluteFilePath()).toString(QUrl::FullyEncoded)
                    : formulaPlaceholderUrl(key, m_latex->isFailed(key));
            if (current.name() != wantedName) {
                changes.append({int(fragment.position()), int(fragment.length()),
                                formulaImageFormat(key, def.tex, def.display)});
            }
        }
    }
    if (!changes.isEmpty()) {
        m_refreshingFormula = true;
        const int scroll = m_editor->verticalScrollBar() ? m_editor->verticalScrollBar()->value() : 0;
        const int cursorPos = m_editor->textCursor().position();
        for (const Change &change : changes) {
            QTextCursor c(doc);
            c.setPosition(change.position);
            c.setPosition(change.position + change.length, QTextCursor::KeepAnchor);
            c.setCharFormat(change.format);
        }
        // Center display formulas again now that they have their real size.
        for (QTextBlock block = doc->begin(); block.isValid(); block = block.next()) {
            bool hasDisplay = false;
            bool onlyFormulas = true;
            for (auto it = block.begin(); !it.atEnd(); ++it) {
                const QTextFragment fragment = it.fragment();
                if (!fragment.isValid())
                    continue;
                const QTextCharFormat cf = fragment.charFormat();
                if (cf.isImageFormat() && cf.property(FormulaDisplayProperty).toBool())
                    hasDisplay = true;
                else if (!fragment.text().trimmed().isEmpty())
                    onlyFormulas = false;
            }
            if (hasDisplay && onlyFormulas) {
                QTextCursor c(doc);
                c.setPosition(block.position());
                QTextBlockFormat bf = c.blockFormat();
                bf.setAlignment(Qt::AlignHCenter);
                bf.setTopMargin(4);
                bf.setBottomMargin(4);
                c.setBlockFormat(bf);
            }
        }
        QTextCursor restore(doc);
        restore.setPosition(qBound(0, cursorPos, qMax(0, doc->characterCount() - 1)));
        m_editor->setTextCursor(restore);
        if (m_editor->verticalScrollBar())
            m_editor->verticalScrollBar()->setValue(scroll);
        m_refreshingFormula = false;
    }
    if (failedFound)
        setStatus(tr("LaTeX error: %1").arg(shortLatexError(failedText)), true);
}

QString NotesWidget::serializeDocumentToMarkdown() const
{
    if (!m_editor)
        return QString();
    QTextDocument *doc = m_editor->document();
    QString out;
    bool first = true;
    QTextList *previousList = nullptr;

    const auto addBlock = [&](const QString &text, QTextList *list) {
        if (!first) {
            const bool tight = list && previousList && list == previousList;
            out += tight ? QStringLiteral("\n") : QStringLiteral("\n\n");
        }
        out += text;
        first = false;
        previousList = list;
    };

    for (QTextFrame::iterator it = doc->rootFrame()->begin(); !it.atEnd(); ++it) {
        if (QTextTable *table = qobject_cast<QTextTable *>(it.currentFrame())) {
            const QString tableMd = tableToMarkdown(table);
            if (!tableMd.trimmed().isEmpty())
                addBlock(tableMd.trimmed(), nullptr);
            continue;
        }
        const QTextBlock block = it.currentBlock();
        if (!block.isValid())
            continue;
        if (block.text().trimmed() == QString(QChar(0x200B)))
            continue;
        const QTextBlockFormat bf = block.blockFormat();
        const QString inlineText = inlineMarkdown(block, false);
        const int level = bf.headingLevel();
        if (level > 0) {
            addBlock(QString(level, QLatin1Char('#')) + QLatin1Char(' ') + inlineText, nullptr);
        } else if (QTextList *list = block.textList()) {
            const QTextBlockFormat::MarkerType marker = bf.marker();
            if (marker == QTextBlockFormat::MarkerType::Checked
                || marker == QTextBlockFormat::MarkerType::Unchecked) {
                addBlock(QStringLiteral("- [") + (marker == QTextBlockFormat::MarkerType::Checked ? QStringLiteral("x")
                                                                                                 : QStringLiteral(" "))
                                 + QStringLiteral("] ") + inlineText, list);
            } else {
                const QTextListFormat::Style style = list->format().style();
                const bool ordered = style == QTextListFormat::ListDecimal
                        || style == QTextListFormat::ListLowerAlpha || style == QTextListFormat::ListUpperAlpha
                        || style == QTextListFormat::ListLowerRoman || style == QTextListFormat::ListUpperRoman;
                if (ordered) {
                    QString label = list->itemText(block);
                    if (!label.endsWith(QLatin1Char('.')) && !label.endsWith(QLatin1Char(')')))
                        label += QLatin1Char('.');
                    addBlock(label + QLatin1Char(' ') + inlineText, list);
                } else {
                    addBlock(QStringLiteral("- ") + inlineText, list);
                }
            }
        } else if (bf.intProperty(QTextFormat::BlockQuoteLevel) > 0) {
            addBlock(QStringLiteral("> ") + inlineText, nullptr);
        } else {
            addBlock(inlineText, nullptr);
        }
    }

    QString result = out;
    static const QRegularExpression extraBlankLines(QStringLiteral("\\n{3,}"));
    result.replace(extraBlankLines, QStringLiteral("\n\n"));
    while (result.endsWith(QLatin1Char('\n')))
        result.chop(1);
    if (!result.trimmed().isEmpty())
        result += QLatin1Char('\n');
    return result;
}

void NotesWidget::onMathRendered(const QString &key)
{
    m_renderedKeys.insert(key);
    if (m_currentPath.isEmpty() || !m_formulas.contains(key))
        return;
    m_previewTimer->start(30);
}

void NotesWidget::onMathFailed(const QString &key, const QString &error)
{
    m_failedKeys.insert(key);
    if (m_currentPath.isEmpty() || !m_formulas.contains(key))
        return;
    setStatus(tr("LaTeX error: %1").arg(shortLatexError(error)), true);
    m_previewTimer->start(30);
}

void NotesWidget::onLatexBusy(bool busy)
{
    if (busy) {
        setStatus(tr("Compiling LaTeX…"));
    } else if (m_modified) {
        setStatus(tr("Editing…"));
    } else if (!m_currentPath.isEmpty()) {
        setStatus(tr("Ready"));
    }
}

void NotesWidget::onAnchorClicked(const QUrl &url)
{
    if (url.scheme().compare(QStringLiteral("note"), Qt::CaseInsensitive) == 0) {
        const QString title = noteTitleFromUrl(url);
        if (!title.isEmpty())
            openNoteByTitle(title);
        return;
    }
    if (url.scheme() == QStringLiteral("http") || url.scheme() == QStringLiteral("https")
        || url.scheme() == QStringLiteral("mailto"))
        QDesktopServices::openUrl(url);
}

// ------------------------------------------------------------- quick switch

void NotesWidget::quickOpen()
{
    if (m_vaultPath.isEmpty())
        return;
    if (!maybeSave())
        return;
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Quick open"));
    dialog.resize(480, 400);
    dialog.setStyleSheet(QStringLiteral(
            "QDialog { background: %1; }"
            "QLineEdit { background: %2; border: 1px solid %3; border-radius: 10px; padding: 8px 10px; color: %4; }"
            "QLineEdit:focus { border: 1px solid %5; }"
            "QListWidget { background: %2; border: 1px solid %3; border-radius: 12px; padding: 4px; color: %4; outline: 0; }"
            "QListWidget::item { padding: 7px 9px; border-radius: 8px; }"
            "QListWidget::item:selected { background: %5; color: white; }")
            .arg(Theme::dark() ? QStringLiteral("#20252F") : QStringLiteral("#F4F7FB"), Theme::css(Theme::card()),
                 Theme::css(Theme::hairline()), Theme::css(Theme::ink()), Theme::css(Theme::accent())));
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(9);
    auto *edit = new QLineEdit(&dialog);
    edit->setPlaceholderText(tr("Type a note title…"));
    edit->setFont(uiFont(13));
    auto *list = new QListWidget(&dialog);
    list->setFont(uiFont(13));
    layout->addWidget(edit);
    layout->addWidget(list, 1);

    const auto fill = [&](const QString &filter) {
        list->clear();
        const QString needle = filter.trimmed().toLower();
        for (const NoteEntry &entry : m_notes) {
            if (!needle.isEmpty() && !(entry.title + QLatin1Char(' ') + entry.folder).toLower().contains(needle))
                continue;
            const QString label = entry.folder.isEmpty() ? entry.title
                                                        : entry.title + QStringLiteral("  ·  ") + entry.folder;
            auto *item = new QListWidgetItem(label, list);
            item->setData(NoteRelRole, entry.relPath);
        }
        if (list->count() > 0)
            list->setCurrentRow(0);
    };
    fill(QString());
    connect(edit, &QLineEdit::textChanged, &dialog, [&](const QString &text) { fill(text); });
    connect(edit, &QLineEdit::returnPressed, &dialog, [&] {
        if (list->count() > 0) {
            if (!list->currentItem())
                list->setCurrentRow(0);
            dialog.accept();
        }
    });
    connect(list, &QListWidget::itemActivated, &dialog, [&](QListWidgetItem *) { dialog.accept(); });
    edit->setFocus();
    if (dialog.exec() == QDialog::Accepted && list->currentItem()) {
        const QString rel = list->currentItem()->data(NoteRelRole).toString();
        if (!rel.isEmpty())
            openRelativePath(rel);
    }
}

// -------------------------------------------------------------- formatting

void NotesWidget::activateEditor()
{
    if (!m_editor)
        return;
    m_editor->setFocus();
}

void NotesWidget::toggleBold()
{
    if (!m_editor || m_currentPath.isEmpty())
        return;
    activateEditor();
    QTextCursor cursor = m_editor->textCursor();
    const QTextCharFormat current = cursor.hasSelection() ? cursor.charFormat() : m_editor->currentCharFormat();
    const bool bold = current.fontWeight() >= QFont::Bold;
    QTextCharFormat fmt;
    fmt.setFontWeight(bold ? QFont::Normal : QFont::Bold);
    if (cursor.hasSelection())
        cursor.mergeCharFormat(fmt);
    m_editor->mergeCurrentCharFormat(fmt);
    if (m_boldButton) {
        const QSignalBlocker blocker(m_boldButton);
        m_boldButton->setChecked(!bold);
    }
}

void NotesWidget::toggleItalic()
{
    if (!m_editor || m_currentPath.isEmpty())
        return;
    activateEditor();
    QTextCursor cursor = m_editor->textCursor();
    const QTextCharFormat current = cursor.hasSelection() ? cursor.charFormat() : m_editor->currentCharFormat();
    const bool italic = current.fontItalic();
    QTextCharFormat fmt;
    fmt.setFontItalic(!italic);
    if (cursor.hasSelection())
        cursor.mergeCharFormat(fmt);
    m_editor->mergeCurrentCharFormat(fmt);
    if (m_italicButton) {
        const QSignalBlocker blocker(m_italicButton);
        m_italicButton->setChecked(!italic);
    }
}

void NotesWidget::toggleStrike()
{
    if (!m_editor || m_currentPath.isEmpty())
        return;
    activateEditor();
    QTextCursor cursor = m_editor->textCursor();
    const QTextCharFormat current = cursor.hasSelection() ? cursor.charFormat() : m_editor->currentCharFormat();
    const bool strike = current.fontStrikeOut();
    QTextCharFormat fmt;
    fmt.setFontStrikeOut(!strike);
    if (cursor.hasSelection())
        cursor.mergeCharFormat(fmt);
    m_editor->mergeCurrentCharFormat(fmt);
    if (m_strikeButton) {
        const QSignalBlocker blocker(m_strikeButton);
        m_strikeButton->setChecked(!strike);
    }
}

void NotesWidget::toggleHeading(int level)
{
    if (!m_editor || m_currentPath.isEmpty())
        return;
    activateEditor();
    QTextDocument *doc = m_editor->document();
    const QTextCursor cursor = m_editor->textCursor();
    QTextBlock first = doc->findBlock(cursor.selectionStart());
    QTextBlock last = doc->findBlock(cursor.selectionEnd());
    if (!first.isValid())
        return;
    if (cursor.hasSelection() && last.isValid() && cursor.selectionEnd() == last.position()
        && last != first && last.previous().isValid())
        last = last.previous();
    if (!last.isValid())
        last = first;

    bool all = true;
    for (QTextBlock b = first; b.isValid(); b = b.next()) {
        if (b.blockFormat().headingLevel() != level) {
            all = false;
            break;
        }
        if (b == last)
            break;
    }
    const int newLevel = all ? 0 : level;
    const int firstPos = first.position();
    const int lastPos = last.position();
    QTextCursor edit(doc);
    edit.beginEditBlock();
    for (QTextBlock b = doc->findBlock(firstPos); b.isValid() && b.position() <= lastPos; b = b.next()) {
        QTextCursor sel(doc);
        sel.setPosition(b.position());
        sel.setPosition(b.position() + qMax(0, b.length() - 1), QTextCursor::KeepAnchor);
        QTextBlockFormat bf = b.blockFormat();
        bf.setHeadingLevel(newLevel);
        bf.setTopMargin(newLevel == 1 ? 10 : newLevel > 1 ? 12 : 0);
        bf.setBottomMargin(newLevel > 0 ? (newLevel <= 2 ? 6 : 4) : 0);
        sel.mergeBlockFormat(bf);
        QTextCharFormat cf;
        if (newLevel > 0) {
            cf.setProperty(QTextFormat::FontPixelSize, headingFontPx(m_baseFontPx, newLevel));
            cf.setFontWeight(newLevel <= 2 ? QFont::Bold : QFont::DemiBold);
            cf.setForeground(Theme::ink());
        } else {
            cf.setProperty(QTextFormat::FontPixelSize, m_baseFontPx);
            cf.setFontWeight(QFont::Normal);
        }
        sel.mergeCharFormat(cf);
    }
    edit.endEditBlock();
    m_editor->setTextCursor(cursor);
}

void NotesWidget::toggleList()
{
    if (!m_editor || m_currentPath.isEmpty())
        return;
    activateEditor();
    QTextDocument *doc = m_editor->document();
    const QTextCursor cursor = m_editor->textCursor();
    QTextBlock first = doc->findBlock(cursor.selectionStart());
    QTextBlock last = doc->findBlock(cursor.selectionEnd());
    if (!first.isValid())
        return;
    if (cursor.hasSelection() && last.isValid() && cursor.selectionEnd() == last.position()
        && last != first && last.previous().isValid())
        last = last.previous();
    if (!last.isValid())
        last = first;
    const int firstPos = first.position();
    const int lastPos = last.position();

    bool allBullets = true;
    for (QTextBlock b = doc->findBlock(firstPos); b.isValid() && b.position() <= lastPos; b = b.next()) {
        QTextList *list = b.textList();
        const bool bullet = list && list->format().style() == QTextListFormat::ListDisc
                && b.blockFormat().marker() == QTextBlockFormat::MarkerType::NoMarker;
        if (!bullet) {
            allBullets = false;
            break;
        }
    }
    QTextCursor edit(doc);
    edit.beginEditBlock();
    if (allBullets) {
        QVector<QTextBlock> blocks;
        for (QTextBlock b = doc->findBlock(firstPos); b.isValid() && b.position() <= lastPos; b = b.next())
            blocks.append(b);
        for (QTextBlock b : blocks) {
            if (QTextList *list = b.textList()) {
                list->remove(b);
                QTextCursor bc(b);
                QTextBlockFormat bf = bc.blockFormat();
                bf.setIndent(0);
                bf.setMarker(QTextBlockFormat::MarkerType::NoMarker);
                bc.setBlockFormat(bf);
            }
        }
    } else {
        QTextCursor sel(doc);
        sel.setPosition(firstPos);
        sel.setPosition(lastPos + qMax(0, last.length() - 1), QTextCursor::KeepAnchor);
        QTextListFormat lf;
        lf.setStyle(QTextListFormat::ListDisc);
        sel.createList(lf);
        for (QTextBlock b = doc->findBlock(firstPos); b.isValid() && b.position() <= lastPos + 1; b = b.next()) {
            QTextCursor bc(b);
            QTextBlockFormat bf = bc.blockFormat();
            if (bf.marker() != QTextBlockFormat::MarkerType::NoMarker) {
                bf.setMarker(QTextBlockFormat::MarkerType::NoMarker);
                bc.setBlockFormat(bf);
            }
        }
    }
    edit.endEditBlock();
    m_editor->setTextCursor(cursor);
}

void NotesWidget::toggleChecklist()
{
    if (!m_editor || m_currentPath.isEmpty())
        return;
    activateEditor();
    QTextDocument *doc = m_editor->document();
    const QTextCursor cursor = m_editor->textCursor();
    QTextBlock first = doc->findBlock(cursor.selectionStart());
    QTextBlock last = doc->findBlock(cursor.selectionEnd());
    if (!first.isValid())
        return;
    if (cursor.hasSelection() && last.isValid() && cursor.selectionEnd() == last.position()
        && last != first && last.previous().isValid())
        last = last.previous();
    if (!last.isValid())
        last = first;
    const int firstPos = first.position();
    const int lastPos = last.position();

    bool allTasks = true;
    bool needsList = false;
    for (QTextBlock b = doc->findBlock(firstPos); b.isValid() && b.position() <= lastPos; b = b.next()) {
        if (b.blockFormat().marker() == QTextBlockFormat::MarkerType::NoMarker)
            allTasks = false;
        if (!b.textList())
            needsList = true;
    }
    QTextCursor edit(doc);
    edit.beginEditBlock();
    if (!allTasks && needsList) {
        QTextCursor sel(doc);
        sel.setPosition(firstPos);
        sel.setPosition(lastPos + qMax(0, last.length() - 1), QTextCursor::KeepAnchor);
        QTextListFormat lf;
        lf.setStyle(QTextListFormat::ListDisc);
        sel.createList(lf);
    }
    if (allTasks) {
        // Turning a checklist back into normal text leaves the list too.
        QVector<QTextBlock> blocks;
        for (QTextBlock b = doc->findBlock(firstPos); b.isValid() && b.position() <= lastPos; b = b.next())
            blocks.append(b);
        for (QTextBlock b : blocks) {
            if (QTextList *list = b.textList())
                list->remove(b);
            QTextCursor bc(b);
            QTextBlockFormat bf = bc.blockFormat();
            bf.setMarker(QTextBlockFormat::MarkerType::NoMarker);
            bf.setIndent(0);
            bc.setBlockFormat(bf);
        }
    } else {
        for (QTextBlock b = doc->findBlock(firstPos); b.isValid() && b.position() <= lastPos + 1; b = b.next()) {
            QTextCursor bc(b);
            QTextBlockFormat bf = bc.blockFormat();
            bf.setMarker(QTextBlockFormat::MarkerType::Unchecked);
            bc.setBlockFormat(bf);
        }
    }
    edit.endEditBlock();
    m_editor->setTextCursor(cursor);
}

void NotesWidget::toggleQuote()
{
    if (!m_editor || m_currentPath.isEmpty())
        return;
    activateEditor();
    QTextDocument *doc = m_editor->document();
    const QTextCursor cursor = m_editor->textCursor();
    QTextBlock first = doc->findBlock(cursor.selectionStart());
    QTextBlock last = doc->findBlock(cursor.selectionEnd());
    if (!first.isValid())
        return;
    if (cursor.hasSelection() && last.isValid() && cursor.selectionEnd() == last.position()
        && last != first && last.previous().isValid())
        last = last.previous();
    if (!last.isValid())
        last = first;
    const int firstPos = first.position();
    const int lastPos = last.position();
    bool allQuotes = true;
    for (QTextBlock b = doc->findBlock(firstPos); b.isValid() && b.position() <= lastPos; b = b.next()) {
        if (b.blockFormat().intProperty(QTextFormat::BlockQuoteLevel) <= 0) {
            allQuotes = false;
            break;
        }
    }
    QTextCursor edit(doc);
    edit.beginEditBlock();
    for (QTextBlock b = doc->findBlock(firstPos); b.isValid() && b.position() <= lastPos; b = b.next()) {
        QTextCursor bc(b);
        QTextBlockFormat bf = bc.blockFormat();
        bf.setProperty(QTextFormat::BlockQuoteLevel, allQuotes ? 0 : 1);
        bf.setLeftMargin(allQuotes ? 0 : 18);
        bc.setBlockFormat(bf);
    }
    edit.endEditBlock();
    m_editor->setTextCursor(cursor);
}

void NotesWidget::insertLink()
{
    if (!m_editor || m_currentPath.isEmpty())
        return;
    activateEditor();
    QTextCursor cursor = m_editor->textCursor();
    const QString selected = cursor.selectedText();
    bool ok = false;
    const QString url = QInputDialog::getText(this, tr("Insert link"),
                                              tr("Link address (https://… or note:Note title)"),
                                              QLineEdit::Normal, QString(), &ok).trimmed();
    if (!ok || url.isEmpty())
        return;
    QTextCharFormat linkFormat;
    linkFormat.setAnchor(true);
    linkFormat.setAnchorHref(url);
    linkFormat.setForeground(Theme::accent());
    linkFormat.setFontUnderline(false);
    cursor.beginEditBlock();
    if (selected.isEmpty()) {
        const QString label = url.startsWith(QStringLiteral("note:"), Qt::CaseInsensitive) ? url.mid(5) : url;
        cursor.insertText(label, linkFormat);
    } else {
        cursor.mergeCharFormat(linkFormat);
    }
    cursor.endEditBlock();
    m_editor->setTextCursor(cursor);
}

void NotesWidget::insertMathDialog(bool display)
{
    if (!m_editor || m_currentPath.isEmpty())
        return;
    activateEditor();
    QTextCursor cursor = m_editor->textCursor();
    const QString selected = cursor.selectedText().trimmed();
    bool ok = false;
    const QString tex = QInputDialog::getText(this, display ? tr("Display formula") : tr("Inline formula"),
                                              tr("LaTeX formula"), QLineEdit::Normal,
                                              selected.isEmpty() ? QStringLiteral("x^2") : selected, &ok);
    if (!ok || tex.trimmed().isEmpty())
        return;
    if (cursor.hasSelection()) {
        cursor.removeSelectedText();
        m_editor->setTextCursor(cursor);
    }
    insertFormula(tex.trimmed(), display);
}

void NotesWidget::insertFormula(const QString &rawTex, bool display)
{
    if (!m_editor || m_currentPath.isEmpty())
        return;
    const QString tex = rawTex.trimmed();
    if (tex.isEmpty())
        return;
    activateEditor();
    const QString key = m_latex->keyFor(tex, display);
    m_formulas.insert(key, FormulaDef {tex, display});
    const QFileInfo png(m_latex->imagePath(key));
    const bool cached = png.exists() && png.size() > 0;
    if (!cached && !m_latex->isFailed(key) && !m_latex->isPending(key))
        m_latex->request(tex, display);
    const QTextImageFormat fmt = formulaImageFormat(key, tex, display);
    QTextCursor cursor = m_editor->textCursor();
    cursor.beginEditBlock();
    if (display) {
        if (!cursor.block().text().trimmed().isEmpty() || cursor.positionInBlock() > 0) {
            cursor.movePosition(QTextCursor::EndOfBlock);
            cursor.insertBlock();
        }
        QTextBlockFormat bf = cursor.blockFormat();
        bf.setAlignment(Qt::AlignHCenter);
        bf.setTopMargin(4);
        bf.setBottomMargin(4);
        cursor.setBlockFormat(bf);
        cursor.insertImage(fmt);
        cursor.movePosition(QTextCursor::EndOfBlock);
        cursor.insertBlock();
        QTextBlockFormat after = cursor.blockFormat();
        after.setAlignment(Qt::AlignLeft);
        after.setTopMargin(0);
        after.setBottomMargin(0);
        cursor.setBlockFormat(after);
    } else {
        cursor.insertImage(fmt);
    }
    cursor.endEditBlock();
    m_editor->setTextCursor(cursor);
    m_previewTimer->start(120);
}

void NotesWidget::insertMathSnippet(const QString &templatedTex, bool display)
{
    QString tex = templatedTex;
    const int first = tex.indexOf(QLatin1Char('@'));
    if (first >= 0) {
        const int second = tex.indexOf(QLatin1Char('@'), first + 1);
        if (second > first) {
            tex.remove(second, 1);
            tex.remove(first, 1);
        }
    }
    insertFormula(tex, display);
}

void NotesWidget::editFormulaAt(int fragmentStart, const QString &tex, bool display)
{
    if (!m_editor)
        return;
    bool ok = false;
    const QString newTex = QInputDialog::getText(this, display ? tr("Edit display formula") : tr("Edit inline formula"),
                                                  tr("LaTeX formula"), QLineEdit::Normal, tex, &ok);
    if (!ok || newTex.trimmed().isEmpty() || newTex.trimmed() == tex)
        return;
    QTextCursor cursor(m_editor->document());
    cursor.setPosition(fragmentStart);
    cursor.setPosition(fragmentStart + 1, QTextCursor::KeepAnchor);
    cursor.removeSelectedText();
    m_editor->setTextCursor(cursor);
    insertFormula(newTex.trimmed(), display);
}

void NotesWidget::removeFormulaAt(int fragmentStart)
{
    if (!m_editor)
        return;
    QTextCursor cursor(m_editor->document());
    cursor.setPosition(fragmentStart);
    cursor.setPosition(fragmentStart + 1, QTextCursor::KeepAnchor);
    cursor.removeSelectedText();
    m_editor->setTextCursor(cursor);
}

void NotesWidget::addMathAction(QMenu *menu, const QString &label, const QString &templatedTex, bool display)
{
    QAction *action = menu->addAction(label);
    connect(action, &QAction::triggered, this, [this, templatedTex, display] {
        insertMathSnippet(templatedTex, display);
    });
}

void NotesWidget::showMathMenu()
{
    if (m_currentPath.isEmpty() || !m_editor)
        return;
    QMenu menu(this);
    styleMenu(&menu);
    QAction *inlineDialog = menu.addAction(tr("Inline formula… (Ctrl+E)"));
    connect(inlineDialog, &QAction::triggered, this, [this] { insertMathDialog(false); });
    QAction *displayDialog = menu.addAction(tr("Display formula… (Ctrl+Shift+E)"));
    connect(displayDialog, &QAction::triggered, this, [this] { insertMathDialog(true); });
    menu.addSeparator();
    addMathAction(&menu, tr("Fraction"), QStringLiteral("\\frac{@a@}{b}"), false);
    addMathAction(&menu, tr("Power"), QStringLiteral("x^{@n@}"), false);
    addMathAction(&menu, tr("Subscript"), QStringLiteral("x_{@i@}"), false);
    addMathAction(&menu, tr("Square root"), QStringLiteral("\\sqrt{@x@}"), false);
    addMathAction(&menu, tr("n-th root"), QStringLiteral("\\sqrt[@n@]{x}"), false);
    addMathAction(&menu, tr("Binomial coefficient"), QStringLiteral("\\binom{@n@}{k}"), false);
    addMathAction(&menu, tr("Absolute value"), QStringLiteral("\\left|@x@\\right|"), false);
    addMathAction(&menu, tr("Derivative"), QStringLiteral("\\frac{\\mathrm{d}}{\\mathrm{d}x}\\left(@f(x)@\\right)"), false);
    addMathAction(&menu, tr("Partial derivative"), QStringLiteral("\\frac{\\partial f}{\\partial @x@}"), false);
    addMathAction(&menu, tr("Vector"), QStringLiteral("\\vec{@v@}"), false);
    menu.addSeparator();
    addMathAction(&menu, tr("Integral"), QStringLiteral("\\int_{@a@}^{b} f(x)\\,\\mathrm{d}x"), true);
    addMathAction(&menu, tr("Definite sum"), QStringLiteral("\\sum_{k=1}^{@n@} k^2"), true);
    addMathAction(&menu, tr("Product"), QStringLiteral("\\prod_{k=1}^{@n@} k"), true);
    addMathAction(&menu, tr("Limit"), QStringLiteral("\\lim_{x \\to @0@} \\frac{\\sin x}{x}"), true);
    addMathAction(&menu, tr("Quadratic formula"), QStringLiteral("x_{1,2} = \\frac{-b \\pm \\sqrt{b^2 - 4ac}}{2a}"), true);
    addMathAction(&menu, tr("2 × 2 matrix"), QStringLiteral("\\begin{pmatrix} @a@ & b \\\\ c & d \\end{pmatrix}"), true);
    addMathAction(&menu, tr("Piecewise cases"), QStringLiteral("\\begin{cases} @x + y = 1 \\\\ x - y = 0 \\end{cases}"), true);
    addMathAction(&menu, tr("Aligned equations"), QStringLiteral("\\begin{aligned} @a &= b + c \\\\ d &= e + f \\end{aligned}"), true);
    menu.addSeparator();

    QMenu *greek = menu.addMenu(tr("Greek letters"));
    styleMenu(greek);
    struct Symbol
    {
        const char *label;
        const char *tex;
    };
    static const Symbol greekSymbols[] = {
            {"α  alpha", "\\alpha"}, {"β  beta", "\\beta"}, {"γ  gamma", "\\gamma"},
            {"δ  delta", "\\delta"}, {"ε  epsilon", "\\varepsilon"}, {"θ  theta", "\\theta"},
            {"λ  lambda", "\\lambda"}, {"μ  mu", "\\mu"}, {"π  pi", "\\pi"},
            {"ρ  rho", "\\rho"}, {"σ  sigma", "\\sigma"}, {"τ  tau", "\\tau"},
            {"φ  phi", "\\varphi"}, {"ω  omega", "\\omega"}, {"Δ  Delta", "\\Delta"},
            {"Σ  Sigma", "\\Sigma"}, {"Ω  Omega", "\\Omega"},
    };
    for (const Symbol &symbol : greekSymbols)
        addMathAction(greek, QString::fromUtf8(symbol.label), QString::fromLatin1(symbol.tex), false);

    QMenu *symbols = menu.addMenu(tr("Operators and sets"));
    styleMenu(symbols);
    static const Symbol otherSymbols[] = {
            {"±  plus-minus", "\\pm"}, {"×  times", "\\times"}, {"·  dot", "\\cdot"},
            {"÷  divide", "\\div"}, {"≤  less or equal", "\\leq"}, {"≥  greater or equal", "\\geq"},
            {"≠  not equal", "\\neq"}, {"≈  approximately", "\\approx"}, {"∞  infinity", "\\infty"},
            {"→  arrow", "\\to"}, {"⇒  implies", "\\Rightarrow"}, {"⇔  equivalent", "\\Leftrightarrow"},
            {"∈  element of", "\\in"}, {"°  degree", "^{\\circ}"}, {"∠  angle", "\\angle"},
            {"⊥  perpendicular", "\\perp"}, {"∥  parallel", "\\parallel"}, {"∴  therefore", "\\therefore"},
            {"ℝ  real numbers", "\\mathbb{R}"}, {"ℕ  natural numbers", "\\mathbb{N}"},
            {"ℤ  integers", "\\mathbb{Z}"}, {"ℂ  complex numbers", "\\mathbb{C}"},
    };
    for (const Symbol &symbol : otherSymbols)
        addMathAction(symbols, QString::fromUtf8(symbol.label), QString::fromLatin1(symbol.tex), false);

    if (!m_mathButton)
        return;
    menu.exec(m_mathButton->mapToGlobal(QPoint(0, m_mathButton->height() + 4)));
}

// ------------------------------------------------------------ tables & menu

void NotesWidget::showTableSizePicker()
{
    if (m_tablePicker) {
        if (m_tablePicker->isVisible())
            m_tablePicker->close();
        return;
    }
    if (!m_tableButton)
        return;
    auto *picker = new TableSizePicker(this);
    picker->setAttribute(Qt::WA_DeleteOnClose, true);
    m_tablePicker = picker;
    picker->onPicked = [this, picker](int rows, int columns) {
        picker->close();
        insertTable(rows, columns);
    };
    connect(picker, &QObject::destroyed, this, [this, picker] {
        if (m_tablePicker == picker)
            m_tablePicker = nullptr;
    });
    // Hang the grid right under the table button, kept on the screen.
    const QPoint buttonPos = m_tableButton->mapToGlobal(QPoint(0, 0));
    QPoint pos = buttonPos + QPoint(0, m_tableButton->height() + 4);
    if (QScreen *screen = QGuiApplication::screenAt(pos)) {
        const QRect avail = screen->availableGeometry();
        if (pos.x() + picker->width() > avail.right())
            pos.setX(std::max(avail.left(), avail.right() - picker->width()));
        if (pos.y() + picker->height() > avail.bottom())
            pos.setY(std::max(avail.top(), buttonPos.y() - picker->height() - 4));
    }
    picker->move(pos);
    picker->show();
    picker->setFocus();
}

QTextTable *NotesWidget::insertTable(int rows, int columns)
{
    if (m_currentPath.isEmpty() || !m_editor)
        return nullptr;
    activateEditor();
    rows = qBound(1, rows, 40);
    columns = qBound(1, columns, 12);
    QTextCursor cursor = m_editor->textCursor();
    cursor.beginEditBlock();
    if (!cursor.block().text().trimmed().isEmpty() || cursor.positionInBlock() > 0) {
        cursor.movePosition(QTextCursor::EndOfBlock);
        cursor.insertBlock();
    }
    QTextTableFormat fmt;
    fmt.setBorder(1.0);
    fmt.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
    fmt.setBorderBrush(Theme::hairline());
    fmt.setCellPadding(8);
    fmt.setCellSpacing(0);
    fmt.setWidth(QTextLength(QTextLength::PercentageLength, 100));
    QTextTable *table = cursor.insertTable(rows, columns, fmt);
    // Keep an empty paragraph after the table so writing can continue.
    QTextCursor end(m_editor->document());
    end.movePosition(QTextCursor::End);
    if (end.currentTable() == table)
        end.insertBlock();
    for (int c = 0; c < columns; ++c) {
        QTextTableCell cell = table->cellAt(0, c);
        QTextTableCellFormat cellFormat = cell.format().toTableCellFormat();
        cellFormat.setBackground(Theme::cardAlt());
        cell.setFormat(cellFormat);
        QTextCursor cc(cell.firstCursorPosition());
        cc.setPosition(cell.lastCursorPosition().position(), QTextCursor::KeepAnchor);
        QTextCharFormat cf;
        cf.setFontWeight(QFont::DemiBold);
        cf.setForeground(Theme::ink());
        cc.mergeCharFormat(cf);
    }
    cursor.endEditBlock();
    m_editor->setTextCursor(table->cellAt(0, 0).firstCursorPosition());
    m_editor->setFocus();
    return table;
}

QTextTable *NotesWidget::currentTable() const
{
    if (!m_editor)
        return nullptr;
    return m_editor->textCursor().currentTable();
}

int NotesWidget::currentTableRow() const
{
    QTextTable *table = currentTable();
    if (!table || !m_editor)
        return -1;
    const QTextTableCell cell = table->cellAt(m_editor->textCursor().position());
    return cell.isValid() ? cell.row() : -1;
}

int NotesWidget::currentTableColumn() const
{
    QTextTable *table = currentTable();
    if (!table || !m_editor)
        return -1;
    const QTextTableCell cell = table->cellAt(m_editor->textCursor().position());
    return cell.isValid() ? cell.column() : -1;
}

void NotesWidget::buildTableMenu()
{
    m_tableMenu = new QMenu(tr("Table"), this);
    m_tableMenu->setObjectName(QStringLiteral("notesTableMenu"));
    styleMenu(m_tableMenu);
    const auto add = [this](const QString &text, const QString &name, auto &&slot) {
        QAction *action = m_tableMenu->addAction(text);
        action->setObjectName(name);
        connect(action, &QAction::triggered, this, slot);
    };
    add(tr("Insert row above"), QStringLiteral("tableInsertRowAbove"), [this] { tableInsertRow(true); });
    add(tr("Insert row below"), QStringLiteral("tableInsertRowBelow"), [this] { tableInsertRow(false); });
    add(tr("Insert column left"), QStringLiteral("tableInsertColumnLeft"), [this] { tableInsertColumn(true); });
    add(tr("Insert column right"), QStringLiteral("tableInsertColumnRight"), [this] { tableInsertColumn(false); });
    m_tableMenu->addSeparator();
    add(tr("Delete row"), QStringLiteral("tableDeleteRow"), [this] { tableDeleteRow(); });
    add(tr("Delete column"), QStringLiteral("tableDeleteColumn"), [this] { tableDeleteColumn(); });
    add(tr("Delete table"), QStringLiteral("tableDeleteTable"), [this] { tableDelete(); });
}

void NotesWidget::tableInsertRow(bool above)
{
    QTextTable *table = currentTable();
    if (!table || !m_editor)
        return;
    const int row = currentTableRow();
    if (row < 0)
        return;
    table->insertRows(above ? row : row + 1, 1);
    setStatus(tr("Row inserted"));
}

void NotesWidget::tableInsertColumn(bool left)
{
    QTextTable *table = currentTable();
    if (!table || !m_editor)
        return;
    const int column = currentTableColumn();
    if (column < 0)
        return;
    table->insertColumns(left ? column : column + 1, 1);
    setStatus(tr("Column inserted"));
}

void NotesWidget::tableDeleteRow()
{
    QTextTable *table = currentTable();
    if (!table || !m_editor)
        return;
    const int row = currentTableRow();
    if (row < 0)
        return;
    if (table->rows() <= 1) {
        tableDelete();
        return;
    }
    table->removeRows(row, 1);
    setStatus(tr("Row deleted"));
}

void NotesWidget::tableDeleteColumn()
{
    QTextTable *table = currentTable();
    if (!table || !m_editor)
        return;
    const int column = currentTableColumn();
    if (column < 0)
        return;
    if (table->columns() <= 1) {
        tableDelete();
        return;
    }
    table->removeColumns(column, 1);
    setStatus(tr("Column deleted"));
}

void NotesWidget::tableDelete()
{
    QTextTable *table = currentTable();
    if (!table)
        return;
    table->removeRows(0, table->rows());
    setStatus(tr("Table deleted"));
}

void NotesWidget::showEditorContextMenu(QContextMenuEvent *event)
{
    if (!m_editor)
        return;
    const QTextCursor hitCursor = m_editor->cursorForPosition(event->pos());
    if (!m_editor->textCursor().hasSelection())
        m_editor->setTextCursor(hitCursor);
    FormulaHit hit = formulaAtPosition(m_editor->document(), hitCursor.position());
    if (hit.start < 0)
        hit = formulaAtPosition(m_editor->document(), qMax(0, hitCursor.position() - 1));
    QMenu menu(this);
    styleMenu(&menu);
    if (hit.start >= 0) {
        QAction *edit = menu.addAction(tr("Edit formula…"));
        edit->setObjectName(QStringLiteral("formulaEditAction"));
        connect(edit, &QAction::triggered, this, [this, hit] { editFormulaAt(hit.start, hit.tex, hit.display); });
        QAction *remove = menu.addAction(tr("Remove formula"));
        remove->setObjectName(QStringLiteral("formulaRemoveAction"));
        connect(remove, &QAction::triggered, this, [this, hit] { removeFormulaAt(hit.start); });
        menu.addSeparator();
    }
    const QTextTable *table = hitCursor.currentTable();
    if (table && m_tableMenu) {
        menu.addMenu(m_tableMenu);
        menu.addSeparator();
    }
    QAction *undo = menu.addAction(tr("Undo"));
    undo->setEnabled(m_editor->document()->isUndoAvailable());
    connect(undo, &QAction::triggered, m_editor, &QTextEdit::undo);
    QAction *redo = menu.addAction(tr("Redo"));
    redo->setEnabled(m_editor->document()->isRedoAvailable());
    connect(redo, &QAction::triggered, m_editor, &QTextEdit::redo);
    menu.addSeparator();
    QAction *cut = menu.addAction(tr("Cut"));
    cut->setEnabled(hitCursor.hasSelection());
    connect(cut, &QAction::triggered, m_editor, &QTextEdit::cut);
    QAction *copy = menu.addAction(tr("Copy"));
    copy->setEnabled(hitCursor.hasSelection());
    connect(copy, &QAction::triggered, m_editor, &QTextEdit::copy);
    QAction *paste = menu.addAction(tr("Paste"));
    connect(paste, &QAction::triggered, m_editor, &QTextEdit::paste);
    menu.addSeparator();
    QAction *insert = menu.addAction(tr("Insert table"));
    insert->setObjectName(QStringLiteral("ctxInsertTable"));
    connect(insert, &QAction::triggered, this, [this] { insertTable(3, 3); });
    menu.exec(event->globalPos());
}

// ------------------------------------------------------------------ exports

bool NotesWidget::exportLatexTo(const QString &path)
{
    if (path.trimmed().isEmpty())
        return false;
    if (m_currentPath.isEmpty() || !m_editor) {
        setStatus(tr("There is no open note to export."), true);
        return false;
    }
    const QString title = cleanTitle(m_currentTitle);
    const QString latex = MarkdownExport::toLatex(title, serializeDocumentToMarkdown());
    QFileInfo info(path);
    QDir().mkpath(info.absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setStatus(tr("Could not write “%1”.").arg(path), true);
        return false;
    }
    file.write(latex.toUtf8());
    if (!file.commit()) {
        setStatus(tr("Could not write “%1”.").arg(path), true);
        return false;
    }
    setStatus(tr("LaTeX source saved to %1").arg(QDir::toNativeSeparators(info.absoluteFilePath())));
    return true;
}

bool NotesWidget::exportPdfTo(const QString &path)
{
    if (path.trimmed().isEmpty())
        return false;
    if (m_currentPath.isEmpty() || !m_editor) {
        setStatus(tr("There is no open note to export."), true);
        return false;
    }
    const QString title = cleanTitle(m_currentTitle);
    const QString latex = MarkdownExport::toLatex(title, serializeDocumentToMarkdown());
    setStatus(tr("Exporting “%1” to PDF…").arg(title));
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QString error;
    const bool ok = MarkdownExport::compileToPdf(latex, path, &error);
    QApplication::restoreOverrideCursor();
    if (!ok) {
        setStatus(tr("PDF export failed: %1").arg(error), true);
        return false;
    }
    setStatus(tr("PDF saved to %1").arg(QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath())));
    return true;
}

void NotesWidget::exportPdf()
{
    if (m_currentPath.isEmpty()) {
        setStatus(tr("Open a note first."), true);
        return;
    }
    if (!maybeSave())
        return;
    const QString base = QDir(m_vaultPath).absoluteFilePath(cleanTitle(m_currentTitle));
    QString path = QFileDialog::getSaveFileName(this, tr("Export note as PDF"), base + QStringLiteral(".pdf"),
                                                tr("PDF documents (*.pdf)"));
    if (path.isEmpty())
        return;
    if (!path.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive))
        path += QStringLiteral(".pdf");
    exportPdfTo(path);
}

void NotesWidget::exportLatex()
{
    if (m_currentPath.isEmpty()) {
        setStatus(tr("Open a note first."), true);
        return;
    }
    if (!maybeSave())
        return;
    const QString base = QDir(m_vaultPath).absoluteFilePath(cleanTitle(m_currentTitle));
    QString path = QFileDialog::getSaveFileName(this, tr("Export LaTeX source"), base + QStringLiteral(".tex"),
                                                tr("LaTeX files (*.tex)"));
    if (path.isEmpty())
        return;
    if (!path.endsWith(QStringLiteral(".tex"), Qt::CaseInsensitive))
        path += QStringLiteral(".tex");
    exportLatexTo(path);
}

// ------------------------------------------------------------------ layout

bool NotesWidget::isNarrow() const
{
    const int treeWidth = (m_treeVisible && m_treePanel) ? m_treePanel->width() : 0;
    return (width() - treeWidth) < 680;
}

void NotesWidget::updateResponsive()
{
    if (!m_editorPage)
        return;
    m_narrow = isNarrow();
    if (m_toolbarCard && m_toolbarCard->layout())
        m_toolbarCard->layout()->invalidate();
}

void NotesWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    updateResponsive();
}

bool NotesWidget::eventFilter(QObject *watched, QEvent *event)
{
    return QWidget::eventFilter(watched, event);
}
