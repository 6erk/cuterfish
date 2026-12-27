#pragma once

#include <QString>
#include <QVector>

// One inline $...$ or display $$...$$ formula in a Markdown source.
struct MathSpan
{
    int start = 0;      // index of the first delimiter character in the source
    int length = 0;     // full length, including delimiters
    QString tex;        // formula text without delimiters, trimmed
    bool display = false;
};

// Finds math spans while skipping fenced code blocks, inline code, escaped
// dollar signs, and obvious currency amounts such as "$5".
QVector<MathSpan> findMathSpans(const QString &text);
