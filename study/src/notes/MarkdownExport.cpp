#include "MarkdownExport.h"

#include "MathSyntax.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QProcess>
#include <QRegularExpression>
#include <QThread>
#include <QStandardPaths>
#include <QStringList>
#include <QTemporaryDir>
#include <QVector>

#include <functional>

namespace {

QString escapeLatex(const QString &text)
{
    QString out;
    out.reserve(text.size() + 16);
    for (const QChar c : text) {
        switch (c.unicode()) {
        case '\\': out += QStringLiteral("\\textbackslash{}"); break;
        case '{': out += QStringLiteral("\\{"); break;
        case '}': out += QStringLiteral("\\}"); break;
        case '$': out += QStringLiteral("\\$"); break;
        case '&': out += QStringLiteral("\\&"); break;
        case '#': out += QStringLiteral("\\#"); break;
        case '%': out += QStringLiteral("\\%"); break;
        case '_': out += QStringLiteral("\\_"); break;
        case '^': out += QStringLiteral("\\textasciicircum{}"); break;
        case '~': out += QStringLiteral("\\textasciitilde{}"); break;
        default: out += c; break;
        }
    }
    return out;
}

QString tokenFor(int index)
{
    return QString(QChar(0x01)) + QString::number(index) + QString(QChar(0x02));
}

QString restoreTokens(QString text, const QVector<QString> &stash)
{
    static const QRegularExpression token(QString::fromLatin1("\x01([0-9]+)\x02"));
    for (int guard = 0; guard <= stash.size() + 2; ++guard) {
        QString rebuilt;
        int last = 0;
        bool changed = false;
        auto it = token.globalMatch(text);
        while (it.hasNext()) {
            const auto match = it.next();
            rebuilt += text.mid(last, match.capturedStart() - last);
            bool ok = false;
            const int index = match.captured(1).toInt(&ok);
            if (ok && index >= 0 && index < stash.size())
                rebuilt += stash.at(index);
            else
                rebuilt += match.captured(0);
            last = match.capturedEnd();
            changed = true;
        }
        if (!changed)
            break;
        rebuilt += text.mid(last);
        text = rebuilt;
    }
    return text;
}

QString replaceWithStash(const QString &input, const QRegularExpression &regex,
                         const std::function<QString(const QRegularExpressionMatch &)> &make,
                         QVector<QString> &stash)
{
    QString out;
    int last = 0;
    auto it = regex.globalMatch(input);
    while (it.hasNext()) {
        const auto match = it.next();
        out += input.mid(last, match.capturedStart() - last);
        const QString value = make(match);
        if (value.isEmpty()) {
            // Keep an empty replacement empty.
        } else {
            stash.append(value);
            out += tokenFor(int(stash.size()) - 1);
        }
        last = match.capturedEnd();
    }
    out += input.mid(last);
    return out;
}

QString inlineLatex(const QString &source)
{
    if (source.isEmpty())
        return {};

    QVector<QString> stash;
    std::function<QString(const QString &)> convertPlain = [&](const QString &raw) -> QString {
        if (raw.isEmpty())
            return {};
        QString work = raw;

        // Inline code: keep it verbatim in a typewriter face.
        static const QRegularExpression code(QStringLiteral("`([^`\\n]+)`"));
        work = replaceWithStash(work, code, [](const QRegularExpressionMatch &m) {
            QString body = escapeLatex(m.captured(1));
            body.replace(QLatin1Char(' '), QStringLiteral("\\ "));
            return QStringLiteral("\\texttt{") + body + QLatin1Char('}');
        }, stash);

        // Images: the exporter has no vault-relative image resolver, so keep
        // the alt text visible instead of silently dropping content.
        static const QRegularExpression image(QStringLiteral("!\\[([^\\]]*)\\]\\(([^)]+)\\)"));
        work = replaceWithStash(work, image, [](const QRegularExpressionMatch &m) {
            const QString alt = m.captured(1).trimmed();
            return alt.isEmpty() ? QString() : QStringLiteral("\\emph{") + escapeLatex(alt) + QLatin1Char('}');
        }, stash);

        // Standard links. note: links are local vault links and become plain
        // (bold-ish) text.
        static const QRegularExpression link(QStringLiteral("\\[([^\\]\\n]+)\\]\\(([^)\\s]+)\\)"));
        work = replaceWithStash(work, link, [&](const QRegularExpressionMatch &m) {
            const QString label = inlineLatex(m.captured(1));
            const QString url = m.captured(2);
            if (url.startsWith(QStringLiteral("note:"), Qt::CaseInsensitive))
                return label;
            return QStringLiteral("\\href{\\detokenize{") + url + QStringLiteral("}}{") + label + QLatin1Char('}');
        }, stash);

        // Wiki links.
        static const QRegularExpression wiki(QStringLiteral("\\[\\[([^\\]|\\n]+)(?:\\|([^\\]\\n]+))?\\]\\]"));
        work = replaceWithStash(work, wiki, [](const QRegularExpressionMatch &m) {
            const QString label = m.captured(2).trimmed().isEmpty() ? m.captured(1).trimmed()
                                                                    : m.captured(2).trimmed();
            return QStringLiteral("\\textbf{") + escapeLatex(label) + QLatin1Char('}');
        }, stash);

        // Bold.
        static const QRegularExpression bold(QStringLiteral("\\*\\*([^*\\n]+?)\\*\\*|__([^_\\n]+?)__"));
        work = replaceWithStash(work, bold, [&](const QRegularExpressionMatch &m) {
            const QString inner = m.captured(1).isEmpty() ? m.captured(2) : m.captured(1);
            return QStringLiteral("\\textbf{") + convertPlain(inner) + QLatin1Char('}');
        }, stash);

        // Italic with * or underscore.
        static const QRegularExpression italic(
                QStringLiteral("(?<!\\*)\\*(?!\\*)(?=\\S)([^*\\n]+?)(?<=\\S)\\*(?!\\*)|(?<!\\w)_(?=\\S)([^_\\n]+?)(?<=\\S)_(?!\\w)"));
        work = replaceWithStash(work, italic, [&](const QRegularExpressionMatch &m) {
            const QString inner = m.captured(1).isEmpty() ? m.captured(2) : m.captured(1);
            return QStringLiteral("\\emph{") + convertPlain(inner) + QLatin1Char('}');
        }, stash);

        // Strikethrough is kept readable if ulem is not loaded; use a simple
        // text form instead of silently dropping it.
        static const QRegularExpression strike(QStringLiteral("~~([^~\\n]+?)~~"));
        work = replaceWithStash(work, strike, [&](const QRegularExpressionMatch &m) {
            return QStringLiteral("\\sout{") + convertPlain(m.captured(1)) + QLatin1Char('}');
        }, stash);

        return escapeLatex(work);
    };

    QString out;
    int last = 0;
    const QVector<MathSpan> spans = findMathSpans(source);
    for (const MathSpan &span : spans) {
        out += convertPlain(source.mid(last, span.start - last));
        if (span.display)
            out += QStringLiteral("\\[") + span.tex + QStringLiteral("\\]");
        else
            out += QStringLiteral("\\(") + span.tex + QStringLiteral("\\)");
        last = span.start + span.length;
    }
    out += convertPlain(source.mid(last));
    return restoreTokens(out, stash);
}

QStringList splitTableRow(const QString &line)
{
    QString row = line.trimmed();
    row.replace(QStringLiteral("\\|"), QString(QChar(0x01)));
    if (row.startsWith(QLatin1Char('|')))
        row.remove(0, 1);
    if (row.endsWith(QLatin1Char('|')))
        row.chop(1);
    const QStringList raw = row.split(QLatin1Char('|'));
    QStringList cells;
    for (QString cell : raw) {
        cell.replace(QChar(0x01), QLatin1Char('|'));
        cells.append(cell.trimmed());
    }
    return cells;
}

bool isTaskItem(const QString &content, bool *checked, QString *rest)
{
    static const QRegularExpression task(QStringLiteral("^\\[([ xX])\\]\\s+(.*)$"));
    const auto match = task.match(content);
    if (!match.hasMatch())
        return false;
    *checked = match.captured(1).compare(QStringLiteral(" "), Qt::CaseInsensitive) != 0;
    *rest = match.captured(2);
    return true;
}

} // namespace

QString MarkdownExport::cleanProcessOutput(const QString &raw)
{
    static const QRegularExpression ansi(QStringLiteral("\x1b\\[[0-9;]*[A-Za-z]"));
    QString text = raw;
    text.remove(ansi);
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    const QStringList lines = text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    QStringList kept;
    static const QRegularExpression useful(QStringLiteral("^\\s*(!|l\\.\\d+|error:|.*Undefined control sequence.*|.*Missing.*|.*Runaway.*)"),
                                           QRegularExpression::CaseInsensitiveOption);
    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty())
            continue;
        if (useful.match(trimmed).hasMatch() || kept.size() < 2)
            kept.append(trimmed);
        if (kept.size() >= 4)
            break;
    }
    QString result = kept.join(QStringLiteral(" · "));
    if (result.isEmpty() && !lines.isEmpty())
        result = lines.last().trimmed();
    if (result.size() > 300)
        result = result.left(297) + QStringLiteral("…");
    return result;
}

QString MarkdownExport::toLatex(const QString &title, const QString &markdown)
{
    QString text = markdown;
    if (text.startsWith(QChar(0xFEFF)))
        text.remove(0, 1);
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    const QStringList lines = text.split(QLatin1Char('\n'));

    static const QRegularExpression headingRe(QStringLiteral("^(#{1,6})\\s+(.*)$"));
    static const QRegularExpression hrRe(QStringLiteral("^\\s*(\\*\\s*\\*\\s*\\*|[-_]\\s*[-_]\\s*[-_][-\\s]*)\\s*$"));
    static const QRegularExpression unorderedRe(QStringLiteral("^(\\s*)[-*+]\\s+(.*)$"));
    static const QRegularExpression orderedRe(QStringLiteral("^(\\s*)(\\d+)[.)]\\s+(.*)$"));
    static const QRegularExpression quoteRe(QStringLiteral("^\\s*>\\s?(.*)$"));
    static const QRegularExpression tableSepRe(
            QStringLiteral("^\\s*\\|?\\s*:?-{3,}:?\\s*(\\|\\s*:?-{3,}:?\\s*)*\\|?\\s*$"));

    struct ListLevel
    {
        bool ordered = false;
        int indent = 0;
    };
    QVector<ListLevel> lists;
    QStringList quoteLines;
    QStringList codeLines;
    QStringList mathLines;
    bool inCode = false;
    bool inDisplayMath = false;
    QString paragraph;
    QString body;
    bool hasH1 = false;

    auto flushParagraph = [&] {
        if (paragraph.trimmed().isEmpty()) {
            paragraph.clear();
            return;
        }
        body += inlineLatex(paragraph.trimmed());
        body += QStringLiteral("\n\n");
        paragraph.clear();
    };
    auto closeLists = [&] {
        while (!lists.isEmpty()) {
            const ListLevel level = lists.takeLast();
            body += level.ordered ? QStringLiteral("\\end{enumerate}\n")
                                  : QStringLiteral("\\end{itemize}\n");
        }
        if (!lists.isEmpty())
            return;
    };
    auto flushQuote = [&] {
        if (quoteLines.isEmpty())
            return;
        body += QStringLiteral("\\begin{quote}\n");
        for (const QString &line : quoteLines) {
            if (line.trimmed().isEmpty()) {
                body += QStringLiteral("\\par\n");
                continue;
            }
            body += inlineLatex(line);
            body += QStringLiteral("\\par\n");
        }
        body += QStringLiteral("\\end{quote}\n\n");
        quoteLines.clear();
    };
    auto closeBlocks = [&] {
        flushParagraph();
        closeLists();
        flushQuote();
    };

    for (int i = 0; i < lines.size(); ++i) {
        const QString &line = lines.at(i);
        const QString trimmed = line.trimmed();

        if (inCode) {
            if (trimmed.startsWith(QStringLiteral("```")) || trimmed.startsWith(QStringLiteral("~~~"))) {
                body += QStringLiteral("\\begin{verbatim}\n");
                for (const QString &codeLine : codeLines)
                    body += codeLine + QLatin1Char('\n');
                body += QStringLiteral("\\end{verbatim}\n\n");
                codeLines.clear();
                inCode = false;
            } else {
                codeLines.append(line);
            }
            continue;
        }

        if (inDisplayMath) {
            const int close = line.indexOf(QStringLiteral("$$"));
            if (close < 0) {
                mathLines.append(line);
            } else {
                const QString before = line.left(close);
                if (!before.isEmpty())
                    mathLines.append(before);
                body += QStringLiteral("\\[\n") + mathLines.join(QLatin1Char('\n')) + QStringLiteral("\n\\]\n\n");
                mathLines.clear();
                inDisplayMath = false;
                const QString tail = line.mid(close + 2).trimmed();
                if (!tail.isEmpty())
                    paragraph = tail;
            }
            continue;
        }

        if (trimmed.isEmpty()) {
            closeBlocks();
            continue;
        }

        if (trimmed.startsWith(QStringLiteral("```")) || trimmed.startsWith(QStringLiteral("~~~"))) {
            closeBlocks();
            inCode = true;
            codeLines.clear();
            continue;
        }

        // Display math starting at the beginning of a line.
        if (trimmed.startsWith(QStringLiteral("$$"))) {
            closeBlocks();
            const QString after = trimmed.mid(2);
            const int close = after.indexOf(QStringLiteral("$$"));
            if (close >= 0) {
                const QString content = after.left(close).trimmed();
                if (!content.isEmpty())
                    body += QStringLiteral("\\[\n") + content + QStringLiteral("\n\\]\n\n");
                const QString tail = after.mid(close + 2).trimmed();
                if (!tail.isEmpty())
                    paragraph = tail;
            } else {
                inDisplayMath = true;
                mathLines.clear();
                if (!after.trimmed().isEmpty())
                    mathLines.append(after);
            }
            continue;
        }

        const auto quoteMatch = quoteRe.match(line);
        if (quoteMatch.hasMatch()) {
            flushParagraph();
            closeLists();
            quoteLines.append(quoteMatch.captured(1));
            continue;
        }
        flushQuote();

        const auto heading = headingRe.match(trimmed);
        if (heading.hasMatch()) {
            flushParagraph();
            closeLists();
            const int level = int(heading.captured(1).size());
            if (level == 1)
                hasH1 = true;
            static const char *const commands[] = {"section", "subsection", "subsubsection",
                                                   "paragraph", "subparagraph", "subparagraph"};
            const QString command = QString::fromLatin1(commands[qBound(0, level - 1, 5)]);
            body += QStringLiteral("\\") + command + QStringLiteral("*{") + inlineLatex(heading.captured(2))
                    + QStringLiteral("}\n\n");
            continue;
        }

        if (hrRe.match(line).hasMatch()) {
            flushParagraph();
            closeLists();
            body += QStringLiteral("\\par\\noindent\\rule{\\linewidth}{0.4pt}\\par\n\n");
            continue;
        }

        // Simple pipe table with a separator row.
        if (line.contains(QLatin1Char('|')) && i + 1 < lines.size()
            && tableSepRe.match(lines.at(i + 1)).hasMatch()) {
            flushParagraph();
            closeLists();
            const QStringList header = splitTableRow(line);
            int columns = header.size();
            int rowIndex = i + 2;
            QVector<QStringList> rows;
            while (rowIndex < lines.size() && lines.at(rowIndex).contains(QLatin1Char('|'))
                   && !lines.at(rowIndex).trimmed().isEmpty()) {
                const QStringList cells = splitTableRow(lines.at(rowIndex));
                columns = qMax(columns, int(cells.size()));
                rows.append(cells);
                ++rowIndex;
            }
            if (columns <= 0) {
                columns = 1;
            }
            QString spec;
            for (int c = 0; c < columns; ++c)
                spec += QLatin1Char('l');
            body += QStringLiteral("\\begin{longtable}{") + spec + QStringLiteral("}\n\\hline\n");
            auto emitRow = [&](const QStringList &cells, bool headerRow) {
                QStringList rendered;
                for (int c = 0; c < columns; ++c) {
                    const QString cell = c < cells.size() ? cells.at(c) : QString();
                    QString converted = inlineLatex(cell);
                    if (headerRow && !converted.isEmpty())
                        converted = QStringLiteral("\\textbf{") + converted + QLatin1Char('}');
                    rendered.append(converted);
                }
                body += rendered.join(QStringLiteral(" & ")) + QStringLiteral(" \\\\ \\hline\n");
            };
            emitRow(header, true);
            for (const QStringList &row : rows)
                emitRow(row, false);
            body += QStringLiteral("\\end{longtable}\n\n");
            i = rowIndex - 1;
            continue;
        }

        const auto ordered = orderedRe.match(line);
        const auto unordered = unorderedRe.match(line);
        if (ordered.hasMatch() || unordered.hasMatch()) {
            flushParagraph();
            bool isOrdered = ordered.hasMatch();
            QString indentText = isOrdered ? ordered.captured(1) : unordered.captured(1);
            QString content = isOrdered ? ordered.captured(3) : unordered.captured(2);
            int indent = 0;
            for (const QChar c : indentText)
                indent += (c == QLatin1Char('\t')) ? 4 : 1;

            while (!lists.isEmpty() && indent < lists.last().indent) {
                const ListLevel level = lists.takeLast();
                body += level.ordered ? QStringLiteral("\\end{enumerate}\n")
                                      : QStringLiteral("\\end{itemize}\n");
            }
            if (!lists.isEmpty() && indent == lists.last().indent && lists.last().ordered != isOrdered) {
                const ListLevel level = lists.takeLast();
                body += level.ordered ? QStringLiteral("\\end{enumerate}\n")
                                      : QStringLiteral("\\end{itemize}\n");
            }
            if (lists.isEmpty() || indent > lists.last().indent) {
                body += isOrdered ? QStringLiteral("\\begin{enumerate}\n")
                                  : QStringLiteral("\\begin{itemize}\n");
                lists.append(ListLevel {isOrdered, indent});
            }

            bool taskDone = false;
            QString rest;
            QString prefix;
            if (isTaskItem(content, &taskDone, &rest)) {
                prefix = taskDone ? QStringLiteral("$\\checkmark$ ") : QStringLiteral("$\\square$ ");
                content = rest;
            }
            body += QStringLiteral("\\item ") + prefix + inlineLatex(content) + QLatin1Char('\n');
            continue;
        }

        if (!lists.isEmpty()) {
            // A non-list line ends the list unless it is a continuation line
            // indented under the item; treat it as paragraph text.
            closeLists();
        }
        if (!paragraph.isEmpty())
            paragraph += QLatin1Char(' ');
        paragraph += trimmed;
    }

    if (inCode) {
        body += QStringLiteral("\\begin{verbatim}\n");
        for (const QString &codeLine : codeLines)
            body += codeLine + QLatin1Char('\n');
        body += QStringLiteral("\\end{verbatim}\n\n");
    }
    if (inDisplayMath) {
        body += QStringLiteral("\\[\n") + mathLines.join(QLatin1Char('\n')) + QStringLiteral("\n\\]\n\n");
    }
    closeBlocks();

    const QString safeTitle = escapeLatex(title.trimmed().isEmpty() ? QStringLiteral("Note") : title.trimmed());
    QString latex;
    latex += QStringLiteral("\\documentclass[11pt,a4paper]{article}\n");
    latex += QStringLiteral("\\usepackage[margin=2.2cm]{geometry}\n");
    latex += QStringLiteral("\\usepackage{amsmath,amssymb,amsfonts}\n");
    latex += QStringLiteral("\\usepackage{graphicx}\n");
    latex += QStringLiteral("\\usepackage{xcolor}\n");
    latex += QStringLiteral("\\usepackage{enumitem}\n");
    latex += QStringLiteral("\\usepackage{longtable}\n");
    latex += QStringLiteral("\\usepackage{ulem}\n");
    latex += QStringLiteral("\\usepackage[hidelinks]{hyperref}\n");
    latex += QStringLiteral("\\usepackage{fontspec}\n");
    latex += QStringLiteral("\\IfFontExistsTF{Inter}{\\setmainfont{Inter}}{\\setmainfont{DejaVu Sans}}\n");
    latex += QStringLiteral("\\IfFontExistsTF{DejaVu Sans Mono}{\\setmonofont{DejaVu Sans Mono}}{}\n");
    latex += QStringLiteral("\\setlength{\\parindent}{0pt}\n");
    latex += QStringLiteral("\\setlength{\\parskip}{0.65em}\n");
    latex += QStringLiteral("\\setlist[itemize]{leftmargin=1.5em,itemsep=0.15em,topsep=0.25em}\n");
    latex += QStringLiteral("\\setlist[enumerate]{leftmargin=1.7em,itemsep=0.15em,topsep=0.25em}\n");
    latex += QStringLiteral("\\hypersetup{pdftitle={") + safeTitle + QStringLiteral("},pdfcreator={Study}}\n");
    latex += QStringLiteral("\\begin{document}\n");
    if (!hasH1) {
        latex += QStringLiteral("\\begin{center}\n{\\LARGE\\bfseries ") + safeTitle
                + QStringLiteral("}\n\\end{center}\n\n");
    }
    latex += body;
    if (!body.endsWith(QStringLiteral("\n\n")) && !body.isEmpty())
        latex += QLatin1Char('\n');
    latex += QStringLiteral("\\end{document}\n");
    return latex;
}

bool MarkdownExport::compileToPdf(const QString &latex, const QString &pdfPath, QString *error)
{
    const QString tectonic = QStandardPaths::findExecutable(QStringLiteral("tectonic"));
    if (tectonic.isEmpty()) {
        if (error)
            *error = QObject::tr("Tectonic is not installed. Install the tectonic package.");
        return false;
    }
    const QFileInfo target(pdfPath);
    if (pdfPath.isEmpty() || target.absoluteFilePath().isEmpty()) {
        if (error)
            *error = QObject::tr("No output file was given.");
        return false;
    }
    if (!QDir().mkpath(target.absolutePath())) {
        if (error)
            *error = QObject::tr("Could not create the output folder.");
        return false;
    }

    QTemporaryDir temp(QDir::tempPath() + QStringLiteral("/cutefish-study-export-XXXXXX"));
    if (!temp.isValid()) {
        if (error)
            *error = QObject::tr("Could not create a temporary folder for the export.");
        return false;
    }
    const QString source = temp.path() + QStringLiteral("/note.tex");
    QFile file(source);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QObject::tr("Could not write the LaTeX export source.");
        return false;
    }
    file.write(latex.toUtf8());
    file.close();

    QProcess process;
    process.setWorkingDirectory(temp.path());
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(tectonic, {QStringLiteral("-X"), QStringLiteral("compile"), QStringLiteral("note.tex")});
    if (!process.waitForStarted(8000)) {
        if (error)
            *error = QObject::tr("Could not start Tectonic. Check that it is installed.");
        return false;
    }
    if (!process.waitForFinished(120000)) {
        process.kill();
        process.waitForFinished(2000);
        if (error)
            *error = QObject::tr("The PDF export took too long and was stopped.");
        return false;
    }
    const QString output = cleanProcessOutput(QString::fromLocal8Bit(process.readAll()));
    const QString generated = temp.path() + QStringLiteral("/note.pdf");
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0
        || !QFileInfo::exists(generated)) {
        if (error)
            *error = output.isEmpty() ? QObject::tr("Tectonic could not build the PDF.") : output;
        return false;
    }

    const QString targetPath = target.absoluteFilePath();
    // A previous PDF at the same path may be read-only or still closing. Make
    // it writable and retry removing it, so re-exporting never fails here.
    if (QFileInfo::exists(targetPath)) {
        const QFile::Permissions perms = QFile::permissions(targetPath);
        if (!(perms & QFileDevice::WriteOwner))
            QFile::setPermissions(targetPath, perms | QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        for (int attempt = 0; attempt < 5 && QFileInfo::exists(targetPath); ++attempt) {
            QFile::remove(targetPath);
            if (!QFileInfo::exists(targetPath))
                break;
            QThread::msleep(50);
        }
        if (QFileInfo::exists(targetPath)) {
            if (error)
                *error = QObject::tr("Could not replace the existing PDF. Close it in another app and try again.");
            return false;
        }
    }
    // Copy next to the target, then rename into place, so a failed copy never
    // leaves a broken PDF behind.
    const QString partPath = targetPath + QStringLiteral(".part");
    if (QFileInfo::exists(partPath)) {
        QFile::setPermissions(partPath, QFile::permissions(partPath) | QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        QFile::remove(partPath);
    }
    if (!QFile::copy(generated, partPath) || !QFile::rename(partPath, targetPath)) {
        QFile::remove(partPath);
        if (error)
            *error = QObject::tr("Could not write the PDF to the chosen folder.");
        return false;
    }
    return true;
}
