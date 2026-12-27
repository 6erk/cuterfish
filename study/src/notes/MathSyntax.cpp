#include "MathSyntax.h"

#include <QRegularExpression>

namespace {

bool isEscaped(const QString &text, int index)
{
    int backslashes = 0;
    for (int i = index - 1; i >= 0 && text.at(i) == QLatin1Char('\\'); --i)
        ++backslashes;
    return (backslashes % 2) == 1;
}

// A single number with optional separators, like "5", "4.50" or "1,200" is
// almost always a price when written between dollars in prose.
bool looksLikeCurrency(const QString &content)
{
    static const QRegularExpression number(QStringLiteral("^\\s*[+-]?[0-9][0-9.,]*\\s*$"));
    return number.match(content).hasMatch();
}

} // namespace

QVector<MathSpan> findMathSpans(const QString &text)
{
    QVector<MathSpan> spans;
    const int n = text.size();
    bool inFence = false;
    int i = 0;

    while (i < n) {
        // Track fenced code blocks by line so that ``` inside a line doesn't
        // toggle anything.
        if (i == 0 || text.at(i - 1) == QLatin1Char('\n')) {
            int lineEnd = text.indexOf(QLatin1Char('\n'), i);
            if (lineEnd < 0)
                lineEnd = n;
            const QString line = text.mid(i, lineEnd - i).trimmed();
            if (line.startsWith(QStringLiteral("```")) || line.startsWith(QStringLiteral("~~~"))) {
                inFence = !inFence;
                i = lineEnd + 1;
                continue;
            }
        }
        if (inFence) {
            const int next = text.indexOf(QLatin1Char('\n'), i);
            if (next < 0)
                break;
            i = next + 1;
            continue;
        }

        const QChar c = text.at(i);
        if (c == QLatin1Char('\\')) {
            i += 2;
            continue;
        }
        if (c == QLatin1Char('`')) {
            // Skip inline code runs with the same number of backticks.
            int ticks = 1;
            while (i + ticks < n && text.at(i + ticks) == QLatin1Char('`'))
                ++ticks;
            const QString fence(ticks, QLatin1Char('`'));
            const int close = text.indexOf(fence, i + ticks);
            if (close < 0) {
                i += ticks;
            } else {
                i = close + ticks;
            }
            continue;
        }

        if (c != QLatin1Char('$')) {
            ++i;
            continue;
        }

        // Display math $$...$$
        if (i + 1 < n && text.at(i + 1) == QLatin1Char('$') && !isEscaped(text, i)) {
            int j = i + 2;
            int close = -1;
            while (j < n) {
                if (text.at(j) == QLatin1Char('\\')) {
                    j += 2;
                    continue;
                }
                if (text.at(j) == QLatin1Char('$') && j + 1 < n && text.at(j + 1) == QLatin1Char('$')) {
                    close = j;
                    break;
                }
                ++j;
            }
            if (close > i + 1) {
                const QString content = text.mid(i + 2, close - (i + 2));
                if (!content.trimmed().isEmpty()) {
                    spans.append(MathSpan {i, close + 2 - i, content.trimmed(), true});
                    i = close + 2;
                    continue;
                }
            }
            i += 2;
            continue;
        }

        // Inline $...$ on one line.
        if (i + 1 < n && !text.at(i + 1).isSpace() && text.at(i + 1) != QLatin1Char('$')) {
            int j = i + 1;
            int close = -1;
            while (j < n && text.at(j) != QLatin1Char('\n')) {
                if (text.at(j) == QLatin1Char('\\')) {
                    j += 2;
                    continue;
                }
                if (text.at(j) == QLatin1Char('$')) {
                    close = j;
                    break;
                }
                ++j;
            }
            if (close > i + 1 && !text.at(close - 1).isSpace()) {
                const QString content = text.mid(i + 1, close - (i + 1));
                const QChar after = close + 1 < n ? text.at(close + 1) : QChar();
                if (!looksLikeCurrency(content) && !after.isDigit()) {
                    spans.append(MathSpan {i, close + 1 - i, content.trimmed(), false});
                    i = close + 1;
                    continue;
                }
            }
        }
        ++i;
    }
    return spans;
}
