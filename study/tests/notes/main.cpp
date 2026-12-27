#include "LatexRenderer.h"
#include "MathSyntax.h"
#include "NotesWidget.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProcess>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextEdit>
#include <QTextFrame>
#include <QTextImageFormat>
#include <QTextTable>
#include <QThread>
#include <QToolButton>

#include <functional>
#include <iostream>

namespace {

bool waitFor(const std::function<bool()> &predicate, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (!predicate() && timer.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 30);
        QThread::msleep(10);
    }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 30);
    return predicate();
}

bool writeFile(const QString &path, const QString &content)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    return file.write(content.toUtf8()) == content.toUtf8().size();
}

QString readFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(file.readAll());
}

int g_failures = 0;
void check(bool condition, const QString &what)
{
    if (condition) {
        std::cout << "PASS  " << what.toStdString() << "\n";
    } else {
        std::cout << "FAIL  " << what.toStdString() << "\n";
        ++g_failures;
    }
}

QTextTable *firstTable(QTextDocument *doc)
{
    if (!doc)
        return nullptr;
    for (QTextFrame *frame : doc->rootFrame()->childFrames()) {
        if (auto *table = qobject_cast<QTextTable *>(frame))
            return table;
    }
    return nullptr;
}

int tableCount(QTextDocument *doc)
{
    int count = 0;
    if (!doc)
        return count;
    for (QTextFrame *frame : doc->rootFrame()->childFrames()) {
        if (qobject_cast<QTextTable *>(frame))
            ++count;
    }
    return count;
}

QString cellText(QTextTable *table, int row, int column)
{
    if (!table || row < 0 || column < 0 || row >= table->rows() || column >= table->columns())
        return {};
    return table->cellAt(row, column).firstCursorPosition().block().text().trimmed();
}

struct FormulaFragment
{
    bool found = false;
    QString name;
    QString tex;
    bool display = false;
};

QVector<FormulaFragment> formulaFragments(QTextDocument *doc)
{
    QVector<FormulaFragment> out;
    if (!doc)
        return out;
    for (QTextBlock block = doc->begin(); block.isValid(); block = block.next()) {
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (!fragment.isValid() || !fragment.charFormat().isImageFormat())
                continue;
            const QTextImageFormat image = fragment.charFormat().toImageFormat();
            const QVariant tex = fragment.charFormat().property(NotesWidget::FormulaTexProperty);
            if (!tex.isValid())
                continue;
            FormulaFragment f;
            f.found = true;
            f.name = image.name();
            f.tex = tex.toString();
            f.display = fragment.charFormat().property(NotesWidget::FormulaDisplayProperty).toBool();
            out.append(f);
        }
    }
    return out;
}

bool allFormulasReady(QTextDocument *doc)
{
    for (const FormulaFragment &f : formulaFragments(doc)) {
        if (f.name.startsWith(QStringLiteral("formula-pending:")) || f.name.startsWith(QStringLiteral("formula-failed:")))
            return false;
    }
    return true;
}

QTextBlock blockContaining(QTextDocument *doc, const QString &needle)
{
    for (QTextBlock block = doc->begin(); block.isValid(); block = block.next()) {
        if (block.text().contains(needle))
            return block;
    }
    return QTextBlock();
}

QString statusText(NotesWidget &widget)
{
    auto *label = widget.findChild<QLabel *>(QStringLiteral("noteStatus"));
    return label ? label->text() : QString();
}

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("cutefish-study-notes-test"));
    app.setOrganizationName(QStringLiteral("Cutefish"));

    const QString outDir = QDir(argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("out")).absolutePath();
    QDir().mkpath(outDir);
    const QString vault = outDir + QStringLiteral("/vault");
    QDir(vault).removeRecursively();
    QDir().mkpath(vault);

    const QString mathNote = QStringLiteral(R"MD(# Quadratic equations

A **quadratic equation** has the form $ax^2 + bx + c = 0$.

$$
x_{1,2} = \frac{-b \pm \sqrt{b^2 - 4ac}}{2a}
$$

## Steps

1. Compute the discriminant: $\Delta = b^2 - 4ac$.
2. If $\Delta \geq 0$, the equation has two real roots.
3. Check your answer by substitution.

- [x] Read the formula
- [ ] Try the example below

> Mathematics is not about numbers, but about understanding.

| Step | Formula |
| --- | --- |
| Discriminant | $\Delta = b^2 - 4ac$ |
| Root | $x = \frac{-b \pm \sqrt{\Delta}}{2a}$ |

See also [[Backlink]].

$$
\int_0^1 x^2\,\mathrm{d}x = \frac{1}{3}
$$
)MD");
    const QString backlinkNote = QStringLiteral("# Backlink\n\nThis note points back to [[Quadratic equations]].\n");

    check(writeFile(vault + QStringLiteral("/Quadratic equations.md"), mathNote), QStringLiteral("write test note"));
    check(writeFile(vault + QStringLiteral("/Backlink.md"), backlinkNote), QStringLiteral("write backlink note"));

    // ---------------------------------------------------------- renderer
    LatexRenderer renderer;
    int failedCount = 0;
    int renderedCount = 0;
    QString lastFailure;
    QObject::connect(&renderer, &LatexRenderer::failed, &renderer, [&](const QString &, const QString &error) {
        ++failedCount;
        lastFailure = error;
    });
    QObject::connect(&renderer, &LatexRenderer::rendered, &renderer, [&](const QString &) { ++renderedCount; });

    const QString badKey = renderer.keyFor(QStringLiteral("\\frac{"), false);
    renderer.request(QStringLiteral("\\frac{"), false);
    check(waitFor([&] { return failedCount >= 1; }, 30000), QStringLiteral("invalid LaTeX reports an error"));
    check(renderer.isFailed(badKey) && !renderer.errorFor(badKey).trimmed().isEmpty(),
          QStringLiteral("invalid LaTeX error text is stored"));
    if (!lastFailure.isEmpty())
        std::cout << "      error: " << lastFailure.toStdString() << "\n";

    renderedCount = 0;
    const QString goodKey = renderer.keyFor(QStringLiteral("\\frac{a}{b} + \\sqrt{x}"), false);
    renderer.request(QStringLiteral("\\frac{a}{b} + \\sqrt{x}"), false);
    check(waitFor([&] { return renderedCount >= 1; }, 45000), QStringLiteral("valid LaTeX renders asynchronously"));
    check(renderer.hasImage(goodKey) && QFileInfo(renderer.imagePath(goodKey)).size() > 100,
          QStringLiteral("rendered PNG is cached on disk"));

    // Pre-render every formula in the test notes, then exercise the widget.
    bool preRenderOk = true;
    for (const QString &note : {mathNote, backlinkNote}) {
        for (const MathSpan &span : findMathSpans(note)) {
            const QString key = renderer.keyFor(span.tex, span.display);
            if (!renderer.hasImage(key) && !renderer.isFailed(key))
                renderer.request(span.tex, span.display);
        }
    }
    waitFor([&] {
        bool done = true;
        for (const QString &note : {mathNote, backlinkNote}) {
            for (const MathSpan &span : findMathSpans(note)) {
                const QString key = renderer.keyFor(span.tex, span.display);
                if (!renderer.hasImage(key) && !renderer.isFailed(key))
                    done = false;
            }
        }
        return done;
    }, 60000);
    for (const QString &note : {mathNote, backlinkNote}) {
        for (const MathSpan &span : findMathSpans(note)) {
            const QString key = renderer.keyFor(span.tex, span.display);
            if (!renderer.hasImage(key)) {
                preRenderOk = false;
                std::cout << "      formula failed: " << span.tex.toStdString() << " -> "
                          << renderer.errorFor(key).toStdString() << "\n";
            }
        }
    }
    check(preRenderOk, QStringLiteral("all formulas in the sample notes render"));

    // ------------------------------------------------------------ widget
    NotesWidget widget;
    widget.resize(1240, 800);
    widget.setVaultPath(vault);
    widget.show();
    QCoreApplication::processEvents();
    check(waitFor([&] { return widget.isVisible(); }, 2000), QStringLiteral("notes widget shows offscreen"));
    check(widget.vaultPath() == QDir(vault).canonicalPath(), QStringLiteral("vault path is set"));
    check(!widget.currentNoteTitle().isEmpty(), QStringLiteral("a note opens after setting the vault"));
    widget.openNoteByTitle(QStringLiteral("Quadratic equations"));
    check(widget.currentNoteTitle() == QStringLiteral("Quadratic equations"), QStringLiteral("open note by title"));
    QCoreApplication::processEvents();

    auto *editor = widget.findChild<QTextEdit *>(QStringLiteral("noteEditor"));
    check(editor != nullptr, QStringLiteral("single rich-text editor exists"));
    check(widget.findChild<QTextEdit *>(QStringLiteral("notePreview")) == nullptr, QStringLiteral("no separate preview pane"));
    check(widget.findChild<QWidget *>(QStringLiteral("notesSplitter")) == nullptr, QStringLiteral("no split editor/preview view"));
    if (!editor)
        return 1;

    waitFor([&] { return allFormulasReady(editor->document()); }, 8000);
    const QString editorText = editor->toPlainText();
    check(editorText.contains(QStringLiteral("Quadratic equations")), QStringLiteral("editor contains heading text"));
    check(editorText.contains(QStringLiteral("Discriminant")), QStringLiteral("editor contains table cell text"));
    check(!editorText.contains(QStringLiteral("LaTeX error")), QStringLiteral("editor has no LaTeX error text"));
    check(!statusText(widget).contains(QStringLiteral("LaTeX error")), QStringLiteral("status shows no LaTeX error"));

    // Word-like formatting is present directly in the document.
    const QTextBlock heading = blockContaining(editor->document(), QStringLiteral("Quadratic equations"));
    check(heading.isValid() && heading.blockFormat().headingLevel() == 1, QStringLiteral("heading is a level-1 heading block"));
    const QTextBlock steps = blockContaining(editor->document(), QStringLiteral("Steps"));
    check(steps.isValid() && steps.blockFormat().headingLevel() == 2, QStringLiteral("subheading is a level-2 heading block"));
    bool boldFound = false;
    const QTextBlock boldBlock = blockContaining(editor->document(), QStringLiteral("quadratic equation"));
    if (boldBlock.isValid()) {
        for (auto it = boldBlock.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (fragment.isValid() && fragment.text().contains(QStringLiteral("quadratic equation"))
                && fragment.charFormat().fontWeight() >= QFont::Bold)
                boldFound = true;
        }
    }
    check(boldFound, QStringLiteral("bold text is bold in the editor"));
    const QTextBlock doneTask = blockContaining(editor->document(), QStringLiteral("Read the formula"));
    const QTextBlock openTask = blockContaining(editor->document(), QStringLiteral("Try the example below"));
    check(doneTask.isValid() && doneTask.blockFormat().marker() == QTextBlockFormat::MarkerType::Checked,
          QStringLiteral("checked task shows a checked checkbox"));
    check(openTask.isValid() && openTask.blockFormat().marker() == QTextBlockFormat::MarkerType::Unchecked,
          QStringLiteral("open task shows an unchecked checkbox"));
    const QTextBlock quoteBlock = blockContaining(editor->document(), QStringLiteral("Mathematics is not about numbers"));
    check(quoteBlock.isValid() && quoteBlock.blockFormat().intProperty(QTextFormat::BlockQuoteLevel) > 0,
          QStringLiteral("block quote keeps its quote level"));
    bool wikiLinkFound = false;
    const QTextBlock wikiBlock = blockContaining(editor->document(), QStringLiteral("See also"));
    if (wikiBlock.isValid()) {
        for (auto it = wikiBlock.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (fragment.isValid() && fragment.charFormat().isAnchor()
                && fragment.charFormat().anchorHref().startsWith(QStringLiteral("note:")))
                wikiLinkFound = true;
        }
    }
    check(wikiLinkFound, QStringLiteral("wiki link becomes a clickable note link"));

    // Markdown table loads as a real editable table.
    QTextTable *loadedTable = firstTable(editor->document());
    check(loadedTable != nullptr && loadedTable->rows() == 3 && loadedTable->columns() == 2,
          QStringLiteral("Markdown table loads as a 3 × 2 editable table"));
    std::cout << "      table cells: [0,0]=" << cellText(loadedTable, 0, 0).toStdString()
              << " [0,1]=" << cellText(loadedTable, 0, 1).toStdString()
              << " [1,0]=" << cellText(loadedTable, 1, 0).toStdString() << "\n";
    check(cellText(loadedTable, 0, 0) == QStringLiteral("Step") && cellText(loadedTable, 1, 0) == QStringLiteral("Discriminant"),
          QStringLiteral("table cells hold the note text"));

    // Inline and display formulas are rendered images inside the same page.
    const QVector<FormulaFragment> fragments = formulaFragments(editor->document());
    int cachedFormulas = 0;
    bool displayFormulaFound = false;
    for (const FormulaFragment &f : fragments) {
        if (f.name.startsWith(QStringLiteral("file:")))
            ++cachedFormulas;
        if (f.display && f.tex.contains(QStringLiteral("x_{1,2}")))
            displayFormulaFound = true;
    }
    check(fragments.size() >= 6, QStringLiteral("all formulas are images in the page"));
    check(cachedFormulas == fragments.size(), QStringLiteral("formula images use the cached PNGs"));
    check(displayFormulaFound, QStringLiteral("display formula keeps its display flag"));
    widget.grab().save(outDir + QStringLiteral("/notes_wide.png"));

    // Whole page saved as Markdown keeps every construct.
    const QString savedMarkdown = widget.currentMarkdown();
    check(savedMarkdown.contains(QStringLiteral("# Quadratic equations")), QStringLiteral("Markdown keeps headings"));
    check(savedMarkdown.contains(QStringLiteral("**quadratic equation**")), QStringLiteral("Markdown keeps bold"));
    check(savedMarkdown.contains(QStringLiteral("$ax^2 + bx + c = 0$")), QStringLiteral("Markdown keeps inline math"));
    check(savedMarkdown.contains(QStringLiteral("\\frac{-b \\pm \\sqrt{b^2 - 4ac}}{2a}")),
          QStringLiteral("Markdown keeps display math"));
    check(savedMarkdown.contains(QStringLiteral("- [x] Read the formula"))
              && savedMarkdown.contains(QStringLiteral("- [ ] Try the example below")),
          QStringLiteral("Markdown keeps task list state"));
    check(savedMarkdown.contains(QStringLiteral("> Mathematics is not about numbers")),
          QStringLiteral("Markdown keeps block quotes"));
    check(savedMarkdown.contains(QStringLiteral("| Step | Formula |"))
              && savedMarkdown.contains(QStringLiteral("| Discriminant |")),
          QStringLiteral("Markdown keeps pipe tables"));
    check(savedMarkdown.contains(QStringLiteral("[[Backlink]]")), QStringLiteral("Markdown keeps wiki links"));
    check(savedMarkdown.contains(QStringLiteral("1. Compute the discriminant")),
          QStringLiteral("Markdown keeps numbered lists"));
    check(savedMarkdown.contains(QStringLiteral("\\int_0^1 x^2")), QStringLiteral("Markdown keeps the last display formula"));

    // Wiki-link navigation.
    widget.activateLink(QUrl(QStringLiteral("note:Backlink")));
    QCoreApplication::processEvents();
    check(widget.currentNoteTitle() == QStringLiteral("Backlink"), QStringLiteral("wiki link opens the linked note"));
    widget.openNoteByTitle(QStringLiteral("Quadratic equations"));
    QCoreApplication::processEvents();
    waitFor([&] { return allFormulasReady(editor->document()); }, 3000);

    // Search finds notes by content and opens them.
    auto *search = widget.findChild<QLineEdit *>(QStringLiteral("notesSearch"));
    auto *results = widget.findChild<QListWidget *>(QStringLiteral("searchResults"));
    if (search && results) {
        search->setText(QStringLiteral("discriminant"));
        QCoreApplication::processEvents();
        check(results->count() >= 1 && results->item(0)->text().contains(QStringLiteral("Quadratic equations")),
              QStringLiteral("search finds a note by its content"));
        search->setText(QStringLiteral("no-such-phrase-xyz"));
        QCoreApplication::processEvents();
        check(results->count() == 0, QStringLiteral("search hides non-matching notes"));
        search->clear();
        QCoreApplication::processEvents();
    } else {
        check(false, QStringLiteral("search widgets exist"));
    }

    // Export the maths note to PDF and LaTeX.
    const QString pdfPath = outDir + QStringLiteral("/math-note.pdf");
    const QString texPath = outDir + QStringLiteral("/math-note.tex");
    check(widget.exportPdfTo(pdfPath), QStringLiteral("export current note to PDF"));
    check(QFileInfo(pdfPath).exists() && QFileInfo(pdfPath).size() > 1000, QStringLiteral("exported PDF exists"));
    if (QFileInfo::exists(pdfPath)) {
        const int checkRc = QProcess::execute(QStringLiteral("qpdf"), {QStringLiteral("--check"), pdfPath});
        check(checkRc == 0, QStringLiteral("qpdf accepts the exported PDF"));
        QProcess textTool;
        textTool.start(QStringLiteral("pdftotext"), {pdfPath, QStringLiteral("-")});
        textTool.waitForFinished(8000);
        const QString extracted = QString::fromUtf8(textTool.readAllStandardOutput());
        check(extracted.contains(QStringLiteral("Quadratic equations")), QStringLiteral("PDF text contains the note heading"));
        check(extracted.contains(QStringLiteral("Discriminant")), QStringLiteral("PDF text contains table content"));
    }
    check(widget.exportLatexTo(texPath), QStringLiteral("export current note to LaTeX"));
    const QString tex = readFile(texPath);
    check(tex.contains(QStringLiteral("\\documentclass")) && tex.contains(QStringLiteral("\\frac{-b \\pm \\sqrt{b^2 - 4ac}}{2a}")),
          QStringLiteral("exported LaTeX keeps math"));
    check(tex.contains(QStringLiteral("\\begin{longtable}")) && tex.contains(QStringLiteral("\\begin{itemize}")),
          QStringLiteral("exported LaTeX converts tables and lists"));

    // Editable existing table: click into a cell and type; the Markdown follows.
    {
        QTextTable *table = firstTable(editor->document());
        check(table != nullptr, QStringLiteral("table is available for in-place editing"));
        if (table && table->rows() > 1 && table->columns() > 0) {
            QTextCursor cellCursor = table->cellAt(1, 0).firstCursorPosition();
            cellCursor.movePosition(QTextCursor::EndOfBlock);
            editor->setTextCursor(cellCursor);
            editor->insertPlainText(QStringLiteral(" (edited)"));
            QCoreApplication::processEvents();
            const QString edited = widget.currentMarkdown();
            check(edited.contains(QStringLiteral("| Discriminant (edited) |")),
                  QStringLiteral("editing a table cell updates the Markdown"));
            check(editor->textCursor().currentTable() != nullptr, QStringLiteral("cursor stays inside the table"));
            editor->undo();
            QCoreApplication::processEvents();
        }
    }

    // New note: Word-like table button, table context actions, toolbar icons.
    widget.newNote();
    QCoreApplication::processEvents();
    check(widget.currentNoteTitle() == QStringLiteral("Untitled"), QStringLiteral("new note opens as Untitled"));
    const QString newPath = vault + QStringLiteral("/Untitled.md");
    check(QFileInfo::exists(newPath), QStringLiteral("new note file exists on disk"));
    auto *tableButton = widget.findChild<QToolButton *>(QStringLiteral("tableButton"));
    check(tableButton != nullptr, QStringLiteral("table button exists"));
    auto *boldButton = widget.findChild<QToolButton *>(QStringLiteral("formatBold"));
    auto *italicButton = widget.findChild<QToolButton *>(QStringLiteral("formatItalic"));
    auto *strikeButton = widget.findChild<QToolButton *>(QStringLiteral("formatStrike"));
    auto *h1Button = widget.findChild<QToolButton *>(QStringLiteral("formatHeading1"));
    auto *h2Button = widget.findChild<QToolButton *>(QStringLiteral("formatHeading2"));
    auto *listButton = widget.findChild<QToolButton *>(QStringLiteral("formatList"));
    auto *checkButton = widget.findChild<QToolButton *>(QStringLiteral("formatChecklist"));
    auto *quoteButton = widget.findChild<QToolButton *>(QStringLiteral("formatQuote"));
    auto *linkButton = widget.findChild<QToolButton *>(QStringLiteral("formatLink"));
    auto *mathButton = widget.findChild<QToolButton *>(QStringLiteral("mathButton"));
    auto *exportPdfButton = widget.findChild<QToolButton *>(QStringLiteral("exportPdfButton"));
    auto *exportLatexButton = widget.findChild<QToolButton *>(QStringLiteral("exportLatexButton"));
    const QList<QToolButton *> toolbarButtons = {tableButton, boldButton, italicButton, strikeButton, h1Button, h2Button,
                                                 listButton, checkButton, quoteButton, linkButton, mathButton,
                                                 exportPdfButton, exportLatexButton};
    bool allIcons = true;
    for (QToolButton *button : toolbarButtons) {
        if (!button || button->icon().isNull() || button->text() != QString() || button->toolButtonStyle() != Qt::ToolButtonIconOnly
            || button->toolTip().isEmpty() || button->width() != 32 || button->height() != 32)
            allIcons = false;
    }
    check(allIcons, QStringLiteral("all Notes toolbar buttons are 32 px icon-only buttons with tooltips"));
    check(boldButton && boldButton->property("role").toString() == QStringLiteral("format")
              && tableButton && tableButton->property("role").toString() == QStringLiteral("format"),
          QStringLiteral("toolbar buttons carry the format role for the blue checked style"));
    auto *sizeCombo = widget.findChild<QComboBox *>(QStringLiteral("textSizeCombo"));
    check(sizeCombo != nullptr && sizeCombo->count() >= 5 && sizeCombo->toolTip() == QStringLiteral("Text size"),
          QStringLiteral("Notes toolbar has a text size chooser"));
    check(widget.findChild<QToolButton *>(QStringLiteral("openVaultInExplorerButton")) != nullptr,
          QStringLiteral("Notes sidebar has an open-in-Explorer folder button"));

    if (tableButton) {
        QTextCursor endCursor(editor->document());
        endCursor.movePosition(QTextCursor::End);
        editor->setTextCursor(endCursor);
        tableButton->click();
        QCoreApplication::processEvents();
        QWidget *picker = widget.findChild<QWidget *>(QStringLiteral("tableSizePicker"));
        check(picker != nullptr && picker->isVisible(), QStringLiteral("table button opens the table size picker"));
        QToolButton *hoverCell = picker ? picker->findChild<QToolButton *>(QStringLiteral("tablePickerCell_0_3")) : nullptr;
        if (hoverCell) {
            QEvent enter(QEvent::Enter);
            QCoreApplication::sendEvent(hoverCell, &enter);
            QCoreApplication::processEvents();
        }
        QLabel *sizeLabel = picker ? picker->findChild<QLabel *>(QStringLiteral("tableSizePickerLabel")) : nullptr;
        check(sizeLabel != nullptr && sizeLabel->text() == QStringLiteral("4 x 1"),
              QStringLiteral("hovering the size picker shows the table size"));
        if (picker)
            picker->grab().save(outDir + QStringLiteral("/table_size_picker.png"));
        QToolButton *pickCell = picker ? picker->findChild<QToolButton *>(QStringLiteral("tablePickerCell_2_2")) : nullptr;
        check(pickCell != nullptr, QStringLiteral("size picker has a cell for 3 rows and 3 columns"));
        if (pickCell) {
            pickCell->click();
            QCoreApplication::processEvents();
        }
        QTextTable *table = firstTable(editor->document());
        check(table != nullptr && table->rows() == 3 && table->columns() == 3,
              QStringLiteral("table size picker inserts the chosen 3 × 3 table"));
        if (table) {
            editor->insertPlainText(QStringLiteral("Head A"));
            QKeyEvent tabPress(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier);
            QKeyEvent tabRelease(QEvent::KeyRelease, Qt::Key_Tab, Qt::NoModifier);
            QCoreApplication::sendEvent(editor, &tabPress);
            QCoreApplication::sendEvent(editor, &tabRelease);
            QCoreApplication::processEvents();
            const bool inNextCell = editor->textCursor().currentTable() == table
                    && editor->textCursor().position() > table->cellAt(0, 0).firstPosition();
            editor->insertPlainText(QStringLiteral("Head B"));
            QCoreApplication::processEvents();
            std::cout << "      new table cells: [0,0]=" << cellText(table, 0, 0).toStdString()
                      << " [0,1]=" << cellText(table, 0, 1).toStdString() << " inNextCell=" << inNextCell << "\n";
            check(inNextCell, QStringLiteral("Tab moves to the next table cell"));
            check(cellText(table, 0, 0) == QStringLiteral("Head A") && cellText(table, 0, 1) == QStringLiteral("Head B"),
                  QStringLiteral("typing fills table cells in place"));
            const QString typedTableMarkdown = widget.currentMarkdown();
            check(typedTableMarkdown.contains(QStringLiteral("| Head A | Head B |")),
                  QStringLiteral("editable table is saved as a Markdown pipe table"));
            auto *insertRow = widget.findChild<QAction *>(QStringLiteral("tableInsertRowBelow"));
            auto *insertCol = widget.findChild<QAction *>(QStringLiteral("tableInsertColumnRight"));
            auto *deleteRow = widget.findChild<QAction *>(QStringLiteral("tableDeleteRow"));
            auto *deleteCol = widget.findChild<QAction *>(QStringLiteral("tableDeleteColumn"));
            auto *deleteTable = widget.findChild<QAction *>(QStringLiteral("tableDeleteTable"));
            check(insertRow && insertCol && deleteRow && deleteCol && deleteTable,
                  QStringLiteral("table context actions exist"));
            editor->setTextCursor(table->cellAt(0, 0).firstCursorPosition());
            if (insertRow) {
                insertRow->trigger();
                QCoreApplication::processEvents();
                check(firstTable(editor->document()) && firstTable(editor->document())->rows() == 4,
                      QStringLiteral("insert row below adds a row"));
            }
            if (insertCol) {
                editor->setTextCursor(firstTable(editor->document())->cellAt(0, 0).firstCursorPosition());
                insertCol->trigger();
                QCoreApplication::processEvents();
                check(firstTable(editor->document()) && firstTable(editor->document())->columns() == 4,
                      QStringLiteral("insert column right adds a column"));
            }
            if (deleteRow) {
                editor->setTextCursor(firstTable(editor->document())->cellAt(0, 0).firstCursorPosition());
                deleteRow->trigger();
                QCoreApplication::processEvents();
                check(firstTable(editor->document()) && firstTable(editor->document())->rows() == 3,
                      QStringLiteral("delete row removes a row"));
            }
            if (deleteCol) {
                if (QTextTable *t = firstTable(editor->document()))
                    editor->setTextCursor(t->cellAt(0, 0).firstCursorPosition());
                deleteCol->trigger();
                QCoreApplication::processEvents();
                check(firstTable(editor->document()) && firstTable(editor->document())->columns() == 3,
                      QStringLiteral("delete column removes a column"));
            }
            if (deleteTable) {
                if (QTextTable *t = firstTable(editor->document()))
                    editor->setTextCursor(t->cellAt(0, 0).firstCursorPosition());
                deleteTable->trigger();
                QCoreApplication::processEvents();
                check(tableCount(editor->document()) == 0, QStringLiteral("delete table removes the table"));
            }
        }
    }

    // Formatting buttons change the document like a word processor.
    {
        const auto insertParagraph = [&](const QString &text) {
            QTextCursor c = editor->textCursor();
            c.movePosition(QTextCursor::End);
            editor->setTextCursor(c);
            QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            QCoreApplication::sendEvent(editor, &enter);
            // Enter on an empty list item leaves the list, like in Word.
            const QTextBlock nb = editor->textCursor().block();
            if (nb.textList() && nb.text().isEmpty())
                QCoreApplication::sendEvent(editor, &enter);
            editor->insertPlainText(text);
            QCoreApplication::processEvents();
        };

        // Format test line (without the final dot) is bold and italic.
        {
            insertParagraph(QStringLiteral("Format test line."));
            QTextCursor sel = editor->textCursor();
            sel.movePosition(QTextCursor::StartOfBlock);
            sel.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
            sel.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor); // drop the dot
            editor->setTextCursor(sel);
            if (boldButton)
                boldButton->click();
            QCoreApplication::processEvents();
            if (italicButton)
                italicButton->click();
            QCoreApplication::processEvents();
            const QString formatted = widget.currentMarkdown();
            check(formatted.contains(QStringLiteral("**Format test line**")) || formatted.contains(QStringLiteral("***Format test line***")),
                  QStringLiteral("bold button formats the selected text"));
            check(formatted.contains(QStringLiteral("*Format test line*")) || formatted.contains(QStringLiteral("***Format test line***")),
                  QStringLiteral("italic button formats the selected text"));
        }

        // Heading toggle.
        insertParagraph(QStringLiteral("Heading line"));
        if (h2Button)
            h2Button->click();
        QCoreApplication::processEvents();
        check(widget.currentMarkdown().contains(QStringLiteral("## Heading line")),
              QStringLiteral("H2 button makes a level-2 heading"));
        if (h1Button)
            h1Button->click();
        QCoreApplication::processEvents();
        check(widget.currentMarkdown().contains(QStringLiteral("# Heading line")),
              QStringLiteral("H1 button makes a level-1 heading"));

        // Checklist toggle: a task item stays a task; a temporary one toggles off.
        insertParagraph(QStringLiteral("Task item"));
        if (checkButton)
            checkButton->click();
        QCoreApplication::processEvents();
        check(widget.currentMarkdown().contains(QStringLiteral("- [ ] Task item")),
              QStringLiteral("checklist button makes a task item"));
        insertParagraph(QStringLiteral("Temp task"));
        if (checkButton)
            checkButton->click();
        QCoreApplication::processEvents();
        const QString tempTaskOn = widget.currentMarkdown();
        if (checkButton)
            checkButton->click();
        QCoreApplication::processEvents();
        const QString tempTaskOff = widget.currentMarkdown();
        check(tempTaskOn.contains(QStringLiteral("- [ ] Temp task")),
              QStringLiteral("checklist button makes a second task item"));
        check(!tempTaskOff.contains(QStringLiteral("- [ ] Temp task")) && tempTaskOff.contains(QStringLiteral("Temp task")),
              QStringLiteral("checklist button toggles the task item off"));

        // Bullet list toggle.
        insertParagraph(QStringLiteral("Bullet item"));
        if (listButton)
            listButton->click();
        QCoreApplication::processEvents();
        check(widget.currentMarkdown().contains(QStringLiteral("- Bullet item")),
              QStringLiteral("list button makes a bullet item"));
        insertParagraph(QStringLiteral("Temp bullet"));
        if (listButton)
            listButton->click();
        QCoreApplication::processEvents();
        const QString tempBulletOn = widget.currentMarkdown();
        if (listButton)
            listButton->click();
        QCoreApplication::processEvents();
        const QString tempBulletOff = widget.currentMarkdown();
        check(tempBulletOn.contains(QStringLiteral("- Temp bullet")),
              QStringLiteral("list button makes a second bullet item"));
        check(!tempBulletOff.contains(QStringLiteral("- Temp bullet")) && tempBulletOff.contains(QStringLiteral("Temp bullet")),
              QStringLiteral("list button toggles the bullet off"));

        // Block quote toggle.
        insertParagraph(QStringLiteral("Quoted line"));
        if (quoteButton)
            quoteButton->click();
        QCoreApplication::processEvents();
        check(widget.currentMarkdown().contains(QStringLiteral("> Quoted line")),
              QStringLiteral("quote button makes a block quote"));

        // Strikethrough formats the selected text and round-trips as ~~...~~.
        {
            insertParagraph(QStringLiteral("Crossed out"));
            QTextCursor sel = editor->textCursor();
            sel.movePosition(QTextCursor::StartOfBlock);
            sel.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
            editor->setTextCursor(sel);
            if (strikeButton)
                strikeButton->click();
            QCoreApplication::processEvents();
            check(strikeButton && strikeButton->isChecked() && widget.currentMarkdown().contains(QStringLiteral("~~Crossed out~~")),
                  QStringLiteral("strike button formats the selected text"));
        }

        // Text size option changes the editor text size and persists as a size.
        {
            if (sizeCombo) {
                const int idx = sizeCombo->findData(18);
                if (idx >= 0) {
                    sizeCombo->setCurrentIndex(idx);
                    QCoreApplication::processEvents();
                }
            }
            check(widget.baseFontSize() == 18 && editor->font().pixelSize() == 18,
                  QStringLiteral("text size chooser changes the editor text size"));
            bool bodyAt18 = false;
            const QTextBlock body = blockContaining(editor->document(), QStringLiteral("Quoted line"));
            if (body.isValid()) {
                for (auto it = body.begin(); !it.atEnd(); ++it) {
                    if (it.fragment().isValid())
                        bodyAt18 = it.fragment().charFormat().intProperty(QTextFormat::FontPixelSize) == 18;
                }
            }
            check(bodyAt18, QStringLiteral("text size chooser restyles existing body text"));
            if (sizeCombo) {
                const int idx = sizeCombo->findData(14);
                if (idx >= 0) {
                    sizeCombo->setCurrentIndex(idx);
                    QCoreApplication::processEvents();
                }
            }
            check(widget.baseFontSize() == 14, QStringLiteral("text size chooser returns to 14"));
        }

        // Bold toggled off must not become the default for the next line.
        {
            QTextCursor c = editor->textCursor();
            c.movePosition(QTextCursor::End);
            editor->setTextCursor(c);
            insertParagraph(QStringLiteral("Bold part"));
            if (boldButton)
                boldButton->click();             // bold on
            editor->insertPlainText(QStringLiteral(" stays bold"));
            QCoreApplication::processEvents();
            if (boldButton)
                boldButton->click();             // bold off again
            QCoreApplication::processEvents();
            QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            QCoreApplication::sendEvent(editor, &enter);
            editor->insertPlainText(QStringLiteral("Plain after bold"));
            QCoreApplication::processEvents();
            const QTextBlock plain = blockContaining(editor->document(), QStringLiteral("Plain after bold"));
            bool plainNormal = plain.isValid();
            for (auto it = plain.begin(); it != plain.end(); ++it) {
                if (it.fragment().isValid() && it.fragment().charFormat().fontWeight() >= QFont::Bold)
                    plainNormal = false;
            }
            check(plainNormal && !widget.currentMarkdown().contains(QStringLiteral("**Plain after bold**")),
                  QStringLiteral("toggling bold off keeps the next line normal"));
        }

        // Markdown heading input rule: "# " then typing, Return starts normal text.
        {
            QTextCursor c = editor->textCursor();
            c.movePosition(QTextCursor::End);
            editor->setTextCursor(c);
            QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            QCoreApplication::sendEvent(editor, &enter);
            editor->insertPlainText(QStringLiteral("#"));
            QKeyEvent space(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "));
            QCoreApplication::sendEvent(editor, &space);
            QCoreApplication::processEvents();
            QTextBlock block = editor->textCursor().block();
            const bool headingStarted = block.blockFormat().headingLevel() == 1 && block.text().isEmpty();
            editor->insertPlainText(QStringLiteral("Markdown title"));
            QCoreApplication::processEvents();
            block = blockContaining(editor->document(), QStringLiteral("Markdown title"));
            check(headingStarted && block.isValid() && block.blockFormat().headingLevel() == 1
                      && block.text() == QStringLiteral("Markdown title")
                      && widget.currentMarkdown().contains(QStringLiteral("# Markdown title")),
                  QStringLiteral("# + Space turns the line into a level-1 heading without hashes"));
            QCoreApplication::sendEvent(editor, &enter);
            QCoreApplication::processEvents();
            check(editor->textCursor().block().blockFormat().headingLevel() == 0,
                  QStringLiteral("Return after a Markdown heading ends the heading"));
            editor->insertPlainText(QStringLiteral("Normal after heading"));
            QCoreApplication::processEvents();
            const QTextBlock after = blockContaining(editor->document(), QStringLiteral("Normal after heading"));
            bool afterNormal = after.isValid();
            for (auto it = after.begin(); it != after.end(); ++it) {
                if (it.fragment().isValid() && it.fragment().charFormat().fontWeight() >= QFont::Bold)
                    afterNormal = false;
            }
            check(afterNormal && !widget.currentMarkdown().contains(QStringLiteral("**Normal after heading**")),
                  QStringLiteral("text after a Markdown heading is normal body text"));

            // "## " gives a level-2 heading.
            QCoreApplication::sendEvent(editor, &enter);
            QCoreApplication::processEvents();
            editor->insertPlainText(QStringLiteral("##"));
            QCoreApplication::sendEvent(editor, &space);
            QCoreApplication::processEvents();
            check(editor->textCursor().block().blockFormat().headingLevel() == 2
                      && editor->textCursor().block().text().isEmpty(),
                  QStringLiteral("## + Space turns the line into a level-2 heading"));
            editor->insertPlainText(QStringLiteral("Sub title"));
            QCoreApplication::processEvents();
            check(widget.currentMarkdown().contains(QStringLiteral("## Sub title")),
                  QStringLiteral("second Markdown heading saves as level 2"));
            // Do not leave heading state active for the next checks.
            QCoreApplication::sendEvent(editor, &enter);
            QCoreApplication::processEvents();
        }
    }

    // Insert a formula from the Math palette path; it is shown and saved as LaTeX.
    {
        QTextCursor fc = editor->textCursor();
        fc.movePosition(QTextCursor::End);
        editor->setTextCursor(fc);
        QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QCoreApplication::sendEvent(editor, &enter);
        widget.insertFormula(QStringLiteral("x^2 + y^2"), false);
        QCoreApplication::processEvents();
        check(waitFor([&] {
            for (const FormulaFragment &f : formulaFragments(editor->document())) {
                if (f.tex == QStringLiteral("x^2 + y^2") && f.name.startsWith(QStringLiteral("file:")))
                    return true;
            }
            return false;
        }, 30000), QStringLiteral("inserted formula renders and replaces its placeholder"));
        check(widget.currentMarkdown().contains(QStringLiteral("$x^2 + y^2$")),
              QStringLiteral("inserted formula is saved back as inline LaTeX"));
    }

    // Autosave writes the formatted note to disk.
    const bool autosaved = waitFor([&] { return readFile(newPath).contains(QStringLiteral("**Format test line**")); }, 3000);
    check(autosaved, QStringLiteral("autosave writes the formatted note to disk"));
    check(widget.maybeSave(), QStringLiteral("maybeSave succeeds"));
    const QString diskNote = readFile(newPath);
    check(diskNote.contains(QStringLiteral("# Heading line")) && diskNote.contains(QStringLiteral("- [ ] Task item"))
              && diskNote.contains(QStringLiteral("> Quoted line")) && diskNote.contains(QStringLiteral("$x^2 + y^2$")),
          QStringLiteral("saved Markdown keeps every toolbar format"));

    // Reloading the saved note restores the same rich text.
    widget.openNoteByTitle(QStringLiteral("Backlink"));
    QCoreApplication::processEvents();
    widget.openNoteByTitle(QStringLiteral("Untitled"));
    QCoreApplication::processEvents();
    waitFor([&] { return allFormulasReady(editor->document()); }, 5000);
    check(editor->toPlainText().contains(QStringLiteral("Heading line"))
              && editor->toPlainText().contains(QStringLiteral("Quoted line")),
          QStringLiteral("reopened note shows the saved text"));
    check(blockContaining(editor->document(), QStringLiteral("Heading line")).blockFormat().headingLevel() == 1,
          QStringLiteral("reopened note restores the heading level"));
    const QVector<FormulaFragment> reloaded = formulaFragments(editor->document());
    bool reloadedFormula = false;
    for (const FormulaFragment &f : reloaded) {
        if (f.tex == QStringLiteral("x^2 + y^2"))
            reloadedFormula = true;
    }
    check(reloadedFormula, QStringLiteral("reopened note restores rendered formulas"));

    // Narrow layout screenshot and no mode toggles.
    widget.resize(560, 760);
    QCoreApplication::processEvents();
    waitFor([&] { return false; }, 150);
    check(widget.findChild<QToolButton *>(QStringLiteral("previewModeButton")) == nullptr
              && widget.findChild<QToolButton *>(QStringLiteral("sourceModeButton")) == nullptr,
          QStringLiteral("no source/preview mode toggles exist"));
    widget.grab().save(outDir + QStringLiteral("/notes_narrow.png"));
    widget.resize(1240, 800);
    QCoreApplication::processEvents();

    // Empty vault seeds the welcome note and exports cleanly.
    NotesWidget welcomeWidget;
    welcomeWidget.resize(1100, 760);
    const QString emptyVault = outDir + QStringLiteral("/empty-vault");
    QDir(emptyVault).removeRecursively();
    welcomeWidget.setVaultPath(emptyVault);
    welcomeWidget.show();
    QCoreApplication::processEvents();
    check(welcomeWidget.currentNoteTitle() == QStringLiteral("Welcome to Study"),
          QStringLiteral("empty vault seeds and opens the welcome note"));
    check(QFileInfo::exists(emptyVault + QStringLiteral("/Welcome to Study.md")),
          QStringLiteral("welcome note exists as a Markdown file"));
    auto *welcomeEditor = welcomeWidget.findChild<QTextEdit *>(QStringLiteral("noteEditor"));
    waitFor([&] { return welcomeEditor && allFormulasReady(welcomeEditor->document()); }, 60000);
    waitFor([&] { return false; }, 150);
    welcomeWidget.grab().save(outDir + QStringLiteral("/notes_welcome.png"));
    const QString welcomePdf = outDir + QStringLiteral("/welcome.pdf");
    check(welcomeWidget.exportPdfTo(welcomePdf), QStringLiteral("welcome note exports to PDF"));
    check(QFileInfo(welcomePdf).exists() && QFileInfo(welcomePdf).size() > 1000, QStringLiteral("welcome PDF exists"));

    // Invalid formula in a note must not crash the UI.
    const QString brokenPath = outDir + QStringLiteral("/broken-vault");
    QDir(brokenPath).removeRecursively();
    writeFile(brokenPath + QStringLiteral("/Broken.md"), QStringLiteral("# Broken formula\n\nThis is not valid: $\\frac{$\n"));
    NotesWidget brokenWidget;
    brokenWidget.resize(900, 600);
    brokenWidget.setVaultPath(brokenPath);
    brokenWidget.show();
    QCoreApplication::processEvents();
    auto *brokenEditor = brokenWidget.findChild<QTextEdit *>(QStringLiteral("noteEditor"));
    check(waitFor([&] {
        if (statusText(brokenWidget).contains(QStringLiteral("LaTeX error")))
            return true;
        if (!brokenEditor)
            return false;
        for (const FormulaFragment &f : formulaFragments(brokenEditor->document())) {
            if (f.name.startsWith(QStringLiteral("formula-failed:")))
                return true;
        }
        return false;
    }, 30000), QStringLiteral("invalid formula shows an error marker in the editor"));
    brokenWidget.grab().save(outDir + QStringLiteral("/notes_invalid_latex.png"));
    const QString brokenPdf = outDir + QStringLiteral("/broken.pdf");
    check(!brokenWidget.exportPdfTo(brokenPdf) && !QFileInfo::exists(brokenPdf),
          QStringLiteral("exporting invalid LaTeX fails cleanly without a PDF"));

    std::cout << (g_failures == 0 ? "ALL TESTS PASSED" : "TESTS FAILED") << " (" << g_failures << " failure(s))\n";
    return g_failures == 0 ? 0 : 1;
}
