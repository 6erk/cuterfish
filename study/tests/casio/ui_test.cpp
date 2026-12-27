#include "CasioCalculator.h"

#include <QApplication>
#include <QDir>
#include <QImage>
#include <QTest>
#include <cstdio>

static int g_failures = 0;

static void check(bool ok, const char *what)
{
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++g_failures;
    }
}

static void shot(CasioCalculator &calc, const QString &name)
{
    calc.repaint();
    QCoreApplication::processEvents();
    const QImage img = calc.grab().toImage();
    check(!img.isNull() && img.width() == calc.width() && img.height() == calc.height(), qPrintable("screenshot " + name));
    const bool saved = img.save(name);
    check(saved, qPrintable("save " + name));
    std::printf("saved %s (%dx%d)\n", qPrintable(name), img.width(), img.height());
}

static void key(CasioCalculator &calc, Qt::Key k) { QTest::keyClick(&calc, k); }
static void keys(CasioCalculator &calc, const char *s) { QTest::keyClicks(&calc, QString::fromUtf8(s)); }

static void goHome(CasioCalculator &calc)
{
    key(calc, Qt::Key_Home);
}

// HOME grid is 5 columns x 3 rows in this layout.
static void openApp(CasioCalculator &calc, int index)
{
    goHome(calc);
    const int row = index / 5, col = index % 5;
    for (int c = 0; c < col; ++c)
        key(calc, Qt::Key_Right);
    for (int r = 0; r < row; ++r)
        key(calc, Qt::Key_Down);
    key(calc, Qt::Key_Return);
}

static void selectAndGo(CasioCalculator &calc, int downs)
{
    for (int i = 0; i < downs; ++i)
        key(calc, Qt::Key_Down);
    key(calc, Qt::Key_Return);
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QDir().mkpath(QStringLiteral("shots"));
    CasioCalculator calc;
    calc.resize(408, 760);
    calc.show();
    QTest::qWait(40);
    calc.resetToHome();
    shot(calc, QStringLiteral("shots/casio_home.png"));

    // ---- Berechnung with physical keyboard input ----
    key(calc, Qt::Key_Return); // HOME selection 0 = Berechnung
    keys(calc, "2+3*4");
    key(calc, Qt::Key_Return);
    shot(calc, QStringLiteral("shots/casio_calculate.png"));
    // Clear and test a complex-valued expression in Calculate.
    key(calc, Qt::Key_Escape);
    keys(calc, "sqrt(-1)");
    key(calc, Qt::Key_Return);
    shot(calc, QStringLiteral("shots/casio_calculate_complex.png"));
    // Division by zero must show an error, not crash.
    key(calc, Qt::Key_Escape);
    keys(calc, "1/0");
    key(calc, Qt::Key_Return);
    shot(calc, QStringLiteral("shots/casio_error.png"));

    // ---- Keypad mouse path: 7 + 8 EXE = 15 ----
    key(calc, Qt::Key_Escape);
    QTest::mouseClick(&calc, Qt::LeftButton, Qt::NoModifier, QPoint(49, 518));  // 7
    QTest::mouseClick(&calc, Qt::LeftButton, Qt::NoModifier, QPoint(282, 651)); // +
    QTest::mouseClick(&calc, Qt::LeftButton, Qt::NoModifier, QPoint(126, 518)); // 8
    QTest::mouseClick(&calc, Qt::LeftButton, Qt::NoModifier, QPoint(359, 718)); // EXE
    shot(calc, QStringLiteral("shots/casio_calculate_mouse.png"));

    // ---- Statistics (1-variable) ----
    openApp(calc, 1);
    key(calc, Qt::Key_Return); // 1-Variable
    keys(calc, "1");
    key(calc, Qt::Key_Down);
    keys(calc, "2");
    key(calc, Qt::Key_Down);
    keys(calc, "3");
    key(calc, Qt::Key_F2); // TOOLS
    key(calc, Qt::Key_Return); // 1-Var-Ergebnisse
    shot(calc, QStringLiteral("shots/casio_statistics.png"));
    key(calc, Qt::Key_Left); // back to data grid

    // ---- Distribution: Normal PD ----
    openApp(calc, 2);
    key(calc, Qt::Key_Return); // Normal PD
    key(calc, Qt::Key_Return);
    key(calc, Qt::Key_Return);
    key(calc, Qt::Key_Return);
    shot(calc, QStringLiteral("shots/casio_distribution.png"));
    key(calc, Qt::Key_Left);

    // ---- Table: f(x) = x^2 ----
    openApp(calc, 4);
    keys(calc, "x^2");
    key(calc, Qt::Key_Return); // g(x)
    key(calc, Qt::Key_Return); // Start
    key(calc, Qt::Key_Return); // Ende
    key(calc, Qt::Key_Return); // Schritt
    key(calc, Qt::Key_Return); // submit
    shot(calc, QStringLiteral("shots/casio_table.png"));
    key(calc, Qt::Key_Left);

    // ---- Spreadsheet ----
    openApp(calc, 3);
    keys(calc, "=1+2");
    key(calc, Qt::Key_Right);
    keys(calc, "=A1*3");
    key(calc, Qt::Key_Return);
    shot(calc, QStringLiteral("shots/casio_spreadsheet.png"));

    // ---- Equation: 2x2 simultaneous system ----
    openApp(calc, 5);
    key(calc, Qt::Key_Return); // Simultane Gleichungen
    key(calc, Qt::Key_Return); // 2 Unbekannte
    keys(calc, "2");
    key(calc, Qt::Key_Right);
    keys(calc, "1");
    key(calc, Qt::Key_Right);
    keys(calc, "5");
    key(calc, Qt::Key_Left);
    key(calc, Qt::Key_Left);
    key(calc, Qt::Key_Down);
    keys(calc, "1");
    key(calc, Qt::Key_Right);
    keys(calc, "-1");
    key(calc, Qt::Key_Right);
    keys(calc, "1");
    key(calc, Qt::Key_F2); // solve via TOOLS
    shot(calc, QStringLiteral("shots/casio_equation.png"));
    key(calc, Qt::Key_Left);

    // ---- Inequality: x^2 - 5x + 6 > 0 ----
    openApp(calc, 6);
    key(calc, Qt::Key_Return); // Grad 2
    key(calc, Qt::Key_Return); // > 0
    keys(calc, "1");
    key(calc, Qt::Key_Return);
    keys(calc, "-5");
    key(calc, Qt::Key_Return);
    keys(calc, "6");
    key(calc, Qt::Key_Return);
    shot(calc, QStringLiteral("shots/casio_inequality.png"));
    key(calc, Qt::Key_Left);

    // ---- Complex ----
    openApp(calc, 7);
    keys(calc, "(1+2i)*(3+i)");
    key(calc, Qt::Key_Return);
    shot(calc, QStringLiteral("shots/casio_complex.png"));

    // ---- Base-N: FF + 1 in HEX ----
    openApp(calc, 8);
    key(calc, Qt::Key_F6); // FORMAT opens base menu in Base-N
    key(calc, Qt::Key_Down); // HEX
    key(calc, Qt::Key_Return);
    keys(calc, "FF+1");
    key(calc, Qt::Key_Return);
    shot(calc, QStringLiteral("shots/casio_basen.png"));

    // ---- Matrix: define A then invert it ----
    openApp(calc, 9);
    key(calc, Qt::Key_Return); // MatA bearbeiten -> dimensions
    key(calc, Qt::Key_Down);   // 2 Zeilen
    key(calc, Qt::Key_Return);
    key(calc, Qt::Key_Down);   // 2 Spalten
    key(calc, Qt::Key_Return);
    keys(calc, "1");
    key(calc, Qt::Key_Right);
    keys(calc, "2");
    key(calc, Qt::Key_Left);
    key(calc, Qt::Key_Down);
    keys(calc, "3");
    key(calc, Qt::Key_Right);
    keys(calc, "4");
    key(calc, Qt::Key_Return); // last cell EXE -> save -> matrix menu
    selectAndGo(calc, 4);      // Matrixrechnung
    selectAndGo(calc, 5);      // MatA^-1
    key(calc, Qt::Key_Return); // default A
    shot(calc, QStringLiteral("shots/casio_matrix.png"));
    key(calc, Qt::Key_Left);

    // ---- Vector: define A = (1, 2, 2) and compute |A| ----
    openApp(calc, 10);
    key(calc, Qt::Key_Return); // VctA bearbeiten
    key(calc, Qt::Key_Down);   // 3 Dimensionen
    key(calc, Qt::Key_Return);
    keys(calc, "1");
    key(calc, Qt::Key_Return);
    keys(calc, "2");
    key(calc, Qt::Key_Return);
    keys(calc, "2");
    key(calc, Qt::Key_Return); // submit -> vector menu
    selectAndGo(calc, 4);      // Vektoroperation
    selectAndGo(calc, 5);      // |VctA|
    key(calc, Qt::Key_Return); // default A
    shot(calc, QStringLiteral("shots/casio_vector.png"));
    key(calc, Qt::Key_Left);

    // ---- Ratio: A:B = X:D with A=1, B=2, D=6 -> X=3 ----
    openApp(calc, 11);
    key(calc, Qt::Key_Return);
    keys(calc, "1");
    key(calc, Qt::Key_Return);
    keys(calc, "2");
    key(calc, Qt::Key_Return);
    keys(calc, "6");
    key(calc, Qt::Key_Return);
    shot(calc, QStringLiteral("shots/casio_ratio.png"));
    key(calc, Qt::Key_Left);

    // ---- MathBox ----
    openApp(calc, 12);
    key(calc, Qt::Key_Return); // Würfelwurf
    shot(calc, QStringLiteral("shots/casio_mathbox.png"));

    // ---- SETTINGS and CATALOG screens ----
    goHome(calc);
    key(calc, Qt::Key_Return); // Berechnung
    key(calc, Qt::Key_F3);     // SETTINGS
    key(calc, Qt::Key_Return); // Recheneinstellungen
    shot(calc, QStringLiteral("shots/casio_settings.png"));
    key(calc, Qt::Key_Left);   // back to SETTINGS
    key(calc, Qt::Key_Left);   // back to input
    key(calc, Qt::Key_F1);     // CATALOG
    shot(calc, QStringLiteral("shots/casio_catalog.png"));

    // Physical power off / on sanity check.
    goHome(calc);
    key(calc, Qt::Key_Return);
    // SHIFT + AC via mouse: SHIFT key center and AC key center for 408x760.
    QTest::mouseClick(&calc, Qt::LeftButton, Qt::NoModifier, QPoint(43, 328));  // SHIFT
    QTest::mouseClick(&calc, Qt::LeftButton, Qt::NoModifier, QPoint(359, 518)); // AC
    shot(calc, QStringLiteral("shots/casio_off.png"));

    std::printf("ui test: %s (%d failures)\n", g_failures ? "FAIL" : "OK", g_failures);
    return g_failures ? 1 : 0;
}
