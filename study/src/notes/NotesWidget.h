#pragma once

#include <QHash>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QTextEdit>
#include <QTextFormat>
#include <QTreeWidget>
#include <QWidget>

#include <functional>

class QComboBox;
class QContextMenuEvent;
class QKeyEvent;
class QFrame;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QMenu;
class QMouseEvent;
class QPushButton;
class QStackedWidget;
class QTextDocument;
class QTextTable;
class QTimer;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;
class QUrl;
class QVBoxLayout;
class LatexRenderer;

// A tree that draws its own small folder chevrons, so a selected row is one
// clean blue capsule and no native branch block shows next to it.
class NotesTreeWidget : public QTreeWidget
{
    Q_OBJECT
public:
    explicit NotesTreeWidget(QWidget *parent = nullptr);
protected:
    void paintEvent(QPaintEvent *event) override;
};

// The single rich-text editing surface of a note. It is a normal QTextEdit
// with two hooks: a context menu for formulas and tables, and Ctrl+Click on
// links.
class NoteTextEdit : public QTextEdit
{
public:
    explicit NoteTextEdit(QWidget *parent = nullptr);

    // Body text size in pixels, kept in step with the Notes text size option.
    int baseFontPx = 14;
    std::function<void(QContextMenuEvent *)> contextMenuHandler;
    std::function<void(const QUrl &)> linkActivated;

protected:
    void contextMenuEvent(QContextMenuEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
};

class NotesWidget : public QWidget
{
    Q_OBJECT
public:
    // Properties stored on every rendered formula image, so a formula can be
    // written back to Markdown as $...$ / $$...$$ at any time.
    static constexpr int FormulaTexProperty = QTextFormat::UserProperty + 21;
    static constexpr int FormulaDisplayProperty = QTextFormat::UserProperty + 22;
    static constexpr int FormulaKeyProperty = QTextFormat::UserProperty + 23;

    explicit NotesWidget(QWidget *parent = nullptr);
    ~NotesWidget() override;

    void setVaultPath(const QString &path);
    QString vaultPath() const;
    QString currentNoteTitle() const;
    bool maybeSave();
    void setTreeVisible(bool visible);
    bool isTreeVisible() const;
    // Body text size in pixels; headings scale with it.
    int baseFontSize() const { return m_baseFontPx; }
    void setBaseFontSize(int pixelSize);
    // Row with the note title. The shell adds its toggles here.
    QHBoxLayout *editorHeaderLayout() const { return m_editorHeaderLayout; }

    // The Markdown of the note as it is in the editor right now.
    QString currentMarkdown() const;
    // Opens a wiki link (note:Title) or an external link.
    bool activateLink(const QUrl &url);
    // Inserts a rendered (or compiling) formula at the cursor.
    void insertFormula(const QString &tex, bool display);
    // Inserts an editable Word-like table at the cursor and returns it.
    QTextTable *insertTable(int rows, int columns);

    // Useful for the host app and for automated tests.
    bool exportPdfTo(const QString &path);
    bool exportLatexTo(const QString &path);

public slots:
    void newNote();
    void openNoteByTitle(const QString &title);
    void focusSearch();

signals:
    void titleChanged(const QString &title);
    void statusMessage(const QString &message);
    void baseFontSizeChanged(int pixelSize);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private slots:
    void onEditorChanged();
    void onPreviewTimer();
    void onSearchChanged(const QString &text);
    void onTreeSelectionChanged();
    void onRecentActivated();
    void onSearchResultActivated();
    void onTreeContextMenu(const QPoint &pos);
    void onMathRendered(const QString &key);
    void onMathFailed(const QString &key, const QString &error);
    void onAnchorClicked(const QUrl &url);
    void onLatexBusy(bool busy);
    void saveWithTimer();
    void exportPdf();
    void exportLatex();
    void quickOpen();
    void newFolder();
    void openVaultInExplorer();

private:
    struct NoteEntry
    {
        QString title;
        QString relPath;
        QString absPath;
        QString folder;
    };
    struct FormulaDef
    {
        QString tex;
        bool display = false;
    };
    void buildUi();
    void applyStyle();
    QString defaultVaultPath() const;
    void ensureWelcomeNote();
    void rebuildIndex();
    void refreshTree();
    void refreshRecent();
    void refreshSearch();
    void seedRecentForPath();
    void rememberRecent(const QString &relPath);
    QString recentSettingsPath() const;
    QList<NoteEntry> recentEntries() const;
    QString relativePath(const QString &absPath) const;
    QString absolutePath(const QString &relPath) const;
    bool openRelativePath(const QString &relPath, bool remember = true);
    void clearCurrentNote();
    bool saveCurrentNow();
    void setModified(bool modified);
    void updateCounts();
    void setStatus(const QString &text, bool error = false);
    void updateNoteTitle();
    void renameTreeItem(QTreeWidgetItem *item);
    void deleteTreeItem(QTreeWidgetItem *item);
    void newNoteInFolder(const QString &relFolder);
    void refreshAfterFileChange(const QString &selectRel = QString());
    void activateEditor();
    void updateResponsive();
    QStringList backlinksFor(const QString &title) const;
    QStringList availableTitles() const;
    QString uniqueChildPath(const QString &folderRel, const QString &baseName, const QString &extension) const;
    QString selectedFolderRel() const;

    // Rich-text <-> Markdown. The editor shows formatted text and formulas as
    // images; the file on disk stays plain Markdown.
    void loadMarkdownIntoEditor(const QString &markdown);
    QString serializeDocumentToMarkdown() const;
    void styleDocument();
    void styleTable(QTextTable *table);
    void registerFormulaPlaceholder(const QString &key, bool failed, const QString &error = QString());
    QTextImageFormat formulaImageFormat(const QString &key, const QString &tex, bool display);
    void refreshFormulaImages();
    void showFormulaMenu(QMenu &menu, const QString &key, const QString &tex, bool display);

    // Formatting helpers (Word-like toolbar).
    void toggleBold();
    void toggleItalic();
    void toggleStrike();
    void toggleHeading(int level);
    void toggleList();
    void toggleChecklist();
    void toggleQuote();
    void insertLink();
    void insertMathDialog(bool display);
    void insertMathSnippet(const QString &templatedTex, bool display);
    void editFormulaAt(int fragmentStart, const QString &tex, bool display);
    void removeFormulaAt(int fragmentStart);
    void showMathMenu();
    void addMathAction(class QMenu *menu, const QString &label, const QString &templatedTex, bool display);
    void buildTableMenu();
    void showTableSizePicker();
    void showEditorContextMenu(QContextMenuEvent *event);
    QTextTable *currentTable() const;
    int currentTableRow() const;
    int currentTableColumn() const;
    void tableInsertRow(bool above);
    void tableInsertColumn(bool left);
    void tableDeleteRow();
    void tableDeleteColumn();
    void tableDelete();
    bool isNarrow() const;

    QString m_vaultPath;
    QString m_currentPath;
    QString m_currentRel;
    QString m_currentTitle;
    bool m_loading = false;
    bool m_refreshingFormula = false;
    bool m_modified = false;
    bool m_treeVisible = true;
    bool m_narrow = false;
    int m_baseFontPx = 14;
    QList<NoteEntry> m_notes;
    QStringList m_recentRel;
    QSet<QString> m_expandedFolders;

    // Widgets owned by the layout.
    QWidget *m_treePanel = nullptr;
    QLineEdit *m_search = nullptr;
    QStackedWidget *m_sideStack = nullptr;
    QWidget *m_browsePane = nullptr;
    QWidget *m_searchPage = nullptr;
    QStackedWidget *m_workspaceStack = nullptr;
    NotesTreeWidget *m_tree = nullptr;
    QListWidget *m_recentList = nullptr;
    QListWidget *m_searchResults = nullptr;
    QLabel *m_recentLabel = nullptr;
    QFrame *m_recentSeparator = nullptr;
    QLabel *m_resultHint = nullptr;
    QWidget *m_emptyPage = nullptr;
    QWidget *m_editorPage = nullptr;
    QHBoxLayout *m_editorHeaderLayout = nullptr;
    QWidget *m_toolbarCard = nullptr;
    QLabel *m_titleLabel = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_countLabel = nullptr;
    QFrame *m_editorCard = nullptr;
    NoteTextEdit *m_editor = nullptr;
    QToolButton *m_exportPdfButton = nullptr;
    QToolButton *m_exportLatexButton = nullptr;
    QToolButton *m_mathButton = nullptr;
    QToolButton *m_tableButton = nullptr;
    QPointer<QWidget> m_tablePicker;
    QToolButton *m_boldButton = nullptr;
    QToolButton *m_italicButton = nullptr;
    QToolButton *m_strikeButton = nullptr;
    QComboBox *m_sizeCombo = nullptr;
    QToolButton *m_h1Button = nullptr;
    QToolButton *m_h2Button = nullptr;
    QToolButton *m_listButton = nullptr;
    QToolButton *m_checkButton = nullptr;
    QToolButton *m_quoteButton = nullptr;
    QToolButton *m_linkButton = nullptr;
    QMenu *m_tableMenu = nullptr;
    LatexRenderer *m_latex = nullptr;
    QTimer *m_saveTimer = nullptr;
    QTimer *m_previewTimer = nullptr;

    // Formula state of the open note (key -> TeX and display flag).
    QHash<QString, FormulaDef> m_formulas;
    QSet<QString> m_renderedKeys;
    QSet<QString> m_failedKeys;
};
