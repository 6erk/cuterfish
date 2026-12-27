#pragma once

#include <QColor>
#include <QString>

class PdfDocumentModel;

namespace PdfExporter {

// Writes a complete annotated PDF to outPath. The source PDFs are never
// modified until the output has been written successfully.
bool exportDocument(const PdfDocumentModel &model, const QString &outPath, QString *error);

QString highlightAlphaCssColor(const QColor &color);

} // namespace PdfExporter
