#include "MarkdownHighlighter.h"
#include "../ui/Theme.h"

MarkdownHighlighter::MarkdownHighlighter(QTextDocument *document)
    : QSyntaxHighlighter(document)
{
    const QColor ink = Theme::ink();
    const QColor accent = Theme::accent();
    const QColor muted = Theme::muted();
    const QColor success(QStringLiteral("#2E9E6B"));

    QTextCharFormat heading;
    heading.setForeground(ink);
    heading.setFontWeight(QFont::DemiBold);
    QTextCharFormat headingRule;
    headingRule.setForeground(accent);
    headingRule.setFontWeight(QFont::Bold);
    m_rules.append({QRegularExpression(QStringLiteral("^#{1,6}\\s.*$")), heading});
    m_rules.append({QRegularExpression(QStringLiteral("^#{1,6}(?=\\s)")), headingRule});

    QTextCharFormat bold;
    bold.setFontWeight(QFont::DemiBold);
    bold.setForeground(ink);
    m_rules.append({QRegularExpression(QStringLiteral("\\*\\*[^*\\n]+\\*\\*")), bold});

    QTextCharFormat italic;
    italic.setFontItalic(true);
    m_rules.append({QRegularExpression(QStringLiteral("(?<!\\*)\\*[^*\\n]+\\*(?!\\*)")), italic});

    QTextCharFormat code;
    code.setForeground(Theme::ink());
    m_rules.append({QRegularExpression(QStringLiteral("`[^`\\n]+`")), code});

    QTextCharFormat math;
    math.setForeground(accent);
    m_rules.append({QRegularExpression(QStringLiteral("\\$\\$.*\\$\\$|\\$[^$\\n]+\\$")), math});

    QTextCharFormat wiki;
    wiki.setForeground(Theme::accent());
    wiki.setFontUnderline(false);
    m_rules.append({QRegularExpression(QStringLiteral("\\[\\[[^\\]\\n]+\\]\\]")), wiki});

    QTextCharFormat link;
    link.setForeground(accent);
    m_rules.append({QRegularExpression(QStringLiteral("\\[[^\\]\\n]+\\]\\([^)\\n]+\\)")), link});

    QTextCharFormat quote;
    quote.setForeground(muted);
    m_rules.append({QRegularExpression(QStringLiteral("^>\\s?.*$")), quote});

    QTextCharFormat taskDone;
    taskDone.setForeground(success);
    m_rules.append({QRegularExpression(QStringLiteral("^\\s*[-*+]\\s+\\[[xX]\\].*$")), taskDone});

    QTextCharFormat listMarker;
    listMarker.setForeground(accent);
    listMarker.setFontWeight(QFont::DemiBold);
    m_rules.append({QRegularExpression(QStringLiteral("^\\s*(?:[-*+]|\\d+[.)])(?=\\s)")), listMarker});

    QTextCharFormat rule;
    rule.setForeground(muted);
    m_rules.append({QRegularExpression(QStringLiteral("^\\s*(?:---+|\\*\\*\\*+)\\s*$")), rule});

    QTextCharFormat fence;
    fence.setForeground(muted);
    m_rules.append({QRegularExpression(QStringLiteral("^\\s*(?:```|~~~).*$")), fence});
}

void MarkdownHighlighter::highlightBlock(const QString &text)
{
    for (const Rule &rule : m_rules) {
        auto it = rule.pattern.globalMatch(text);
        while (it.hasNext()) {
            const auto match = it.next();
            setFormat(match.capturedStart(), match.capturedLength(), rule.format);
        }
    }
}
