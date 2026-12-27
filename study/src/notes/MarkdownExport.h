#pragma once

#include <QString>

// Converts a Markdown note to a complete LaTeX document and compiles it with
// Tectonic. The converter keeps real LaTeX math and supports the Markdown
// constructs the Notes editor offers.
class MarkdownExport
{
public:
    static QString toLatex(const QString &title, const QString &markdown);

    // Writes the PDF to pdfPath. On failure returns false and fills error.
    static bool compileToPdf(const QString &latex, const QString &pdfPath, QString *error);

    static QString cleanProcessOutput(const QString &raw);
};
