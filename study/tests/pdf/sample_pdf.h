#pragma once

#include <QColor>
#include <QDir>
#include <QFile>
#include <QFont>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QString>

inline bool makeSamplePdf(const QString &path, bool twoPages = true)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QPdfWriter writer(path);
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setPageMargins(QMarginsF(20, 20, 20, 20), QPageLayout::Millimeter);
    writer.setResolution(72);
    writer.setTitle(QStringLiteral("Calculus notes"));
    QPainter p;
    if (!p.begin(&writer))
        return false;

    auto drawLine = [&p](int x, int y, const QString &text, int size, bool bold) {
        QFont f(QStringLiteral("Inter"));
        f.setPixelSize(size);
        f.setBold(bold);
        p.setFont(f);
        p.setPen(QColor(QStringLiteral("#18202C")));
        p.drawText(x, y, text);
    };

    drawLine(56, 70, QStringLiteral("Calculus notes"), 20, true);
    drawLine(56, 100, QStringLiteral("The derivative of x^2 is 2x."), 12, false);
    drawLine(56, 122, QStringLiteral("The integral of 2x dx is x^2 + C."), 12, false);
    drawLine(56, 144, QStringLiteral("Remember: check the domain before solving."), 12, false);
    drawLine(56, 180, QStringLiteral("Limit as h approaches zero:"), 12, false);
    drawLine(70, 202, QStringLiteral("f'(x) = lim (f(x+h) - f(x)) / h"), 12, false);
    drawLine(56, 240, QStringLiteral("Practice: differentiate sin(3x) and cos(x^2)."), 12, false);
    drawLine(56, 270, QStringLiteral("Answer: 3 cos(3x) and -2x sin(x^2)."), 12, false);

    if (twoPages) {
        writer.newPage();
        drawLine(56, 70, QStringLiteral("Integrals and areas"), 20, true);
        drawLine(56, 100, QStringLiteral("Area under y = x^2 from 0 to 1 is 1/3."), 12, false);
        drawLine(56, 122, QStringLiteral("Use substitution when the inner derivative is present."), 12, false);
        drawLine(56, 144, QStringLiteral("Do not forget the constant of integration."), 12, false);
    }
    p.end();
    return QFile::exists(path);
}
