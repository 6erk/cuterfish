// Cutefish Study — native Qt 6 replica of the Casio fx-991DE CW.
// Functional, independent implementation. No Casio ROM or firmware.
#include "CasioCalculator.h"
#include "CasioEngine.h"

#include <QApplication>
#include <QDateTime>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <QToolTip>
#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <optional>

using namespace casio;

namespace {

enum class App {
    Calculate, Statistics, Distribution, Spreadsheet, Table, Equation, Inequality,
    Complex, BaseN, Matrix, Vector, Ratio, MathBox
};

enum class View { Home, Input, Form, Grid, Text, Menu, Off };

enum class KeyId {
    On, Home, Up, Settings, Back, Left, Ok, Right, Down, PageUp, PageDown,
    Shift, Variable, Function, Catalog, Tools,
    X, Frac, Sqrt, Power, Square, LogBase,
    Ans, Sin, Cos, Tan, LParen, RParen,
    K7, K8, K9, Del, Ac,
    K4, K5, K6, Mul, Div,
    K1, K2, K3, Add, Sub,
    K0, Dot, Exp10, Format, Exe, None
};

struct Hit
{
    QRectF rect;
    KeyId id = KeyId::None;
};

struct FormField
{
    QString label;
    QString value;
    int cursor = 0;
};

struct FormData
{
    QString title;
    std::vector<FormField> fields;
    int selected = 0;
    int top = 0;
    QString error;
    std::function<bool(FormData &)> onSubmit;
    std::function<void()> onBack;
};

struct MenuItemDef
{
    QString label;
    QString detail;
    std::function<void()> action;
};

struct MenuData
{
    QString title;
    std::vector<MenuItemDef> items;
    int selected = 0;
    int top = 0;
    std::function<void()> onBack;
};

struct GridData
{
    enum class Kind { Generic, Stats, Spreadsheet, MatrixEdit, ReadOnlyTable };
    Kind kind = Kind::Generic;
    QString title;
    QStringList headers;
    QStringList rowLabels;
    std::vector<std::vector<QString>> cells;
    int selRow = 0;
    int selCol = 0;
    int topRow = 0;
    bool readOnly = false;
    bool finishOnLastCell = false;
    bool addRowsOnLast = false;
    std::function<void(GridData &)> onSubmit;
    std::function<void(GridData &)> onTools;
    std::function<void()> onBack;
};

struct TextData
{
    QString title;
    QStringList lines;
    int scroll = 0;
    std::function<void()> onBack;
};

struct StatsState
{
    bool twoVar = false;
};

struct TableState
{
    QString fExpr;
    QString gExpr;
    long double start = 1, end = 5, step = 1;
};

struct DistributionState
{
    QString kind;
};

struct MatrixState
{
    Matrix mats[4];
    int editIndex = -1;
};

struct VectorState
{
    Vector3 vecs[4];
    bool set[4] = {false, false, false, false};
    int count = 4;
    VectorState()
    {
        for (auto &v : vecs) {
            v.dim = 3;
            v.x = v.y = v.z = {0, 0};
        }
    }
};

struct FormContext
{
    enum class Kind {
        None, Table, Distribution, EquationPoly, EquationGeneral, Inequality, MatrixBinary,
        MatrixUnary, MatrixIdentity, VectorEdit, VectorBinary, Ratio, MathBoxCircle, MathBoxLine
    };
    Kind kind = Kind::None;
    QString param;
    int index = 0;
    int degree = 0;
    int relation = 0;
    bool twoVar = false;
};

// Small integer parser for Base-N mode. Digits A-F are valid digits, not variables.
class IntParser
{
public:
    IntParser(QString input, int base, long long ans) : m_base(base), m_ans(ans)
    {
        input.replace(QChar(0x2212), QStringLiteral("-"));
        input.replace(QChar(0x00D7), QStringLiteral("*"));
        input.replace(QChar(0x00F7), QStringLiteral("/"));
        input.remove(QLatin1Char(' '));
        m_s = input;
    }

    bool parse(long long *out, QString *error)
    {
        m_pos = 0;
        m_error.clear();
        if (m_s.trimmed().isEmpty()) {
            m_error = QStringLiteral("Eingabe fehlt");
            return false;
        }
        const long long v = parseOr();
        if (!m_error.isEmpty() || m_pos != m_s.size()) {
            if (m_error.isEmpty())
                m_error = QStringLiteral("Syntaxfehler");
            *error = m_error;
            return false;
        }
        *out = v;
        return true;
    }

private:
    void skip()
    {
        while (m_pos < m_s.size() && m_s.at(m_pos).isSpace())
            ++m_pos;
    }
    bool word(const QString &w)
    {
        skip();
        if (m_s.mid(m_pos, w.size()).compare(w, Qt::CaseInsensitive) == 0) {
            const int after = m_pos + w.size();
            const bool boundary = after >= m_s.size() || !m_s.at(after).isLetterOrNumber();
            if (boundary) {
                m_pos = after;
                return true;
            }
        }
        return false;
    }
    long long parseOr()
    {
        long long v = parseXor();
        while (m_error.isEmpty() && word(QStringLiteral("or")))
            v = v | parseXor();
        return v;
    }
    long long parseXor()
    {
        long long v = parseAnd();
        while (m_error.isEmpty() && word(QStringLiteral("xor")))
            v = v ^ parseAnd();
        return v;
    }
    long long parseAnd()
    {
        long long v = parseAdd();
        while (m_error.isEmpty() && word(QStringLiteral("and")))
            v = v & parseAdd();
        return v;
    }
    long long parseAdd()
    {
        long long v = parseMul();
        for (;;) {
            skip();
            if (m_pos < m_s.size() && m_s.at(m_pos) == QLatin1Char('+')) {
                ++m_pos;
                v += parseMul();
            } else if (m_pos < m_s.size() && m_s.at(m_pos) == QLatin1Char('-')) {
                ++m_pos;
                v -= parseMul();
            } else {
                break;
            }
        }
        return v;
    }
    long long parseMul()
    {
        long long v = parseUnary();
        for (;;) {
            skip();
            if (m_pos >= m_s.size())
                break;
            const QChar c = m_s.at(m_pos);
            if (c == QLatin1Char('*')) {
                ++m_pos;
                v *= parseUnary();
            } else if (c == QLatin1Char('/')) {
                ++m_pos;
                const long long d = parseUnary();
                if (d == 0) {
                    m_error = QStringLiteral("Division durch 0");
                    return 0;
                }
                v /= d;
            } else if (word(QStringLiteral("mod"))) {
                const long long d = parseUnary();
                if (d == 0) {
                    m_error = QStringLiteral("Division durch 0");
                    return 0;
                }
                v %= d;
            } else {
                break;
            }
        }
        return v;
    }
    long long parseUnary()
    {
        skip();
        if (m_pos < m_s.size() && m_s.at(m_pos) == QLatin1Char('-')) {
            ++m_pos;
            return -parseUnary();
        }
        if (m_pos < m_s.size() && m_s.at(m_pos) == QLatin1Char('+')) {
            ++m_pos;
            return parseUnary();
        }
        if (word(QStringLiteral("not")))
            return ~parseUnary();
        return parsePower();
    }
    long long parsePower()
    {
        long long base = parsePrimary();
        skip();
        if (m_error.isEmpty() && m_pos < m_s.size() && m_s.at(m_pos) == QLatin1Char('^')) {
            ++m_pos;
            const long long e = parseUnary();
            if (e < 0 || e > 62) {
                m_error = QStringLiteral("Math. Fehler");
                return 0;
            }
            long long r = 1;
            for (long long i = 0; i < e; ++i)
                r *= base;
            return r;
        }
        return base;
    }
    long long parsePrimary()
    {
        skip();
        if (m_pos >= m_s.size()) {
            m_error = QStringLiteral("Ausdruck erwartet");
            return 0;
        }
        if (m_s.at(m_pos) == QLatin1Char('(')) {
            ++m_pos;
            const long long v = parseOr();
            skip();
            if (m_pos >= m_s.size() || m_s.at(m_pos) != QLatin1Char(')')) {
                m_error = QStringLiteral("Klammer fehlt");
                return 0;
            }
            ++m_pos;
            return v;
        }
        if (QStringView(m_s).mid(m_pos, 3).compare(QStringLiteral("Ans"), Qt::CaseInsensitive) == 0) {
            m_pos += 3;
            return m_ans;
        }
        skip();
        const int start = m_pos;
        while (m_pos < m_s.size() && m_s.at(m_pos).isLetterOrNumber())
            ++m_pos;
        if (start == m_pos) {
            m_error = QStringLiteral("Syntaxfehler");
            return 0;
        }
        QString token = m_s.mid(start, m_pos - start).toUpper();
        // "and", "or", etc. are handled before reaching here; a hex token is read now.
        unsigned long long v = 0;
        for (QChar c : token) {
            int d = -1;
            if (c >= QLatin1Char('0') && c <= QLatin1Char('9'))
                d = c.unicode() - '0';
            else if (c >= QLatin1Char('A') && c <= QLatin1Char('F'))
                d = c.unicode() - 'A' + 10;
            if (d < 0 || d >= m_base) {
                m_error = QStringLiteral("Ungültige Ziffer");
                return 0;
            }
            if (v > 0x7FFFFFFFFFFFFFFFULL / 16ULL) {
                m_error = QStringLiteral("Overflow");
                return 0;
            }
            v = v * static_cast<unsigned>(m_base) + static_cast<unsigned>(d);
        }
        return static_cast<long long>(v);
    }

    QString m_s;
    int m_pos = 0;
    int m_base = 10;
    long long m_ans = 0;
    QString m_error;
};

} // namespace

struct CasioCalculator::Impl
{
    explicit Impl(CasioCalculator *owner);

    CasioCalculator *q = nullptr;
    Settings settings;
    EvalContext ectx;
    App app = App::Calculate;
    View view = View::Home;

    bool on = true;
    bool shift = false;
    bool insertMode = false;
    bool hasResult = false;
    bool showDecimal = false;
    bool baseHasResult = false;
    bool lastTruth = false;
    bool lastHaveTruth = false;
    QString input;
    int cursor = 0;
    QString resultLine;
    Complex lastValue;
    FormattedResult lastFmt;
    QStringList histIn, histOut;
    int histPos = -1;
    int base = 10;
    long long baseLast = 0;
    int homeSel = 0;

    std::vector<Hit> hits;
    QRectF bodyRect, lcdRect, lcdInner;
    KeyId pressed = KeyId::None;
    KeyId hovered = KeyId::None;

    MenuData menu;
    FormData form;
    GridData grid;
    TextData text;
    StatsState stats;
    TableState table;
    MatrixState matrix;
    VectorState vectors;

    // Paint and layout
    void relayout();
    void paint(QPainter &p);
    void paintDevice(QPainter &p);
    void paintKeys(QPainter &p);
    void paintScreen(QPainter &p, const QRectF &area);
    void paintStatus(QPainter &p, const QRectF &area, const QString &title);
    void paintHome(QPainter &p, const QRectF &area);
    void paintInput(QPainter &p, const QRectF &area);
    void paintMenu(QPainter &p, const QRectF &area);
    void paintForm(QPainter &p, const QRectF &area);
    void paintGrid(QPainter &p, const QRectF &area);
    void paintText(QPainter &p, const QRectF &area);
    void paintHomeIcon(QPainter &p, const QRectF &r, App a, const QColor &ink, bool selected);
    void paintKey(QPainter &p, const Hit &hit, const QRectF &visual);
    static QString appTitle(App a);
    static QString primaryGlyph(KeyId id);
    static QString shiftGlyph(KeyId id);
    static QString topLabel(KeyId id);
    static bool isTopKey(KeyId id);
    static bool isFunctionKey(KeyId id);

    // Input handling
    void pressAt(const QPointF &pt);
    void release();
    void hoverAt(const QPointF &pt);
    void handleKey(KeyId id);
    void handleText(const QString &text);
    void handleHomeKey(KeyId id, bool sh);
    void handleInputKey(KeyId id, bool sh);
    void handleMenuKey(KeyId id, bool sh);
    void handleFormKey(KeyId id, bool sh);
    void handleGridKey(KeyId id, bool sh);
    void handleTextKey(KeyId id, bool sh);
    void handleFormText(const QString &text);
    void handleGridText(const QString &text);
    void insertFieldText(FormData &f, const QString &text, int offset = -1, bool operatorLike = false);
    void insertGridText(GridData &g, const QString &text, bool operatorLike = false);
    void insertInput(const QString &text, int offset = -1, bool operatorLike = false);
    void insertInputKey(KeyId id, bool sh);
    void submitInput(bool approx);
    void submitBase();
    void syncContext();
    void evaluateAt(const QString &expr, bool baseMode);

    // Navigation helpers
    void update() { if (q) q->update(); }
    void restoreInput() { view = View::Input; pressed = KeyId::None; update(); }
    void openHome();
    void openApp(App a);
    void openInputApp(App a);
    void openMenu(const QString &title, std::vector<MenuItemDef> items, std::function<void()> back);
    void openForm(FormData f);
    void openGrid(GridData g);
    void openText(const QString &title, const QStringList &lines, std::function<void()> back);
    void showMessage(const QString &title, const QString &message, std::function<void()> back);
    void showErrorText(const QString &title, const QString &message, std::function<void()> back);
    QString fmt(long double value, bool decimal = true) const;
    QString fmtComplex(const Complex &c) const;
    Complex parseComplexField(const QString &text, bool *ok) const;

    // Menus and apps
    void openSettings(std::function<void()> back);
    void openCalcSettings(std::function<void()> back);
    void openNumberFormat(std::function<void()> back);
    void openSystemSettings(std::function<void()> back);
    void openResetMenu(std::function<void()> back);
    void openStartGuide(std::function<void()> back);
    void openCatalog(std::function<void()> back);
    void openCatalogGroup(const QString &group, std::function<void()> back);
    void openTools();
    void openInputTools(std::function<void()> back);
    void openVariables(std::function<void()> back, bool allowInsert = true);
    void openVariableAction(QChar name, std::function<void()> back, bool allowInsert);
    void openFunctionMenu(std::function<void()> back);
    void openFormatMenu();
    void openBaseMenu(std::function<void()> back);
    void openHistory(std::function<void()> back);
    void resetSettings();
    void clearMemory();

    void openStatsMenu();
    void startStats(bool twoVar);
    void openStatsResults(bool twoVar);
    void openRegressionMenu();
    void openRegression(const QString &kind);
    void openStatsTools();
    void clearStatsData();
    bool collectStats(std::vector<std::pair<long double, long double>> &xy,
                      std::vector<long double> &freq, QString &error) const;

    void openDistribution();
    void openDistributionForm(const QString &kind);

    void openTableForm();
    bool submitTable(FormData &f);
    void openSpreadsheet();
    void openSpreadsheetTools();
    QString evaluateCell(const GridData &g, int row, int col, QSet<int> &visiting) const;
    QString cellDisplay(const GridData &g, int row, int col) const;

    void openEquationMenu();
    void openSimultaneous(int n);
    void openPoly(int degree);
    void openGeneralSolver();
    void openInequalityMenu();
    void openInequalityDegree(int degree);
    void openInequalityRelation(int degree, int relation);

    void openMatrixMenu();
    void openMatrixEdit(int index, int rows = 0, int cols = 0);
    void openMatrixDimensions(int index);
    void openMatrixOps();
    void openMatrixBinary(const QString &op);
    void openMatrixUnary(const QString &op);
    void openMatrixIdentity();
    void showMatrix(const QString &title, const Matrix &m, std::function<void()> back);
    void matrixOpForm(const QString &op, std::function<void()> back);

    void openVectorMenu();
    void openVectorEdit(int index);
    void openVectorOps();
    void openVectorBinary(const QString &op);
    void showVector(const QString &title, const Vector3 &v, std::function<void()> back);

    void openRatioMenu();
    void openRatioForm(int which);
    void openMathBoxMenu();
    void openMathBoxCircle();
    void openMathBoxLine();

    void resetAll();
};

// ===========================================================================
// Layout and painting
// ===========================================================================

void CasioCalculator::Impl::relayout()
{
    hits.clear();
    const qreal w = q->width();
    const qreal h = q->height();
    bodyRect = QRectF(0, 0, w, h).adjusted(2, 2, -2, -2);
    const qreal pad = 15;
    const qreal lcdH = std::clamp(h * 0.20, 108.0, 152.0);
    lcdRect = QRectF(pad, 16, w - 2 * pad, lcdH);
    lcdInner = lcdRect.adjusted(7, 7, -7, -7);

    const qreal keyTop = lcdRect.bottom() + 12;
    const qreal keyBottom = h - 12;
    const qreal avail = std::max(300.0, keyBottom - keyTop);
    const qreal u = avail / 10.24;
    const qreal innerLeft = 13;
    const qreal innerW = w - 2 * innerLeft;

    auto add = [&](KeyId id, const QRectF &r) { hits.push_back({r, id}); };

    // Top block: 6 columns, 3 rows, with a tall Page rocker in the last column.
    {
        const qreal gap = 5;
        const qreal colW = (innerW - 5 * gap) / 6.0;
        const qreal keyW = colW * 0.84;
        auto cellRect = [&](int col, qreal y, qreal bodyH, qreal widthScale = 0.84) {
            const qreal kw = colW * widthScale;
            const qreal cx = innerLeft + col * (colW + gap) + colW / 2.0;
            return QRectF(cx - kw / 2.0, y, kw, bodyH);
        };
        const qreal bodyH = 1.04 * u - 14;
        const qreal top0 = keyTop + 11;
        const qreal top1 = keyTop + 1.04 * u + 11;
        const qreal top2 = keyTop + 2 * 1.04 * u + 11;
        add(KeyId::On, cellRect(0, top0, bodyH));
        add(KeyId::Home, cellRect(1, top0, bodyH));
        add(KeyId::Up, cellRect(3, top0, bodyH));
        add(KeyId::Settings, cellRect(0, top1, bodyH));
        add(KeyId::Back, cellRect(1, top1, bodyH));
        add(KeyId::Left, cellRect(2, top1, bodyH));
        add(KeyId::Ok, cellRect(3, top1, bodyH));
        add(KeyId::Right, cellRect(4, top1, bodyH));
        add(KeyId::Shift, cellRect(0, top2, bodyH));
        add(KeyId::Variable, cellRect(1, top2, bodyH));
        add(KeyId::Function, cellRect(2, top2, bodyH));
        add(KeyId::Down, cellRect(3, top2, bodyH));
        add(KeyId::Catalog, cellRect(4, top2, bodyH));
        add(KeyId::Tools, cellRect(5, top2, bodyH));

        // Page rocker spans the first two rows in column 5.
        const qreal rockerX = innerLeft + 5 * (colW + gap) + (colW - colW * 0.82) / 2.0;
        const qreal rockerY = keyTop + 2;
        const qreal rockerW = colW * 0.82;
        const qreal rockerH = top1 + bodyH - rockerY - 1;
        const qreal half = rockerH / 2.0;
        add(KeyId::PageUp, QRectF(rockerX, rockerY, rockerW, half - 1));
        add(KeyId::PageDown, QRectF(rockerX, rockerY + half + 1, rockerW, half - 1));
        Q_UNUSED(keyW);
    }

    // Scientific block: 2 rows of 6 keys, with a gold shift legend above each.
    {
        const qreal gap = 5;
        const qreal colW = (innerW - 5 * gap) / 6.0;
        auto sciRect = [&](int col, int row, qreal bodyH) {
            const qreal rowTop = keyTop + (3 + row) * 1.04 * u + row * 0.12 * u;
            const qreal labelH = 1.16 * u - bodyH;
            const qreal kw = colW * 0.88;
            const qreal cx = innerLeft + col * (colW + gap) + colW / 2.0;
            return QRectF(cx - kw / 2.0, rowTop + labelH, kw, bodyH);
        };
        const qreal bodyH = 0.82 * 1.16 * u - 3;
        const KeyId r1[] = {KeyId::X, KeyId::Frac, KeyId::Sqrt, KeyId::Power, KeyId::Square, KeyId::LogBase};
        const KeyId r2[] = {KeyId::Ans, KeyId::Sin, KeyId::Cos, KeyId::Tan, KeyId::LParen, KeyId::RParen};
        for (int c = 0; c < 6; ++c) {
            add(r1[c], sciRect(c, 0, bodyH));
            add(r2[c], sciRect(c, 1, bodyH));
        }
    }

    // Numeric + operators block: 4 rows of 5 keys.
    {
        const qreal gap = 6;
        const qreal colW = (innerW - 4 * gap) / 5.0;
        auto numRect = [&](int col, int row, qreal bodyH) {
            const qreal rowTop = keyTop + 3.12 * u + 2 * 1.16 * u + row * 1.20 * u;
            const qreal kw = colW * 0.92;
            const qreal cx = innerLeft + col * (colW + gap) + colW / 2.0;
            return QRectF(cx - kw / 2.0, rowTop + 10, kw, bodyH);
        };
        const qreal bodyH = 1.20 * u - 14;
        const KeyId rows[4][5] = {
            {KeyId::K7, KeyId::K8, KeyId::K9, KeyId::Del, KeyId::Ac},
            {KeyId::K4, KeyId::K5, KeyId::K6, KeyId::Mul, KeyId::Div},
            {KeyId::K1, KeyId::K2, KeyId::K3, KeyId::Add, KeyId::Sub},
            {KeyId::K0, KeyId::Dot, KeyId::Exp10, KeyId::Format, KeyId::Exe}
        };
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 5; ++c)
                add(rows[r][c], numRect(c, r, bodyH));
    }
}

QString CasioCalculator::Impl::appTitle(App a)
{
    switch (a) {
    case App::Calculate: return QStringLiteral("Berechnung");
    case App::Statistics: return QStringLiteral("Statistik");
    case App::Distribution: return QStringLiteral("Verteilung");
    case App::Spreadsheet: return QStringLiteral("Tabellenk.");
    case App::Table: return QStringLiteral("Wertetab.");
    case App::Equation: return QStringLiteral("Gleichung");
    case App::Inequality: return QStringLiteral("Ungleichung");
    case App::Complex: return QStringLiteral("Komplex");
    case App::BaseN: return QStringLiteral("Basis-N");
    case App::Matrix: return QStringLiteral("Matrix");
    case App::Vector: return QStringLiteral("Vektor");
    case App::Ratio: return QStringLiteral("Verhältnis");
    case App::MathBox: return QStringLiteral("Mathebox");
    }
    return QString();
}

QString CasioCalculator::Impl::primaryGlyph(KeyId id)
{
    switch (id) {
    case KeyId::X: return QStringLiteral("x");
    case KeyId::Frac: return QStringLiteral("□/□");
    case KeyId::Sqrt: return QStringLiteral("√□");
    case KeyId::Power: return QStringLiteral("□^□");
    case KeyId::Square: return QStringLiteral("x²");
    case KeyId::LogBase: return QStringLiteral("log□");
    case KeyId::Ans: return QStringLiteral("Ans");
    case KeyId::Sin: return QStringLiteral("sin");
    case KeyId::Cos: return QStringLiteral("cos");
    case KeyId::Tan: return QStringLiteral("tan");
    case KeyId::LParen: return QStringLiteral("(");
    case KeyId::RParen: return QStringLiteral(")");
    case KeyId::K7: return QStringLiteral("7");
    case KeyId::K8: return QStringLiteral("8");
    case KeyId::K9: return QStringLiteral("9");
    case KeyId::K4: return QStringLiteral("4");
    case KeyId::K5: return QStringLiteral("5");
    case KeyId::K6: return QStringLiteral("6");
    case KeyId::K1: return QStringLiteral("1");
    case KeyId::K2: return QStringLiteral("2");
    case KeyId::K3: return QStringLiteral("3");
    case KeyId::K0: return QStringLiteral("0");
    case KeyId::Dot: return QStringLiteral(".");
    case KeyId::Mul: return QStringLiteral("×");
    case KeyId::Div: return QStringLiteral("÷");
    case KeyId::Add: return QStringLiteral("+");
    case KeyId::Sub: return QStringLiteral("−");
    case KeyId::Exp10: return QStringLiteral("×10^");
    case KeyId::Format: return QStringLiteral("FORMAT");
    case KeyId::Exe: return QStringLiteral("EXE");
    case KeyId::Ac: return QStringLiteral("AC");
    case KeyId::Ok: return QStringLiteral("OK");
    case KeyId::Function: return QStringLiteral("f(x)");
    case KeyId::Del: return QStringLiteral("⌫");
    default: return QString();
    }
}

QString CasioCalculator::Impl::shiftGlyph(KeyId id)
{
    switch (id) {
    case KeyId::X: return QStringLiteral("QR");
    case KeyId::Frac: return QStringLiteral("mixed");
    case KeyId::Sqrt: return QStringLiteral("ⁿ√");
    case KeyId::Power: return QStringLiteral("□⁻¹");
    case KeyId::Square: return QStringLiteral("log");
    case KeyId::LogBase: return QStringLiteral("ln");
    case KeyId::Sin: return QStringLiteral("sin⁻¹");
    case KeyId::Cos: return QStringLiteral("cos⁻¹");
    case KeyId::Tan: return QStringLiteral("tan⁻¹");
    case KeyId::LParen: return QStringLiteral("=");
    case KeyId::RParen: return QStringLiteral(",");
    case KeyId::K7: return QStringLiteral("π");
    case KeyId::K8: return QStringLiteral("e");
    case KeyId::K9: return QStringLiteral("i");
    case KeyId::Del: return QStringLiteral("INS");
    case KeyId::Ac: return QStringLiteral("OFF");
    case KeyId::K4: return QStringLiteral("A");
    case KeyId::K5: return QStringLiteral("B");
    case KeyId::K6: return QStringLiteral("C");
    case KeyId::K1: return QStringLiteral("D");
    case KeyId::K2: return QStringLiteral("E");
    case KeyId::K3: return QStringLiteral("F");
    case KeyId::Add: return QStringLiteral("°′″");
    case KeyId::Sub: return QStringLiteral("(−)");
    case KeyId::K0: return QStringLiteral("x");
    case KeyId::Dot: return QStringLiteral("y");
    case KeyId::Exp10: return QStringLiteral("z");
    case KeyId::Exe: return QStringLiteral("≈");
    default: return QString();
    }
}

QString CasioCalculator::Impl::topLabel(KeyId id)
{
    switch (id) {
    case KeyId::On: return QStringLiteral("ON");
    case KeyId::Home: return QStringLiteral("HOME");
    case KeyId::Settings: return QStringLiteral("SETTINGS");
    case KeyId::Shift: return QStringLiteral("SHIFT");
    case KeyId::Variable: return QStringLiteral("VARIABLE");
    case KeyId::Function: return QStringLiteral("FUNCTION");
    case KeyId::Catalog: return QStringLiteral("CATALOG");
    case KeyId::Tools: return QStringLiteral("TOOLS");
    default: return QString();
    }
}

bool CasioCalculator::Impl::isTopKey(KeyId id)
{
    switch (id) {
    case KeyId::On: case KeyId::Home: case KeyId::Up: case KeyId::Settings: case KeyId::Back:
    case KeyId::Left: case KeyId::Ok: case KeyId::Right: case KeyId::Shift: case KeyId::Variable:
    case KeyId::Function: case KeyId::Down: case KeyId::Catalog: case KeyId::Tools:
    case KeyId::PageUp: case KeyId::PageDown:
        return true;
    default:
        return false;
    }
}

bool CasioCalculator::Impl::isFunctionKey(KeyId id)
{
    return id == KeyId::X || id == KeyId::Frac || id == KeyId::Sqrt || id == KeyId::Power
            || id == KeyId::Square || id == KeyId::LogBase || id == KeyId::Ans
            || id == KeyId::Sin || id == KeyId::Cos || id == KeyId::Tan || id == KeyId::LParen
            || id == KeyId::RParen;
}

// ===========================================================================
// Painting: device, LCD, keys
// ===========================================================================

static QFont uiFont(int px, int weight = QFont::Normal)
{
    QFont f(QStringLiteral("Inter"));
    if (!QFontDatabase::families().contains(QStringLiteral("Inter")))
        f.setFamily(QStringLiteral("DejaVu Sans"));
    f.setPixelSize(px);
    f.setWeight(QFont::Weight(weight));
    f.setHintingPreference(QFont::PreferNoHinting);
    return f;
}

static QFont lcdMonoFont(int px, int weight = QFont::DemiBold)
{
    QFont f(QStringLiteral("DejaVu Sans Mono"));
    f.setPixelSize(px);
    f.setWeight(QFont::Weight(weight));
    f.setHintingPreference(QFont::PreferNoHinting);
    return f;
}

static void drawChevron(QPainter &p, const QPointF &c, qreal size, qreal angleDeg, const QColor &color, qreal width = 2.2)
{
    p.save();
    p.translate(c);
    p.rotate(angleDeg);
    QPen pen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    QPainterPath path;
    path.moveTo(-size * 0.55, -size * 0.35);
    path.lineTo(0, size * 0.30);
    path.lineTo(size * 0.55, -size * 0.35);
    p.drawPath(path);
    p.restore();
}

static void line(QPainter &p, const QPointF &a, const QPointF &b, const QColor &color, qreal width = 2.0)
{
    p.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(a, b);
}

void CasioCalculator::Impl::paintDevice(QPainter &p)
{
    QPainterPath body;
    body.addRoundedRect(bodyRect, 25, 25);
    QLinearGradient g(bodyRect.topLeft(), bodyRect.bottomLeft());
    g.setColorAt(0.0, QColor(45, 50, 59));
    g.setColorAt(0.35, QColor(33, 37, 44));
    g.setColorAt(1.0, QColor(23, 26, 31));
    p.fillPath(body, g);
    p.setPen(QPen(QColor(255, 255, 255, 24), 1));
    p.drawPath(body);
    p.setPen(QPen(QColor(0, 0, 0, 130), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(bodyRect.adjusted(1.5, 1.5, -1.5, -1.5), 24, 24);

    // Recessed LCD bezel.
    const QRectF bezel = lcdRect.adjusted(-5, -5, 5, 5);
    QLinearGradient bg(bezel.topLeft(), bezel.bottomLeft());
    bg.setColorAt(0.0, QColor(14, 16, 19));
    bg.setColorAt(1.0, QColor(26, 29, 34));
    p.setPen(QPen(QColor(255, 255, 255, 22), 1));
    p.setBrush(bg);
    p.drawRoundedRect(bezel, 9, 9);

    // Matte LCD glass.
    QLinearGradient lg(lcdRect.topLeft(), lcdRect.bottomLeft());
    lg.setColorAt(0.0, QColor(211, 220, 208));
    lg.setColorAt(0.5, QColor(203, 213, 200));
    lg.setColorAt(1.0, QColor(190, 201, 187));
    p.setPen(QPen(QColor(93, 104, 94), 1));
    p.setBrush(lg);
    p.drawRoundedRect(lcdRect, 4.5, 4.5);

    // Glass reflection over the top third.
    QPainterPath glass;
    glass.addRoundedRect(lcdRect.adjusted(1, 1, -1, -1), 4, 4);
    p.save();
    p.setClipPath(glass);
    QLinearGradient shine(lcdRect.topLeft(), lcdRect.topLeft() + QPointF(0, lcdRect.height() * 0.48));
    shine.setColorAt(0.0, QColor(255, 255, 255, 46));
    shine.setColorAt(1.0, QColor(255, 255, 255, 0));
    p.fillRect(lcdRect, shine);
    p.restore();
}

void CasioCalculator::Impl::paint(QPainter &p)
{
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    if (hits.empty() || bodyRect.size() != QSizeF(q->size()))
        relayout();
    paintDevice(p);
    p.save();
    QPainterPath clip;
    clip.addRoundedRect(lcdInner, 2.5, 2.5);
    p.setClipPath(clip);
    if (!on) {
        // Powered off: the LCD is blank and slightly darker.
        p.fillRect(lcdInner, QColor(0, 0, 0, 0));
    } else {
        paintScreen(p, lcdInner);
    }
    p.restore();
    paintKeys(p);
}

void CasioCalculator::Impl::paintScreen(QPainter &p, const QRectF &area)
{
    const QColor ink(24, 32, 26);
    if (view == View::Home) {
        paintStatus(p, area, QStringLiteral("HOME"));
        const QRectF content(area.left() + 7, area.top() + 25, area.width() - 14, area.height() - 29);
        paintHome(p, content);
        return;
    }
    if (view == View::Input) {
        QString title = appTitle(app);
        if (app == App::BaseN) {
            const char *names[] = {"", "", "BIN", "", "", "", "", "", "OCT", "", "DEC", "", "", "", "", "", "HEX"};
            title += QStringLiteral("  ·  ") + (base <= 16 ? QString::fromLatin1(names[base]) : QStringLiteral("DEC"));
        }
        paintStatus(p, area, title);
        const QRectF content(area.left() + 8, area.top() + 25, area.width() - 16, area.height() - 29);
        paintInput(p, content);
        return;
    }
    const QString title = (view == View::Menu) ? menu.title
            : (view == View::Form)            ? form.title
            : (view == View::Grid)            ? grid.title
                                              : text.title;
    paintStatus(p, area, title);
    const QRectF content(area.left() + 8, area.top() + 25, area.width() - 16, area.height() - 29);
    if (view == View::Menu)
        paintMenu(p, content);
    else if (view == View::Form)
        paintForm(p, content);
    else if (view == View::Grid)
        paintGrid(p, content);
    else if (view == View::Text)
        paintText(p, content);
    Q_UNUSED(ink);
}

void CasioCalculator::Impl::paintStatus(QPainter &p, const QRectF &area, const QString &title)
{
    const QColor ink(24, 32, 26);
    p.setFont(uiFont(10, QFont::DemiBold));
    p.setPen(ink);
    p.drawText(QRectF(area.left() + 1, area.top(), area.width() * 0.62, 20), Qt::AlignVCenter | Qt::AlignLeft,
               title);
    QString icons;
    if (shift)
        icons += QStringLiteral("S ");
    icons += settings.angle == AngleUnit::Deg ? QStringLiteral("D ") : settings.angle == AngleUnit::Rad ? QStringLiteral("R ") : QStringLiteral("G ");
    if (settings.format == NumberFormat::Fix)
        icons += QStringLiteral("FIX ");
    else if (settings.format == NumberFormat::Sci)
        icons += QStringLiteral("SCI ");
    if (settings.io == InputOutput::MathMath || settings.io == InputOutput::MathDec)
        icons += QStringLiteral("Math ");
    if (settings.decimalPrefix)
        icons += QStringLiteral("E ");
    if (settings.verify)
        icons += QStringLiteral("✓ ");
    p.setFont(lcdMonoFont(8, QFont::Bold));
    p.setPen(QColor(24, 32, 26, 210));
    p.drawText(QRectF(area.left(), area.top(), area.width() - 1, 20), Qt::AlignVCenter | Qt::AlignRight, icons.trimmed());
    p.setPen(QPen(ink, 1));
    p.drawLine(QPointF(area.left(), area.top() + 21.5), QPointF(area.right(), area.top() + 21.5));
}

void CasioCalculator::Impl::paintInput(QPainter &p, const QRectF &area)
{
    const QColor ink(24, 32, 26);
    const QFont ef = lcdMonoFont(15, QFont::DemiBold);
    const QFontMetricsF fm(ef);
    const qreal baseline = area.top() + fm.ascent() + 5;
    const QString shown = input.isEmpty() ? QStringLiteral("0") : input;
    // Scroll the expression horizontally so the cursor is always visible.
    int start = 0;
    auto textFor = [&](int s) { return shown.mid(s); };
    qreal width = fm.horizontalAdvance(textFor(start));
    while (width > area.width() - 6 && start < shown.size() - 1) {
        if (cursor > start && cursor < shown.size()) {
            // Keep the cursor in view when editing in the middle.
            const qreal cursorX = fm.horizontalAdvance(textFor(start)) - fm.horizontalAdvance(shown.mid(cursor));
            if (cursorX > area.width() - 16)
                ++start;
            else
                break;
        } else {
            ++start;
        }
        width = fm.horizontalAdvance(textFor(start));
    }
    const QString visible = textFor(start);
    p.setFont(ef);
    p.setPen(input.isEmpty() ? QColor(24, 32, 26, 85) : ink);
    p.drawText(QPointF(area.left() + 2, baseline), visible);
    if (!hasResult && on) {
        const int shownCursor = std::clamp(cursor, 0, int(shown.size()));
        const int relCursor = std::max(0, shownCursor - start);
        const qreal cx = area.left() + 2 + fm.horizontalAdvance(visible.left(relCursor));
        if (insertMode) {
            const qreal cw = fm.horizontalAdvance(QStringLiteral("0")) * 0.86;
            p.fillRect(QRectF(cx, baseline - fm.ascent() + 1, cw, fm.height() + 1), QColor(24, 32, 26, 80));
            p.setPen(ink);
            p.drawText(QPointF(area.left() + 2, baseline), visible);
        } else {
            p.setPen(QPen(ink, 1.8));
            p.drawLine(QPointF(cx, baseline - fm.ascent() + 1), QPointF(cx, baseline + fm.descent()));
        }
    }

    // Result line, fitted to the available width.
    if (!resultLine.isEmpty() && (hasResult || !on == false)) {
        int px = 18;
        QFont rf = lcdMonoFont(px, QFont::DemiBold);
        QFontMetricsF rfm(rf);
        while (rfm.horizontalAdvance(resultLine) > area.width() - 4 && px > 10) {
            --px;
            rf = lcdMonoFont(px, QFont::DemiBold);
            rfm = QFontMetricsF(rf);
        }
        p.setFont(rf);
        p.setPen(ink);
        QString out = resultLine;
        if (rfm.horizontalAdvance(out) > area.width() - 4)
            out = rfm.elidedText(out, Qt::ElideRight, area.width() - 4);
        p.drawText(QRectF(area.left(), area.bottom() - rfm.height() - 2, area.width() - 2, rfm.height()),
                   Qt::AlignRight | Qt::AlignVCenter, out);
    } else if (input.isEmpty() && !hasResult) {
        p.setFont(lcdMonoFont(18, QFont::DemiBold));
        p.setPen(QColor(24, 32, 26, 70));
        p.drawText(QRectF(area.left(), area.bottom() - 26, area.width() - 2, 24),
                   Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("0"));
    }
}

void CasioCalculator::Impl::paintMenu(QPainter &p, const QRectF &area)
{
    const QColor ink(24, 32, 26);
    const int count = int(menu.items.size());
    if (count == 0) {
        p.setFont(uiFont(12));
        p.setPen(QColor(24, 32, 26, 140));
        p.drawText(area, Qt::AlignCenter, QStringLiteral("Keine Einträge"));
        return;
    }
    const qreal rowH = 24;
    const int visibleRows = std::max(1, int(area.height() / rowH));
    if (menu.selected < menu.top)
        menu.top = menu.selected;
    if (menu.selected >= menu.top + visibleRows)
        menu.top = menu.selected - visibleRows + 1;
    menu.top = std::clamp(menu.top, 0, std::max(0, count - visibleRows));
    for (int i = 0; i < visibleRows && menu.top + i < count; ++i) {
        const int idx = menu.top + i;
        const QRectF r(area.left(), area.top() + i * rowH, area.width(), rowH - 1);
        if (idx == menu.selected) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(47, 124, 246, 54));
            p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), 5, 5);
            p.setPen(QColor(24, 32, 26));
        } else {
            p.setPen(ink);
        }
        p.setFont(uiFont(11, idx == menu.selected ? QFont::DemiBold : QFont::Medium));
        const QString detail = menu.items[idx].detail;
        const qreal detailW = detail.isEmpty() ? 0 : std::min(area.width() * 0.45, QFontMetricsF(uiFont(10, QFont::Medium)).horizontalAdvance(detail) + 10);
        p.drawText(r.adjusted(7, 0, -detailW - 5, 0), Qt::AlignVCenter | Qt::AlignLeft,
                   QFontMetricsF(p.font()).elidedText(menu.items[idx].label, Qt::ElideRight, r.width() - detailW - 18));
        if (!detail.isEmpty()) {
            p.setFont(uiFont(10, QFont::Medium));
            p.setPen(QColor(24, 32, 26, 155));
            p.drawText(r.adjusted(4, 0, -7, 0), Qt::AlignVCenter | Qt::AlignRight, detail);
        }
    }
    p.setFont(uiFont(9, QFont::Bold));
    p.setPen(QColor(24, 32, 26, 130));
    if (menu.top > 0)
        p.drawText(QRectF(area.right() - 15, area.top(), 14, 14), Qt::AlignCenter, QStringLiteral("▲"));
    if (menu.top + visibleRows < count)
        p.drawText(QRectF(area.right() - 15, area.bottom() - 14, 14, 14), Qt::AlignCenter, QStringLiteral("▼"));
}

void CasioCalculator::Impl::paintForm(QPainter &p, const QRectF &area)
{
    const QColor ink(24, 32, 26);
    const int count = int(form.fields.size());
    if (count == 0)
        return;
    const qreal errorH = form.error.isEmpty() ? 0 : 26;
    const qreal rowH = std::clamp((area.height() - errorH - 4) / std::max(1, count), 22.0, 34.0);
    const int visibleRows = std::max(1, int((area.height() - errorH) / rowH));
    if (form.selected < form.top)
        form.top = form.selected;
    if (form.selected >= form.top + visibleRows)
        form.top = form.selected - visibleRows + 1;
    form.top = std::clamp(form.top, 0, std::max(0, count - visibleRows));
    for (int i = 0; i < visibleRows && form.top + i < count; ++i) {
        const int idx = form.top + i;
        const FormField &f = form.fields[idx];
        const QRectF r(area.left(), area.top() + i * rowH, area.width(), rowH - 3);
        const bool sel = idx == form.selected;
        const qreal labelW = std::min(r.width() * 0.42, 122.0);
        p.setFont(uiFont(10, QFont::Medium));
        p.setPen(QColor(24, 32, 26, sel ? 235 : 180));
        p.drawText(r.adjusted(2, 0, -r.width() + labelW, 0), Qt::AlignVCenter | Qt::AlignLeft,
                   QFontMetricsF(p.font()).elidedText(f.label, Qt::ElideRight, labelW - 8));
        const QRectF box(r.left() + labelW, r.top(), r.width() - labelW, r.height());
        if (sel) {
            p.setPen(QPen(QColor(24, 32, 26, 185), 1.2));
            p.setBrush(QColor(255, 255, 255, 46));
        } else {
            p.setPen(QPen(QColor(24, 32, 26, 65), 1));
            p.setBrush(QColor(255, 255, 255, 20));
        }
        p.drawRoundedRect(box, 4, 4);
        const QFont vf = uiFont(11, QFont::DemiBold);
        p.setFont(vf);
        p.setPen(f.value.isEmpty() ? QColor(24, 32, 26, 90) : ink);
        const qreal textW = box.width() - 12;
        const QFontMetricsF vfm(vf);
        QString out = f.value.isEmpty() ? QStringLiteral("—") : f.value;
        qreal cursorX = box.left() + 6;
        if (sel && !f.value.isEmpty()) {
            // Keep the cursor visible.
            int st = 0;
            while (st < f.cursor && vfm.horizontalAdvance(f.value.mid(st, f.cursor - st)) > textW - 4)
                ++st;
            out = f.value.mid(st);
            cursorX = box.left() + 6 + vfm.horizontalAdvance(f.value.mid(st, f.cursor - st));
            while (vfm.horizontalAdvance(out) > textW)
                out.chop(1);
        } else {
            out = vfm.elidedText(out, Qt::ElideRight, textW);
        }
        p.drawText(QRectF(box.left() + 6, box.top(), textW, box.height()), Qt::AlignVCenter | Qt::AlignLeft, out);
        if (sel && !f.value.isEmpty()) {
            p.setPen(QPen(ink, 1.5));
            p.drawLine(QPointF(cursorX, box.top() + 5), QPointF(cursorX, box.bottom() - 5));
        }
    }
    if (!form.error.isEmpty()) {
        p.setFont(uiFont(10, QFont::DemiBold));
        p.setPen(QColor(150, 32, 32));
        p.drawText(QRectF(area.left(), area.bottom() - errorH + 2, area.width(), errorH - 2),
                   Qt::AlignVCenter | Qt::AlignLeft, QStringLiteral("! ") + form.error);
    }
}

void CasioCalculator::Impl::paintGrid(QPainter &p, const QRectF &area)
{
    const QColor ink(24, 32, 26);
    const int rowCount = int(grid.cells.size());
    const int cols = int(grid.headers.size());
    if (rowCount == 0 || cols == 0)
        return;
    const qreal headerH = 19;
    const qreal rowLabelW = grid.rowLabels.isEmpty() ? 0 : 21;
    const qreal rowH = std::clamp((area.height() - headerH - 2) / std::max(1, std::min(rowCount, 7)), 18.0, 27.0);
    const int visibleRows = std::max(1, int((area.height() - headerH - 2) / rowH));
    if (grid.selRow < grid.topRow)
        grid.topRow = grid.selRow;
    if (grid.selRow >= grid.topRow + visibleRows)
        grid.topRow = grid.selRow - visibleRows + 1;
    grid.topRow = std::clamp(grid.topRow, 0, std::max(0, rowCount - visibleRows));
    const qreal colW = (area.width() - rowLabelW) / cols;

    p.setFont(uiFont(9, QFont::DemiBold));
    for (int c = 0; c < cols; ++c) {
        const QRectF hr(area.left() + rowLabelW + c * colW, area.top(), colW, headerH);
        p.setPen(QColor(24, 32, 26, 210));
        p.drawText(hr, Qt::AlignCenter, QFontMetricsF(p.font()).elidedText(grid.headers.at(c), Qt::ElideRight, colW - 4));
    }
    p.setPen(QPen(QColor(24, 32, 26, 70), 1));
    p.drawLine(QPointF(area.left(), area.top() + headerH), QPointF(area.right(), area.top() + headerH));

    p.setFont(uiFont(10));
    for (int i = 0; i < visibleRows && grid.topRow + i < rowCount; ++i) {
        const int r = grid.topRow + i;
        const qreal y = area.top() + headerH + 1 + i * rowH;
        if (r == grid.selRow && !grid.readOnly) {
            p.fillRect(QRectF(area.left(), y, area.width(), rowH - 1), QColor(47, 124, 246, 26));
        }
        if (!grid.rowLabels.isEmpty()) {
            p.setFont(uiFont(9, QFont::Medium));
            p.setPen(QColor(24, 32, 26, 150));
            p.drawText(QRectF(area.left(), y, rowLabelW - 2, rowH - 1), Qt::AlignVCenter | Qt::AlignLeft,
                       r < grid.rowLabels.size() ? grid.rowLabels.at(r) : QString::number(r + 1));
        }
        for (int c = 0; c < cols && c < int(grid.cells[r].size()); ++c) {
            const QRectF cr(area.left() + rowLabelW + c * colW, y, colW, rowH - 1);
            const bool sel = r == grid.selRow && c == grid.selCol;
            p.save();
            p.setClipRect(cr.adjusted(1, 0, -1, 0));
            p.setFont(uiFont(sel ? 10 : 10, sel ? QFont::DemiBold : QFont::Normal));
            p.setPen(ink);
            const QString disp = cellDisplay(grid, r, c);
            const QString out = QFontMetricsF(p.font()).elidedText(disp, Qt::ElideRight, colW - 6);
            p.drawText(cr.adjusted(3, 0, -2, 0), Qt::AlignVCenter | Qt::AlignLeft, out);
            p.restore();
            p.setPen(QPen(QColor(24, 32, 26, 38), 1));
            p.drawLine(QPointF(cr.right(), y + 1), QPointF(cr.right(), y + rowH - 2));
            if (sel) {
                p.setPen(QPen(QColor(24, 32, 26, 220), 1.4));
                p.setBrush(Qt::NoBrush);
                p.drawRect(cr.adjusted(0.5, 0.5, -0.5, -1.0));
            }
        }
        p.setPen(QPen(QColor(24, 32, 26, 36), 1));
        p.drawLine(QPointF(area.left(), y + rowH - 1.5), QPointF(area.right(), y + rowH - 1.5));
    }
    p.setFont(uiFont(9, QFont::Bold));
    p.setPen(QColor(24, 32, 26, 120));
    if (grid.topRow > 0)
        p.drawText(QRectF(area.right() - 15, area.top() - 1, 14, 14), Qt::AlignCenter, QStringLiteral("▲"));
    if (grid.topRow + visibleRows < rowCount)
        p.drawText(QRectF(area.right() - 15, area.bottom() - 13, 14, 14), Qt::AlignCenter, QStringLiteral("▼"));
}

void CasioCalculator::Impl::paintText(QPainter &p, const QRectF &area)
{
    const QColor ink(24, 32, 26);
    const QFont f = uiFont(11, QFont::Medium);
    const QFontMetricsF fm(f);
    const qreal rowH = 19;
    const int visible = std::max(1, int(area.height() / rowH));
    text.scroll = std::clamp(text.scroll, 0, std::max(0, int(text.lines.size()) - visible));
    p.setFont(f);
    for (int i = 0; i < visible && text.scroll + i < text.lines.size(); ++i) {
        const QString &s = text.lines.at(text.scroll + i);
        p.setPen((s.startsWith(QStringLiteral("!")) || s.startsWith(QStringLiteral("Fehler")))
                         ? QColor(135, 28, 28)
                         : ink);
        const QRectF r(area.left() + 1, area.top() + i * rowH, area.width() - 4, rowH);
        p.drawText(r, Qt::AlignVCenter | Qt::AlignLeft, fm.elidedText(s, Qt::ElideRight, area.width() - 4));
    }
    p.setFont(uiFont(9, QFont::Bold));
    p.setPen(QColor(24, 32, 26, 120));
    if (text.scroll > 0)
        p.drawText(QRectF(area.right() - 15, area.top() - 1, 14, 14), Qt::AlignCenter, QStringLiteral("▲"));
    if (text.scroll + visible < text.lines.size())
        p.drawText(QRectF(area.right() - 15, area.bottom() - 13, 14, 14), Qt::AlignCenter, QStringLiteral("▼"));
}

void CasioCalculator::Impl::paintHomeIcon(QPainter &p, const QRectF &r, App a, const QColor &ink, bool selected)
{
    Q_UNUSED(selected);
    p.save();
    p.setPen(QPen(ink, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    const QPointF c = r.center();
    const qreal s = std::min(r.width(), r.height());
    auto text = [&](const QString &t, int px, bool bold = true) {
        p.setFont(uiFont(px, bold ? QFont::Bold : QFont::DemiBold));
        p.setPen(ink);
        p.drawText(r, Qt::AlignCenter, t);
    };
    switch (a) {
    case App::Calculate: {
        const QRectF box(c.x() - s * 0.33, c.y() - s * 0.40, s * 0.66, s * 0.80);
        p.drawRoundedRect(box, 2.5, 2.5);
        p.drawLine(QPointF(box.left() + 3, box.top() + box.height() * 0.30), QPointF(box.right() - 3, box.top() + box.height() * 0.30));
        p.setFont(uiFont(int(s * 0.32), QFont::Bold));
        p.drawText(QRectF(box.left(), box.top() + box.height() * 0.27, box.width(), box.height() * 0.70), Qt::AlignCenter, QStringLiteral("+−"));
        break;
    }
    case App::Statistics: {
        const qreal base = c.y() + s * 0.35;
        p.drawLine(QPointF(c.x() - s * 0.38, base), QPointF(c.x() + s * 0.38, base));
        const qreal bw = s * 0.16;
        const qreal xs[] = {-0.26, -0.05, 0.16};
        const qreal hs[] = {0.28, 0.50, 0.38};
        p.setBrush(ink);
        p.setPen(Qt::NoPen);
        for (int i = 0; i < 3; ++i)
            p.drawRoundedRect(QRectF(c.x() + s * xs[i], base - s * hs[i], bw, s * hs[i]), 1.5, 1.5);
        break;
    }
    case App::Distribution: {
        QPainterPath bell;
        bell.moveTo(c.x() - s * 0.40, c.y() + s * 0.28);
        bell.cubicTo(c.x() - s * 0.18, c.y() + s * 0.28, c.x() - s * 0.14, c.y() - s * 0.32, c.x(), c.y() - s * 0.32);
        bell.cubicTo(c.x() + s * 0.14, c.y() - s * 0.32, c.x() + s * 0.18, c.y() + s * 0.28, c.x() + s * 0.40, c.y() + s * 0.28);
        p.drawPath(bell);
        break;
    }
    case App::Spreadsheet: {
        const QRectF box(c.x() - s * 0.34, c.y() - s * 0.32, s * 0.68, s * 0.64);
        p.drawRoundedRect(box, 1.5, 1.5);
        for (int i = 1; i < 3; ++i) {
            p.drawLine(QPointF(box.left() + box.width() * i / 3.0, box.top()), QPointF(box.left() + box.width() * i / 3.0, box.bottom()));
            p.drawLine(QPointF(box.left(), box.top() + box.height() * i / 3.0), QPointF(box.right(), box.top() + box.height() * i / 3.0));
        }
        p.fillRect(QRectF(box.left(), box.top(), box.width(), box.height() / 3.0), QColor(ink.red(), ink.green(), ink.blue(), 45));
        break;
    }
    case App::Table: {
        const QRectF box(c.x() - s * 0.36, c.y() - s * 0.28, s * 0.72, s * 0.56);
        p.drawRoundedRect(box, 1.5, 1.5);
        p.drawLine(QPointF(box.left(), box.top() + box.height() / 3.0), QPointF(box.right(), box.top() + box.height() / 3.0));
        p.drawLine(QPointF(box.center().x(), box.top()), QPointF(box.center().x(), box.bottom()));
        p.setFont(uiFont(int(s * 0.20), QFont::DemiBold));
        p.drawText(QRectF(box.left(), box.top(), box.width() / 2, box.height() / 3.0), Qt::AlignCenter, QStringLiteral("x"));
        p.drawText(QRectF(box.center().x(), box.top(), box.width() / 2, box.height() / 3.0), Qt::AlignCenter, QStringLiteral("f"));
        break;
    }
    case App::Equation:
        text(QStringLiteral("x="), int(s * 0.48));
        break;
    case App::Inequality:
        text(QStringLiteral("x>0"), int(s * 0.40));
        break;
    case App::Complex:
        p.setFont(uiFont(int(s * 0.56), QFont::Bold));
        p.setPen(ink);
        p.drawText(r, Qt::AlignCenter, QStringLiteral("i"));
        break;
    case App::BaseN: {
        p.setFont(uiFont(int(s * 0.33), QFont::Bold));
        p.setPen(ink);
        p.drawText(QRectF(r.left(), r.center().y() - s * 0.34, r.width(), s * 0.42), Qt::AlignCenter, QStringLiteral("10"));
        p.setFont(uiFont(int(s * 0.23), QFont::DemiBold));
        p.drawText(QRectF(r.left(), r.center().y() + s * 0.02, r.width(), s * 0.34), Qt::AlignCenter, QStringLiteral("BIN"));
        break;
    }
    case App::Matrix: {
        const qreal w = s * 0.22, h = s * 0.62;
        const qreal lx = c.x() - s * 0.30, rx = c.x() + s * 0.30;
        line(p, {lx + w, c.y() - h / 2}, {lx, c.y() - h / 2}, ink, 1.7);
        line(p, {lx, c.y() - h / 2}, {lx, c.y() + h / 2}, ink, 1.7);
        line(p, {lx, c.y() + h / 2}, {lx + w, c.y() + h / 2}, ink, 1.7);
        line(p, {rx - w, c.y() - h / 2}, {rx, c.y() - h / 2}, ink, 1.7);
        line(p, {rx, c.y() - h / 2}, {rx, c.y() + h / 2}, ink, 1.7);
        line(p, {rx - w, c.y() + h / 2}, {rx, c.y() + h / 2}, ink, 1.7);
        p.setBrush(ink);
        p.setPen(Qt::NoPen);
        for (int rr = -1; rr <= 1; ++rr)
            for (int cc = -1; cc <= 1; ++cc)
                p.drawEllipse(QPointF(c.x() + cc * s * 0.15, c.y() + rr * s * 0.17), 1.2, 1.2);
        break;
    }
    case App::Vector: {
        line(p, {c.x() - s * 0.32, c.y() + s * 0.28}, {c.x() + s * 0.26, c.y() - s * 0.26}, ink, 2.0);
        line(p, {c.x() + s * 0.26, c.y() - s * 0.26}, {c.x() + s * 0.06, c.y() - s * 0.26}, ink, 2.0);
        line(p, {c.x() + s * 0.26, c.y() - s * 0.26}, {c.x() + s * 0.26, c.y() - s * 0.06}, ink, 2.0);
        p.setBrush(ink);
        p.drawEllipse(QPointF(c.x() - s * 0.32, c.y() + s * 0.28), 1.8, 1.8);
        break;
    }
    case App::Ratio:
        text(QStringLiteral("a:b"), int(s * 0.36));
        break;
    case App::MathBox: {
        const QRectF box(c.x() - s * 0.32, c.y() - s * 0.32, s * 0.64, s * 0.64);
        p.drawRoundedRect(box, 4, 4);
        p.setBrush(ink);
        p.setPen(Qt::NoPen);
        for (int rr = 0; rr < 3; ++rr)
            for (int cc = 0; cc < 3; ++cc) {
                if ((rr == 0 || rr == 2) && cc == 1)
                    continue;
                if (rr == 1 && cc != 1)
                    continue;
                p.drawEllipse(QPointF(box.left() + box.width() * (cc + 0.5) / 3.0, box.top() + box.height() * (rr + 0.5) / 3.0), 1.5, 1.5);
            }
        break;
    }
    }
    p.restore();
}

void CasioCalculator::Impl::paintHome(QPainter &p, const QRectF &area)
{
    static const App apps[] = {App::Calculate, App::Statistics, App::Distribution, App::Spreadsheet, App::Table,
                               App::Equation, App::Inequality, App::Complex, App::BaseN, App::Matrix,
                               App::Vector, App::Ratio, App::MathBox};
    static const char *shortNames[] = {"Berechnung", "Statistik", "Verteilung", "Tabellenk.", "Wertetab.",
                                       "Gleichung", "Ungleichung", "Komplex", "Basis-N", "Matrix",
                                       "Vektor", "Verhältnis", "Mathebox"};
    const int cols = 5, rows = 3;
    const qreal cw = area.width() / cols;
    const qreal ch = area.height() / rows;
    const QColor ink(24, 32, 26);
    for (int i = 0; i < 13; ++i) {
        const int r = i / cols, c = i % cols;
        const QRectF cell(area.left() + c * cw + 2, area.top() + r * ch + 2, cw - 4, ch - 4);
        const bool sel = i == homeSel;
        if (sel) {
            p.setPen(QPen(QColor(47, 124, 246, 190), 1.2));
            p.setBrush(QColor(47, 124, 246, 38));
            p.drawRoundedRect(cell, 6, 6);
        }
        const qreal iconS = std::min(cell.width() * 0.54, cell.height() * 0.58);
        const QRectF iconRect(cell.center().x() - iconS / 2, cell.top() + 2, iconS, iconS);
        paintHomeIcon(p, iconRect.adjusted(1, 1, -1, -1), apps[i], sel ? QColor(21, 86, 196) : ink, sel);
        p.setFont(uiFont(8, sel ? QFont::DemiBold : QFont::Medium));
        p.setPen(sel ? QColor(17, 69, 163) : ink);
        p.drawText(QRectF(cell.left(), iconRect.bottom() + 1, cell.width(), cell.bottom() - iconRect.bottom() - 1),
                   Qt::AlignHCenter | Qt::AlignVCenter,
                   QFontMetricsF(p.font()).elidedText(QString::fromUtf8(shortNames[i]), Qt::ElideRight, cell.width() - 2));
    }
}

void CasioCalculator::Impl::paintKeys(QPainter &p)
{
    const QColor gold(216, 183, 112);
    for (const Hit &hit : hits) {
        // Secondary SHIFT legend above key.
        const QString sh = shiftGlyph(hit.id);
        if (!sh.isEmpty() && !isTopKey(hit.id)) {
            p.setFont(uiFont(8, QFont::DemiBold));
            p.setPen(QColor(gold.red(), gold.green(), gold.blue(), 235));
            p.drawText(QRectF(hit.rect.left() - 6, hit.rect.top() - 10.5, hit.rect.width() + 12, 10),
                       Qt::AlignHCenter | Qt::AlignBottom, sh);
        }
        // Function label printed above the top action keys.
        const QString tl = topLabel(hit.id);
        if (!tl.isEmpty()) {
            p.setFont(uiFont(7, QFont::Bold));
            p.setPen(hit.id == KeyId::Shift ? QColor(gold) : QColor(236, 240, 246, 235));
            p.drawText(QRectF(hit.rect.left() - 8, hit.rect.top() - 11.5, hit.rect.width() + 16, 10.5),
                       Qt::AlignHCenter | Qt::AlignBottom, tl);
        }
        paintKey(p, hit, hit.rect);
    }
}

void CasioCalculator::Impl::paintKey(QPainter &p, const Hit &hit, const QRectF &visual)
{
    const KeyId id = hit.id;
    const bool top = isTopKey(id);
    const bool func = isFunctionKey(id);
    const bool isShift = id == KeyId::Shift;
    const bool isNum = !top && !func;
    const bool press = pressed == id;
    const bool hov = hovered == id;
    const qreal radius = std::min(visual.width(), visual.height()) * (isNum ? 0.44 : 0.47);

    QColor c1, c2, border(8, 10, 13, 190), ink(246, 248, 252);
    if (isShift) {
        c1 = QColor(231, 211, 157);
        c2 = QColor(181, 150, 81);
        ink = QColor(255, 252, 240);
    } else if (top) {
        c1 = QColor(57, 64, 75);
        c2 = QColor(31, 35, 42);
    } else if (func) {
        c1 = QColor(105, 116, 131);
        c2 = QColor(63, 72, 84);
    } else {
        c1 = QColor(99, 110, 125);
        c2 = QColor(56, 64, 75);
    }
    if (press) {
        c1 = c1.darker(128);
        c2 = c2.darker(128);
    } else if (hov && q->isEnabled()) {
        c1 = c1.lighter(115);
        c2 = c2.lighter(113);
    }
    QPainterPath shadow;
    shadow.addRoundedRect(visual.translated(0, 1.6), radius, radius);
    p.fillPath(shadow, QColor(0, 0, 0, 80));
    QLinearGradient g(visual.topLeft(), visual.bottomLeft());
    g.setColorAt(0.0, c1);
    g.setColorAt(0.55, c1.darker(108));
    g.setColorAt(1.0, c2);
    QPainterPath path;
    path.addRoundedRect(visual, radius, radius);
    p.fillPath(path, g);
    p.setPen(QPen(border, 1));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
    p.setPen(QPen(QColor(255, 255, 255, press ? 16 : 42), 1));
    p.drawLine(QPointF(visual.left() + radius * 0.65, visual.top() + 2.0),
               QPointF(visual.right() - radius * 0.65, visual.top() + 2.0));

    const QPointF c = visual.center();
    const qreal s = std::min(visual.width(), visual.height());
    auto drawTextGlyph = [&](const QString &t, int px, bool useMono = false) {
        p.setFont(useMono ? lcdMonoFont(px, QFont::DemiBold) : uiFont(px, QFont::DemiBold));
        p.setPen(ink);
        p.drawText(visual.adjusted(1, 0, -1, 0), Qt::AlignCenter, t);
    };
    // A clean outlined placeholder box, drawn as a shape instead of a font glyph
    // (the box character in some fonts looks crooked).
    auto drawBox = [&](qreal x, qreal y, qreal size) {
        p.setPen(QPen(ink, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(x, y, size, size), size * 0.18, size * 0.18);
    };

    switch (id) {
    case KeyId::On: {
        // Power symbol: an open ring with the gap at the top and the stem in it.
        p.setPen(QPen(ink, 1.9, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(QRectF(c.x() - s * 0.21, c.y() - s * 0.20, s * 0.42, s * 0.42), 130 * 16, 280 * 16);
        p.drawLine(QPointF(c.x(), c.y() - s * 0.30), QPointF(c.x(), c.y() - s * 0.02));
        break;
    }
    case KeyId::Home: {
        p.setPen(QPen(ink, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        QPainterPath house;
        house.moveTo(c.x() - s * 0.28, c.y() - s * 0.02);
        house.lineTo(c.x(), c.y() - s * 0.27);
        house.lineTo(c.x() + s * 0.28, c.y() - s * 0.02);
        house.lineTo(c.x() + s * 0.22, c.y() - s * 0.02);
        house.lineTo(c.x() + s * 0.22, c.y() + s * 0.24);
        house.lineTo(c.x() - s * 0.22, c.y() + s * 0.24);
        house.lineTo(c.x() - s * 0.22, c.y() - s * 0.02);
        p.drawPath(house);
        break;
    }
    case KeyId::Settings: {
        for (int i = -1; i <= 1; ++i) {
            const qreal y = c.y() + i * s * 0.18;
            line(p, {c.x() - s * 0.29, y}, {c.x() + s * 0.29, y}, ink, 1.8);
            const qreal kx = c.x() + (i == 0 ? -0.12 : i < 0 ? 0.12 : -0.04) * s;
            p.setPen(Qt::NoPen);
            p.setBrush(ink);
            p.drawEllipse(QPointF(kx, y), s * 0.065, s * 0.065);
        }
        break;
    }
    case KeyId::Back: {
        p.setPen(QPen(ink, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        QPainterPath a;
        a.moveTo(c.x() + s * 0.18, c.y() - s * 0.22);
        a.lineTo(c.x() - s * 0.10, c.y() - s * 0.22);
        a.cubicTo(c.x() - s * 0.45, c.y() - s * 0.22, c.x() - s * 0.45, c.y() + s * 0.26, c.x() - s * 0.10, c.y() + s * 0.26);
        a.lineTo(c.x() + s * 0.24, c.y() + s * 0.26);
        p.drawPath(a);
        line(p, {c.x() - s * 0.10, c.y() - s * 0.22}, {c.x() + s * 0.08, c.y() - s * 0.39}, ink, 1.8);
        line(p, {c.x() - s * 0.10, c.y() - s * 0.22}, {c.x() + s * 0.08, c.y() - s * 0.05}, ink, 1.8);
        break;
    }
    case KeyId::Variable: {
        const QRectF box(c.x() - s * 0.24, c.y() - s * 0.25, s * 0.48, s * 0.44);
        p.setPen(QPen(ink, 1.6));
        p.drawRoundedRect(box, 2.5, 2.5);
        p.setFont(uiFont(int(s * 0.30), QFont::Bold));
        p.setPen(ink);
        p.drawText(box, Qt::AlignCenter, QStringLiteral("x"));
        line(p, {box.left() - s * 0.30, c.y() + s * 0.27}, {box.left() - s * 0.08, c.y() + s * 0.27}, QColor(ink.red(), ink.green(), ink.blue(), 190), 1.4);
        line(p, {box.right() + s * 0.08, c.y() + s * 0.27}, {box.right() + s * 0.30, c.y() + s * 0.27}, QColor(ink.red(), ink.green(), ink.blue(), 190), 1.4);
        break;
    }
    case KeyId::Function:
        drawTextGlyph(QStringLiteral("f(x)"), int(s * 0.38));
        break;
    case KeyId::Catalog: {
        p.setPen(QPen(ink, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        QPainterPath book;
        book.moveTo(c.x(), c.y() - s * 0.18);
        book.cubicTo(c.x() - s * 0.12, c.y() - s * 0.28, c.x() - s * 0.28, c.y() - s * 0.25, c.x() - s * 0.33, c.y() - s * 0.20);
        book.lineTo(c.x() - s * 0.33, c.y() + s * 0.20);
        book.cubicTo(c.x() - s * 0.26, c.y() + s * 0.16, c.x() - s * 0.10, c.y() + s * 0.17, c.x(), c.y() + s * 0.26);
        book.cubicTo(c.x() + s * 0.10, c.y() + s * 0.17, c.x() + s * 0.26, c.y() + s * 0.16, c.x() + s * 0.33, c.y() + s * 0.20);
        book.lineTo(c.x() + s * 0.33, c.y() - s * 0.20);
        book.cubicTo(c.x() + s * 0.28, c.y() - s * 0.25, c.x() + s * 0.12, c.y() - s * 0.28, c.x(), c.y() - s * 0.18);
        book.moveTo(c.x(), c.y() - s * 0.18);
        book.lineTo(c.x(), c.y() + s * 0.26);
        p.drawPath(book);
        break;
    }
    case KeyId::Tools:
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        for (int i = -1; i <= 1; ++i)
            p.drawEllipse(QPointF(c.x() + i * s * 0.20, c.y()), s * 0.055, s * 0.055);
        break;
    case KeyId::Up:
        drawChevron(p, c, s * 0.55, 180, ink);
        break;
    case KeyId::Down:
        drawChevron(p, c, s * 0.55, 0, ink);
        break;
    case KeyId::Left:
        drawChevron(p, c, s * 0.55, 90, ink);
        break;
    case KeyId::Right:
        drawChevron(p, c, s * 0.55, -90, ink);
        break;
    case KeyId::Ok:
        drawTextGlyph(QStringLiteral("OK"), int(s * 0.34));
        break;
    case KeyId::PageUp:
        drawChevron(p, c + QPointF(0, -s * 0.08), s * 0.40, 180, ink, 2);
        drawChevron(p, c + QPointF(0, s * 0.17), s * 0.40, 180, ink, 2);
        break;
    case KeyId::PageDown:
        drawChevron(p, c + QPointF(0, -s * 0.17), s * 0.40, 0, ink, 2);
        drawChevron(p, c + QPointF(0, s * 0.08), s * 0.40, 0, ink, 2);
        break;
    case KeyId::Shift: {
        QPainterPath arrow;
        arrow.moveTo(c.x(), c.y() - s * 0.27);
        arrow.lineTo(c.x() + s * 0.26, c.y() + s * 0.01);
        arrow.lineTo(c.x() + s * 0.12, c.y() + s * 0.01);
        arrow.lineTo(c.x() + s * 0.12, c.y() + s * 0.25);
        arrow.lineTo(c.x() - s * 0.12, c.y() + s * 0.25);
        arrow.lineTo(c.x() - s * 0.12, c.y() + s * 0.01);
        arrow.lineTo(c.x() - s * 0.26, c.y() + s * 0.01);
        arrow.closeSubpath();
        p.setPen(QPen(ink, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(arrow);
        break;
    }
    case KeyId::Del: {
        p.setPen(QPen(ink, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        QPainterPath tag;
        tag.moveTo(c.x() - s * 0.30, c.y());
        tag.lineTo(c.x() - s * 0.16, c.y() - s * 0.20);
        tag.lineTo(c.x() + s * 0.28, c.y() - s * 0.20);
        tag.lineTo(c.x() + s * 0.28, c.y() + s * 0.20);
        tag.lineTo(c.x() - s * 0.16, c.y() + s * 0.20);
        tag.closeSubpath();
        p.drawPath(tag);
        p.drawLine(QPointF(c.x() - s * 0.03, c.y() - s * 0.08), QPointF(c.x() + s * 0.14, c.y() + s * 0.09));
        p.drawLine(QPointF(c.x() + s * 0.14, c.y() - s * 0.08), QPointF(c.x() - s * 0.03, c.y() + s * 0.09));
        break;
    }
    case KeyId::Frac: {
        p.setPen(QPen(ink, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawRoundedRect(QRectF(c.x() - s * 0.14, c.y() - s * 0.26, s * 0.28, s * 0.17), 1.5, 1.5);
        p.drawRoundedRect(QRectF(c.x() - s * 0.14, c.y() + s * 0.09, s * 0.28, s * 0.17), 1.5, 1.5);
        p.drawLine(QPointF(c.x() - s * 0.30, c.y()), QPointF(c.x() + s * 0.30, c.y()));
        break;
    }
    case KeyId::Sqrt: {
        p.setPen(QPen(ink, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        QPainterPath radical;
        radical.moveTo(c.x() - s * 0.38, c.y() + s * 0.04);
        radical.lineTo(c.x() - s * 0.28, c.y() - s * 0.02);
        radical.lineTo(c.x() - s * 0.17, c.y() + s * 0.26);
        radical.lineTo(c.x() - s * 0.02, c.y() - s * 0.22);
        radical.lineTo(c.x() + s * 0.12, c.y() - s * 0.22);
        p.drawPath(radical);
        drawBox(c.x() + 0.06 * s, c.y() - 0.17 * s, 0.28 * s);
        break;
    }
    case KeyId::Power: {
        p.setFont(uiFont(std::max(9, int(s * 0.34)), QFont::DemiBold));
        p.setPen(ink);
        p.drawText(QRectF(c.x() - s * 0.36, c.y() - s * 0.24, s * 0.42, s * 0.48), Qt::AlignCenter,
                   QStringLiteral("x"));
        drawBox(c.x() + 0.02 * s, c.y() - 0.30 * s, 0.22 * s);
        break;
    }
    case KeyId::LogBase: {
        p.setFont(uiFont(std::max(8, int(s * 0.26)), QFont::DemiBold));
        p.setPen(ink);
        p.drawText(QRectF(c.x() - s * 0.42, c.y() - s * 0.22, s * 0.62, s * 0.44), Qt::AlignCenter,
                   QStringLiteral("log"));
        drawBox(c.x() + 0.22 * s, c.y() - 0.20 * s, 0.20 * s);
        break;
    }
    case KeyId::Exp10: {
        p.setFont(uiFont(std::max(8, int(s * 0.26)), QFont::DemiBold));
        p.setPen(ink);
        p.drawText(QRectF(c.x() - s * 0.44, c.y() - s * 0.22, s * 0.70, s * 0.44), Qt::AlignCenter,
                   QStringLiteral("×10"));
        drawBox(c.x() + 0.26 * s, c.y() - 0.26 * s, 0.19 * s);
        break;
    }
    case KeyId::Format:
        drawTextGlyph(QStringLiteral("FORMAT"), std::max(8, int(s * 0.23)));
        break;
    default: {
        const QString t = primaryGlyph(id);
        if (!t.isEmpty()) {
            int px = int(s * (isNum ? 0.44 : 0.36));
            if (t.size() >= 3 && !(t == QStringLiteral("Ans")))
                px = int(s * 0.28);
            if (t == QStringLiteral("Ans"))
                px = int(s * 0.32);
            if (t == QStringLiteral("×") || t == QStringLiteral("÷") || t == QStringLiteral("+") || t == QStringLiteral("−"))
                px = int(s * 0.50);
            drawTextGlyph(t, std::max(9, px), true);
        }
        break;
    }
    }
}

// ===========================================================================
// Widget wrapper
// ===========================================================================

CasioCalculator::CasioCalculator(QWidget *parent)
    : QWidget(parent)
    , d(std::make_unique<Impl>(this))
{
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setMinimumSize(360, 660);
    d->openHome();
}

CasioCalculator::~CasioCalculator() = default;

QSize CasioCalculator::sizeHint() const
{
    return QSize(408, 760);
}

QSize CasioCalculator::minimumSizeHint() const
{
    return QSize(360, 660);
}

void CasioCalculator::resetToHome()
{
    d->openHome();
    update();
}

void CasioCalculator::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    d->paint(p);
}

void CasioCalculator::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    d->relayout();
}

void CasioCalculator::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        setFocus();
        d->pressAt(event->position());
    }
    event->accept();
}

void CasioCalculator::mouseReleaseEvent(QMouseEvent *event)
{
    d->release();
    event->accept();
}

void CasioCalculator::mouseMoveEvent(QMouseEvent *event)
{
    d->hoverAt(event->position());
}

bool CasioCalculator::focusNextPrevChild(bool)
{
    return false;
}

void CasioCalculator::keyPressEvent(QKeyEvent *event)
{
    const int key = event->key();
    switch (key) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
        d->handleKey(KeyId::Exe);
        return;
    case Qt::Key_Escape:
        d->handleKey(KeyId::Ac);
        return;
    case Qt::Key_Backspace:
        d->handleKey(KeyId::Del);
        return;
    case Qt::Key_Delete:
        d->handleKey(KeyId::Del);
        return;
    case Qt::Key_Left:
        d->handleKey(KeyId::Left);
        return;
    case Qt::Key_Right:
        d->handleKey(KeyId::Right);
        return;
    case Qt::Key_Up:
        d->handleKey(KeyId::Up);
        return;
    case Qt::Key_Down:
        d->handleKey(KeyId::Down);
        return;
    case Qt::Key_PageUp:
        d->handleKey(KeyId::PageUp);
        return;
    case Qt::Key_PageDown:
        d->handleKey(KeyId::PageDown);
        return;
    case Qt::Key_Home:
        d->handleKey(KeyId::Home);
        return;
    case Qt::Key_Tab:
        d->handleKey(KeyId::Right);
        return;
    case Qt::Key_F1:
        d->handleKey(KeyId::Catalog);
        return;
    case Qt::Key_F2:
        d->handleKey(KeyId::Tools);
        return;
    case Qt::Key_F3:
        d->handleKey(KeyId::Settings);
        return;
    case Qt::Key_F4:
        d->handleKey(KeyId::Variable);
        return;
    case Qt::Key_F5:
        d->handleKey(KeyId::Function);
        return;
    case Qt::Key_F6:
        d->handleKey(KeyId::Format);
        return;
    default:
        break;
    }
    const QString t = event->text();
    if (!t.isEmpty() && t.at(0).unicode() >= 0x20 && t.at(0).unicode() != 0x7f) {
        d->handleText(t);
        return;
    }
    QWidget::keyPressEvent(event);
}

// ===========================================================================
// Core interaction and navigation
// ===========================================================================

struct KeyInsert
{
    QString text;
    int offset = -1;
    bool isOp = false;
    QString message;
};

static KeyInsert mapKey(KeyId id, bool sh, bool baseMode)
{
    KeyInsert k;
    auto text = [&](const QString &t, int off = -1, bool op = false) {
        KeyInsert r;
        r.text = t;
        r.offset = off;
        r.isOp = op;
        return r;
    };
    if (sh) {
        switch (id) {
        case KeyId::X: k.message = QStringLiteral("QR-Code nicht verfügbar"); return k;
        case KeyId::Frac: k.message = QStringLiteral("Gemischter Bruch über FORMAT"); return k;
        case KeyId::Sqrt: return text(QStringLiteral("nroot(,)"), 6);
        case KeyId::Power: return text(QStringLiteral("⁻¹"));
        case KeyId::Square: return text(QStringLiteral("log("));
        case KeyId::LogBase: return text(QStringLiteral("ln("));
        case KeyId::Sin: return text(QStringLiteral("asin("));
        case KeyId::Cos: return text(QStringLiteral("acos("));
        case KeyId::Tan: return text(QStringLiteral("atan("));
        case KeyId::LParen: return text(QStringLiteral("="));
        case KeyId::RParen: return text(QStringLiteral(","));
        case KeyId::K4: return baseMode ? text(QStringLiteral("A")) : text(QStringLiteral("A"));
        case KeyId::K5: return text(QStringLiteral("B"));
        case KeyId::K6: return text(QStringLiteral("C"));
        case KeyId::K1: return text(QStringLiteral("D"));
        case KeyId::K2: return text(QStringLiteral("E"));
        case KeyId::K3: return text(QStringLiteral("F"));
        case KeyId::K7: return baseMode ? k : text(QStringLiteral("π"));
        case KeyId::K8: return baseMode ? k : text(QStringLiteral("e"));
        case KeyId::K9: return baseMode ? k : text(QStringLiteral("i"));
        case KeyId::K0: return baseMode ? k : text(QStringLiteral("x"));
        case KeyId::Dot: return baseMode ? k : text(QStringLiteral("y"));
        case KeyId::Exp10: return baseMode ? k : text(QStringLiteral("z"));
        case KeyId::Add: return text(QStringLiteral("°"));
        case KeyId::Sub: return text(QStringLiteral("−"), -1, true);
        default: return k;
        }
    }
    switch (id) {
    case KeyId::X: return baseMode ? k : text(QStringLiteral("x"));
    case KeyId::Frac: return text(QStringLiteral("()/()"), 1);
    case KeyId::Sqrt: return text(QStringLiteral("√()"), 2);
    case KeyId::Power: return text(QStringLiteral("^()"), 2);
    case KeyId::Square: return text(QStringLiteral("²"));
    case KeyId::LogBase: return text(QStringLiteral("log(,)"), 4);
    case KeyId::Ans: return text(QStringLiteral("Ans"));
    case KeyId::Sin: return text(QStringLiteral("sin("));
    case KeyId::Cos: return text(QStringLiteral("cos("));
    case KeyId::Tan: return text(QStringLiteral("tan("));
    case KeyId::LParen: return text(QStringLiteral("("));
    case KeyId::RParen: return text(QStringLiteral(")"));
    case KeyId::K7: return text(QStringLiteral("7"));
    case KeyId::K8: return text(QStringLiteral("8"));
    case KeyId::K9: return text(QStringLiteral("9"));
    case KeyId::K4: return text(QStringLiteral("4"));
    case KeyId::K5: return text(QStringLiteral("5"));
    case KeyId::K6: return text(QStringLiteral("6"));
    case KeyId::K1: return text(QStringLiteral("1"));
    case KeyId::K2: return text(QStringLiteral("2"));
    case KeyId::K3: return text(QStringLiteral("3"));
    case KeyId::K0: return text(QStringLiteral("0"));
    case KeyId::Dot: return text(QStringLiteral("."));
    case KeyId::Exp10: return text(QStringLiteral("×10^"));
    case KeyId::Mul: return text(QStringLiteral("×"), -1, true);
    case KeyId::Div: return text(QStringLiteral("÷"), -1, true);
    case KeyId::Add: return text(QStringLiteral("+"), -1, true);
    case KeyId::Sub: return text(QStringLiteral("−"), -1, true);
    default: return k;
    }
}

CasioCalculator::Impl::Impl(CasioCalculator *owner)
    : q(owner)
{
    ectx.angle = AngleUnit::Deg;
    ectx.allowComplex = true;
    base = 10;
}

void CasioCalculator::Impl::pressAt(const QPointF &pt)
{
    if (hits.empty() || bodyRect.size() != QSizeF(q->size()))
        relayout();
    for (const Hit &h : hits) {
        if (h.rect.contains(pt)) {
            pressed = h.id;
            hovered = h.id;
            handleKey(h.id);
            update();
            return;
        }
    }
}

void CasioCalculator::Impl::release()
{
    if (pressed != KeyId::None) {
        pressed = KeyId::None;
        update();
    }
}

void CasioCalculator::Impl::hoverAt(const QPointF &pt)
{
    KeyId found = KeyId::None;
    for (const Hit &h : hits) {
        if (h.rect.contains(pt)) {
            found = h.id;
            break;
        }
    }
    if (found != hovered) {
        hovered = found;
        update();
    }
}

void CasioCalculator::Impl::handleKey(KeyId id)
{
    if (!on) {
        if (id == KeyId::On) {
            on = true;
            shift = false;
            openHome();
        }
        return;
    }
    if (id == KeyId::On) {
        shift = false;
        update();
        return;
    }
    if (id == KeyId::Shift) {
        shift = !shift;
        update();
        return;
    }
    if (id == KeyId::None)
        return;
    const bool sh = shift;
    shift = false;
    if (id == KeyId::Home) {
        openHome();
        return;
    }
    if (view == View::Menu) {
        handleMenuKey(id, sh);
        update();
        return;
    }
    if (view == View::Grid && id == KeyId::Tools) {
        if (grid.onTools)
            grid.onTools(grid);
        else
            showMessage(QStringLiteral("TOOLS"), QStringLiteral("Keine Aktionen verfügbar"), [this] { view = View::Grid; update(); });
        update();
        return;
    }
    if (view == View::Form && id == KeyId::Tools) {
        showMessage(QStringLiteral("TOOLS"), QStringLiteral("Bitte Felder ausfüllen und mit EXE bestätigen."),
                    [this] { view = View::Form; update(); });
        update();
        return;
    }
    switch (view) {
    case View::Home: handleHomeKey(id, sh); break;
    case View::Input: handleInputKey(id, sh); break;
    case View::Form: handleFormKey(id, sh); break;
    case View::Grid: handleGridKey(id, sh); break;
    case View::Text: handleTextKey(id, sh); break;
    case View::Off: if (id == KeyId::On) { on = true; openHome(); } break;
    case View::Menu: break;
    }
    update();
}

void CasioCalculator::Impl::handleText(const QString &raw)
{
    if (!on || raw.isEmpty())
        return;
    QString t = raw;
    t.replace(QLatin1Char('*'), QStringLiteral("×"));
    t.replace(QLatin1Char('/'), QStringLiteral("÷"));
    t.replace(QLatin1Char('-'), QStringLiteral("−"));
    if (t == QStringLiteral("\r") || t == QStringLiteral("\n"))
        return;
    if (view == View::Input) {
        const bool op = t.size() == 1 && QStringLiteral("+-−×÷*/^").contains(t.at(0));
        insertInput(t, -1, op && !input.isEmpty());
    } else if (view == View::Form) {
        handleFormText(t);
    } else if (view == View::Grid) {
        handleGridText(t);
    }
    update();
}

void CasioCalculator::Impl::handleHomeKey(KeyId id, bool sh)
{
    Q_UNUSED(sh);
    switch (id) {
    case KeyId::Left: homeSel = std::max(0, homeSel - 1); break;
    case KeyId::Right: homeSel = std::min(12, homeSel + 1); break;
    case KeyId::Up: homeSel = std::max(0, homeSel - 5); break;
    case KeyId::Down: homeSel = std::min(12, homeSel + 5); break;
    case KeyId::Exe:
    case KeyId::Ok: {
        static const App apps[] = {App::Calculate, App::Statistics, App::Distribution, App::Spreadsheet, App::Table,
                                   App::Equation, App::Inequality, App::Complex, App::BaseN, App::Matrix,
                                   App::Vector, App::Ratio, App::MathBox};
        openApp(apps[std::clamp(homeSel, 0, 12)]);
        break;
    }
    default: break;
    }
}

void CasioCalculator::Impl::handleInputKey(KeyId id, bool sh)
{
    switch (id) {
    case KeyId::Up: {
        if (!histIn.isEmpty()) {
            if (histPos > histIn.size())
                histPos = int(histIn.size());
            if (histPos > 0) {
                --histPos;
                input = histIn.at(histPos);
                cursor = input.size();
                hasResult = false;
                resultLine = histPos < histOut.size() ? histOut.at(histPos) : QString();
                showDecimal = false;
            }
        }
        break;
    }
    case KeyId::Down: {
        if (histPos < histIn.size()) {
            ++histPos;
            if (histPos >= histIn.size()) {
                input.clear();
                cursor = 0;
                resultLine.clear();
            } else {
                input = histIn.at(histPos);
                cursor = input.size();
                resultLine = histPos < histOut.size() ? histOut.at(histPos) : QString();
            }
            hasResult = false;
            showDecimal = false;
        }
        break;
    }
    case KeyId::Left:
        hasResult = false;
        cursor = std::max(0, cursor - 1);
        break;
    case KeyId::Right:
        hasResult = false;
        cursor = std::min(int(input.size()), cursor + 1);
        break;
    case KeyId::Del:
        if (sh) {
            insertMode = !insertMode;
        } else {
            hasResult = false;
            if (cursor > 0 && cursor <= input.size()) {
                input.remove(cursor - 1, 1);
                --cursor;
            }
        }
        break;
    case KeyId::Ac:
        if (sh) {
            on = false;
            view = View::Off;
            shift = false;
            pressed = KeyId::None;
        } else {
            input.clear();
            cursor = 0;
            resultLine.clear();
            hasResult = false;
            showDecimal = false;
            histPos = int(histIn.size());
        }
        break;
    case KeyId::Exe:
        submitInput(sh);
        break;
    case KeyId::Format:
        if (app == App::BaseN)
            openBaseMenu([this] { restoreInput(); });
        else
            openFormatMenu();
        break;
    case KeyId::Settings:
        openSettings([this] { restoreInput(); });
        break;
    case KeyId::Catalog:
        openCatalog([this] { restoreInput(); });
        break;
    case KeyId::Tools:
        openInputTools([this] { restoreInput(); });
        break;
    case KeyId::Variable:
        openVariables([this] { restoreInput(); }, true);
        break;
    case KeyId::Function:
        openFunctionMenu([this] { restoreInput(); });
        break;
    case KeyId::Ok:
        submitInput(sh);
        break;
    case KeyId::Back:
        if (input.isEmpty() && resultLine.isEmpty()) {
            openHome();
        } else if (hasResult) {
            hasResult = false;
            resultLine.clear();
        } else if (!input.isEmpty()) {
            input.clear();
            cursor = 0;
            resultLine.clear();
        }
        break;
    case KeyId::On:
        break;
    default:
        insertInputKey(id, sh);
        break;
    }
}

void CasioCalculator::Impl::handleMenuKey(KeyId id, bool sh)
{
    Q_UNUSED(sh);
    const int n = int(menu.items.size());
    switch (id) {
    case KeyId::Up: if (n) menu.selected = (menu.selected + n - 1) % n; break;
    case KeyId::Down: if (n) menu.selected = (menu.selected + 1) % n; break;
    case KeyId::PageUp: if (n) menu.selected = std::max(0, menu.selected - 4); break;
    case KeyId::PageDown: if (n) menu.selected = std::min(n - 1, menu.selected + 4); break;
    case KeyId::Exe:
    case KeyId::Ok:
        if (n > 0 && menu.selected >= 0 && menu.selected < n) {
            auto action = menu.items[menu.selected].action;
            if (action)
                action();
        }
        break;
    case KeyId::Back:
    case KeyId::Left:
        if (menu.onBack)
            menu.onBack();
        else
            openHome();
        break;
    case KeyId::Format:
        break;
    default: break;
    }
}

void CasioCalculator::Impl::handleFormText(const QString &text)
{
    if (form.fields.empty() || form.selected < 0 || form.selected >= int(form.fields.size()))
        return;
    form.error.clear();
    insertFieldText(form, text);
}

void CasioCalculator::Impl::handleFormKey(KeyId id, bool sh)
{
    if (form.fields.empty())
        return;
    auto &selected = form.fields[form.selected];
    switch (id) {
    case KeyId::Up:
        form.selected = std::max(0, form.selected - 1);
        form.error.clear();
        break;
    case KeyId::Down:
        form.selected = std::min(int(form.fields.size()) - 1, form.selected + 1);
        form.error.clear();
        break;
    case KeyId::PageUp:
        form.selected = std::max(0, form.selected - 4);
        break;
    case KeyId::PageDown:
        form.selected = std::min(int(form.fields.size()) - 1, form.selected + 4);
        break;
    case KeyId::Left:
        selected.cursor = std::max(0, selected.cursor - 1);
        break;
    case KeyId::Right:
        selected.cursor = std::min(int(selected.value.size()), selected.cursor + 1);
        break;
    case KeyId::Del:
        if (selected.cursor > 0) {
            selected.value.remove(selected.cursor - 1, 1);
            --selected.cursor;
        }
        form.error.clear();
        break;
    case KeyId::Ac:
        selected.value.clear();
        selected.cursor = 0;
        form.error.clear();
        break;
    case KeyId::Exe:
    case KeyId::Ok:
        if (form.selected < int(form.fields.size()) - 1) {
            ++form.selected;
            form.error.clear();
        } else if (form.onSubmit) {
            auto cb = form.onSubmit;
            if (!cb(form))
                update();
        }
        break;
    case KeyId::Back:
        if (form.onBack)
            form.onBack();
        else
            openHome();
        break;
    case KeyId::Settings:
        break;
    case KeyId::Format:
        break;
    default: {
        const KeyInsert k = mapKey(id, sh, false);
        if (!k.text.isEmpty()) {
            form.error.clear();
            insertFieldText(form, k.text, k.offset);
        } else if (!k.message.isEmpty()) {
            form.error = k.message;
        }
        break;
    }
    }
}

void CasioCalculator::Impl::handleGridText(const QString &text)
{
    if (grid.readOnly)
        return;
    insertGridText(grid, text);
}

void CasioCalculator::Impl::handleGridKey(KeyId id, bool sh)
{
    const int rows = int(grid.cells.size());
    const int cols = int(grid.headers.size());
    if (rows == 0 || cols == 0)
        return;
    if (grid.readOnly) {
        switch (id) {
        case KeyId::Up: grid.selRow = std::max(0, grid.selRow - 1); break;
        case KeyId::Down: grid.selRow = std::min(rows - 1, grid.selRow + 1); break;
        case KeyId::PageUp: grid.selRow = std::max(0, grid.selRow - 5); break;
        case KeyId::PageDown: grid.selRow = std::min(rows - 1, grid.selRow + 5); break;
        case KeyId::Left: grid.selCol = std::max(0, grid.selCol - 1); break;
        case KeyId::Right: grid.selCol = std::min(cols - 1, grid.selCol + 1); break;
        case KeyId::Exe:
        case KeyId::Ok:
        case KeyId::Back:
        case KeyId::Ac:
            if (grid.onBack)
                grid.onBack();
            else
                openHome();
            break;
        case KeyId::Tools:
            if (grid.onTools)
                grid.onTools(grid);
            break;
        default: break;
        }
        return;
    }
    switch (id) {
    case KeyId::Up: grid.selRow = std::max(0, grid.selRow - 1); break;
    case KeyId::Down: grid.selRow = std::min(rows - 1, grid.selRow + 1); break;
    case KeyId::Left: grid.selCol = std::max(0, grid.selCol - 1); break;
    case KeyId::Right: grid.selCol = std::min(cols - 1, grid.selCol + 1); break;
    case KeyId::PageUp: grid.selRow = std::max(0, grid.selRow - 5); break;
    case KeyId::PageDown: grid.selRow = std::min(rows - 1, grid.selRow + 5); break;
    case KeyId::Exe:
    case KeyId::Ok: {
        if (grid.finishOnLastCell && grid.selRow == rows - 1 && grid.selCol == cols - 1) {
            if (grid.onSubmit) {
                auto cb = grid.onSubmit;
                cb(grid);
            }
            break;
        }
        if (grid.selRow < rows - 1) {
            ++grid.selRow;
        } else if (grid.addRowsOnLast) {
            grid.cells.push_back(std::vector<QString>(cols));
            ++grid.selRow;
        }
        break;
    }
    case KeyId::Del: {
        QString &cell = grid.cells[grid.selRow][grid.selCol];
        if (!cell.isEmpty())
            cell.chop(1);
        break;
    }
    case KeyId::Ac:
        grid.cells[grid.selRow][grid.selCol].clear();
        break;
    case KeyId::Back:
        if (grid.onBack)
            grid.onBack();
        else
            openHome();
        break;
    case KeyId::Tools:
        if (grid.onTools)
            grid.onTools(grid);
        break;
    default: {
        if (id == KeyId::Format) {
            const KeyInsert k = mapKey(KeyId::LParen, true, false);
            insertGridText(grid, k.text);
            break;
        }
        const KeyInsert k = mapKey(id, sh, false);
        if (!k.text.isEmpty())
            insertGridText(grid, k.text);
        break;
    }
    }
}

void CasioCalculator::Impl::handleTextKey(KeyId id, bool sh)
{
    Q_UNUSED(sh);
    switch (id) {
    case KeyId::Up: text.scroll = std::max(0, text.scroll - 1); break;
    case KeyId::Down: text.scroll = std::min(std::max(0, int(text.lines.size()) - 1), text.scroll + 1); break;
    case KeyId::PageUp: text.scroll = std::max(0, text.scroll - 5); break;
    case KeyId::PageDown: text.scroll += 5; break;
    case KeyId::Exe:
    case KeyId::Ok:
    case KeyId::Back:
    case KeyId::Ac:
        if (text.onBack)
            text.onBack();
        else
            openHome();
        break;
    case KeyId::Left:
        if (text.onBack)
            text.onBack();
        else
            openHome();
        break;
    default: break;
    }
}

void CasioCalculator::Impl::insertFieldText(FormData &f, const QString &text, int offset, bool operatorLike)
{
    Q_UNUSED(operatorLike);
    if (f.fields.empty())
        return;
    FormField &field = f.fields[std::clamp(f.selected, 0, int(f.fields.size()) - 1)];
    field.cursor = std::clamp(field.cursor, 0, int(field.value.size()));
    const int start = field.cursor;
    field.value.insert(field.cursor, text);
    field.cursor = offset >= 0 ? start + offset : start + text.size();
}

void CasioCalculator::Impl::insertGridText(GridData &g, const QString &text, bool operatorLike)
{
    Q_UNUSED(operatorLike);
    if (g.readOnly || g.cells.empty() || g.headers.isEmpty())
        return;
    g.selRow = std::clamp(g.selRow, 0, int(g.cells.size()) - 1);
    g.selCol = std::clamp(g.selCol, 0, int(g.headers.size()) - 1);
    g.cells[g.selRow][g.selCol] += text;
}

void CasioCalculator::Impl::insertInput(const QString &text, int offset, bool operatorLike)
{
    if (text.isEmpty())
        return;
    if (hasResult) {
        if (operatorLike) {
            input = QStringLiteral("Ans");
            cursor = 3;
        } else {
            input.clear();
            cursor = 0;
        }
        resultLine.clear();
        hasResult = false;
        showDecimal = false;
    }
    cursor = std::clamp(cursor, 0, int(input.size()));
    const int start = cursor;
    if (insertMode && cursor < input.size()) {
        const int n = std::min(int(text.size()), int(input.size()) - cursor);
        input.replace(cursor, n, text);
    } else {
        input.insert(cursor, text);
    }
    cursor = offset >= 0 ? start + offset : start + text.size();
    cursor = std::clamp(cursor, 0, int(input.size()));
    histPos = int(histIn.size());
}

void CasioCalculator::Impl::insertInputKey(KeyId id, bool sh)
{
    const KeyInsert k = mapKey(id, sh, app == App::BaseN);
    if (!k.text.isEmpty()) {
        // A postfix inverse must be placed after the value at the cursor.
        insertInput(k.text, k.offset, k.isOp);
        return;
    }
    if (!k.message.isEmpty()) {
        resultLine = k.message;
        hasResult = false;
        update();
    }
}

void CasioCalculator::Impl::syncContext()
{
    ectx.angle = settings.angle;
    ectx.allowComplex = app == App::Complex || settings.complexResult;
}

void CasioCalculator::Impl::submitInput(bool approx)
{
    if (input.trimmed().isEmpty()) {
        resultLine.clear();
        hasResult = false;
        return;
    }
    if (app == App::BaseN) {
        submitBase();
        return;
    }
    syncContext();
    bool truth = false, haveTruth = false;
    const EvalResult r = Engine::evaluateEquation(input, ectx, &truth, &haveTruth);
    if (!r.ok) {
        resultLine = r.error.isEmpty() ? QStringLiteral("Syntaxfehler") : r.error;
        hasResult = false;
        return;
    }
    lastValue = r.value;
    lastHaveTruth = haveTruth;
    lastTruth = truth;
    if (haveTruth) {
        lastFmt = formatResult(r.value, settings);
        resultLine = truth ? QStringLiteral("Wahr") : QStringLiteral("Falsch");
    } else {
        ectx.Ans = r.value;
        lastFmt = formatResult(r.value, settings);
        showDecimal = approx || settings.io == InputOutput::MathDec || settings.io == InputOutput::LineDec
                || app == App::BaseN;
        resultLine = showDecimal ? lastFmt.decimal : lastFmt.standard;
    }
    hasResult = true;
    histIn.push_back(input);
    histOut.push_back(resultLine);
    while (histIn.size() > 60) {
        histIn.removeFirst();
        histOut.removeFirst();
    }
    histPos = int(histIn.size());
    cursor = input.size();
    update();
}

void CasioCalculator::Impl::submitBase()
{
    QString err;
    long long value = 0;
    IntParser parser(input, base, baseLast);
    if (!parser.parse(&value, &err)) {
        resultLine = err.isEmpty() ? QStringLiteral("Syntaxfehler") : err;
        hasResult = false;
        return;
    }
    baseLast = value;
    baseHasResult = true;
    resultLine = baseText(value, base);
    hasResult = true;
    histIn.push_back(input);
    histOut.push_back(resultLine);
    histPos = int(histIn.size());
    cursor = input.size();
    update();
}

void CasioCalculator::Impl::evaluateAt(const QString &expr, bool baseMode)
{
    input = expr;
    cursor = input.size();
    hasResult = false;
    resultLine.clear();
    if (baseMode) {
        baseHasResult = false;
        submitBase();
    } else {
        submitInput(false);
    }
}

void CasioCalculator::Impl::openHome()
{
    view = View::Home;
    on = true;
    shift = false;
    pressed = KeyId::None;
    homeSel = 0;
    update();
}

void CasioCalculator::Impl::openInputApp(App a)
{
    app = a;
    view = View::Input;
    input.clear();
    cursor = 0;
    resultLine.clear();
    hasResult = false;
    showDecimal = false;
    baseHasResult = false;
    shift = false;
    histPos = int(histIn.size());
    if (a == App::BaseN)
        base = 10;
    syncContext();
    update();
}

void CasioCalculator::Impl::openApp(App a)
{
    app = a;
    shift = false;
    switch (a) {
    case App::Calculate:
    case App::Complex:
    case App::BaseN:
        openInputApp(a);
        break;
    case App::Statistics:
        openStatsMenu();
        break;
    case App::Distribution:
        openDistribution();
        break;
    case App::Spreadsheet:
        openSpreadsheet();
        break;
    case App::Table:
        openTableForm();
        break;
    case App::Equation:
        openEquationMenu();
        break;
    case App::Inequality:
        openInequalityMenu();
        break;
    case App::Matrix:
        openMatrixMenu();
        break;
    case App::Vector:
        openVectorMenu();
        break;
    case App::Ratio:
        openRatioMenu();
        break;
    case App::MathBox:
        openMathBoxMenu();
        break;
    }
}

void CasioCalculator::Impl::openMenu(const QString &title, std::vector<MenuItemDef> items, std::function<void()> back)
{
    view = View::Menu;
    menu.title = title;
    menu.items = std::move(items);
    menu.selected = 0;
    menu.top = 0;
    menu.onBack = std::move(back);
    update();
}

void CasioCalculator::Impl::openForm(FormData f)
{
    view = View::Form;
    form = std::move(f);
    if (form.fields.empty())
        form.fields.push_back({"—", "", 0});
    for (auto &field : form.fields) {
        if (field.cursor <= 0 || field.cursor > int(field.value.size()))
            field.cursor = field.value.size();
    }
    form.selected = 0;
    form.top = 0;
    form.error.clear();
    update();
}

void CasioCalculator::Impl::openGrid(GridData g)
{
    view = View::Grid;
    grid = std::move(g);
    grid.selRow = 0;
    grid.selCol = 0;
    grid.topRow = 0;
    update();
}

void CasioCalculator::Impl::openText(const QString &title, const QStringList &lines, std::function<void()> back)
{
    view = View::Text;
    text.title = title;
    text.lines = lines;
    text.scroll = 0;
    text.onBack = std::move(back);
    update();
}

void CasioCalculator::Impl::showMessage(const QString &title, const QString &message, std::function<void()> back)
{
    openText(title, message.split(QLatin1Char('\n'), Qt::KeepEmptyParts), std::move(back));
}

void CasioCalculator::Impl::showErrorText(const QString &title, const QString &message, std::function<void()> back)
{
    openText(title, QStringList {QStringLiteral("! ") + message}, std::move(back));
}

QString CasioCalculator::Impl::fmt(long double value, bool decimal) const
{
    Q_UNUSED(decimal);
    return formatReal(value, settings, true);
}

QString CasioCalculator::Impl::fmtComplex(const Complex &c) const
{
    const FormattedResult r = formatResult(c, settings);
    return r.standard;
}

Complex CasioCalculator::Impl::parseComplexField(const QString &text, bool *ok) const
{
    EvalContext c = ectx;
    c.angle = settings.angle;
    c.allowComplex = (app == App::Complex) || settings.complexResult;
    const EvalResult r = Engine::evaluate(text, c);
    if (ok)
        *ok = r.ok;
    return r.value;
}

// ===========================================================================
// Settings, CATALOG, TOOLS, variables, functions, FORMAT, Base-N menus
// ===========================================================================

void CasioCalculator::Impl::resetSettings()
{
    settings = Settings {};
    syncContext();
}

void CasioCalculator::Impl::clearMemory()
{
    ectx = EvalContext {};
    ectx.angle = settings.angle;
    ectx.allowComplex = true;
}

void CasioCalculator::Impl::openSettings(std::function<void()> back)
{
    auto items = std::vector<MenuItemDef> {
        {QStringLiteral("Recheneinstell."), QStringLiteral("Winkel, Format"), [this, back] { openCalcSettings([this, back] { openSettings(back); }); }},
        {QStringLiteral("Systemeinstell."), QStringLiteral("Kontrast, Aus"), [this, back] { openSystemSettings([this, back] { openSettings(back); }); }},
        {QStringLiteral("Zurücksetzen"), QString(), [this, back] { openResetMenu([this, back] { openSettings(back); }); }},
        {QStringLiteral("Beginnen"), QStringLiteral("Kurzanleitung"), [this, back] { openStartGuide([this, back] { openSettings(back); }); }}
    };
    openMenu(QStringLiteral("SETTINGS"), std::move(items), std::move(back));
}

void CasioCalculator::Impl::openCalcSettings(std::function<void()> back)
{
    const QString angleName = settings.angle == AngleUnit::Deg ? QStringLiteral("Gradmaß")
            : settings.angle == AngleUnit::Rad                         ? QStringLiteral("Bogenmaß")
                                                                       : QStringLiteral("Gon");
    const QString fmtName = settings.format == NumberFormat::Norm1 ? QStringLiteral("Norm 1")
            : settings.format == NumberFormat::Norm2                   ? QStringLiteral("Norm 2")
            : settings.format == NumberFormat::Fix                     ? QStringLiteral("Fix %1").arg(settings.formatDigits)
                                                                       : QStringLiteral("Sci %1").arg(settings.formatDigits);
    const QString ioName = settings.io == InputOutput::MathMath ? QStringLiteral("Mathe→Mathe")
            : settings.io == InputOutput::MathDec                ? QStringLiteral("Mathe→Dezimal")
            : settings.io == InputOutput::LineLine               ? QStringLiteral("Linear→Linear")
                                                                 : QStringLiteral("Linear→Dezimal");
    auto rebuild = [this, back] { openCalcSettings(back); };
    auto items = std::vector<MenuItemDef> {
        {QStringLiteral("Winkeleinheit"), angleName, [this, rebuild] {
             settings.angle = settings.angle == AngleUnit::Deg ? AngleUnit::Rad
                     : settings.angle == AngleUnit::Rad        ? AngleUnit::Gra
                                                               : AngleUnit::Deg;
             syncContext();
             rebuild();
         }},
        {QStringLiteral("Zahlenformat"), fmtName, [this, back] { openNumberFormat(back); }},
        {QStringLiteral("Eingabe/Ausgabe"), ioName, [this, rebuild] {
             settings.io = settings.io == InputOutput::MathMath ? InputOutput::MathDec
                     : settings.io == InputOutput::MathDec      ? InputOutput::LineLine
                     : settings.io == InputOutput::LineLine      ? InputOutput::LineDec
                                                                 : InputOutput::MathMath;
             rebuild();
         }},
        {QStringLiteral("Bruchergebnis"), settings.fractionResult ? QStringLiteral("Ein") : QStringLiteral("Aus"), [this, rebuild] {
             settings.fractionResult = !settings.fractionResult;
             rebuild();
         }},
        {QStringLiteral("Komplexe Ergeb."), settings.complexResult ? QStringLiteral("Ein") : QStringLiteral("Aus"), [this, rebuild] {
             settings.complexResult = !settings.complexResult;
             rebuild();
         }},
        {QStringLiteral("Dezimalpräfixe"), settings.decimalPrefix ? QStringLiteral("Ein") : QStringLiteral("Aus"), [this, rebuild] {
             settings.decimalPrefix = !settings.decimalPrefix;
             rebuild();
         }},
        {QStringLiteral("1000er-Trennung"), settings.thousandSeparator ? QStringLiteral("Ein") : QStringLiteral("Aus"), [this, rebuild] {
             settings.thousandSeparator = !settings.thousandSeparator;
             rebuild();
         }}
    };
    openMenu(QStringLiteral("Recheneinstell."), std::move(items), std::move(back));
}

void CasioCalculator::Impl::openNumberFormat(std::function<void()> back)
{
    auto set = [this, back](NumberFormat f, int digits) {
        settings.format = f;
        settings.formatDigits = digits;
        back();
    };
    auto items = std::vector<MenuItemDef> {
        {QStringLiteral("Norm 1"), QStringLiteral("ab 10⁻² exponential"), [set] { set(NumberFormat::Norm1, 2); }},
        {QStringLiteral("Norm 2"), QStringLiteral("ab 10⁻⁹ exponential"), [set] { set(NumberFormat::Norm2, 2); }},
        {QStringLiteral("Fix 2"), QStringLiteral("2 Dezimalstellen"), [set] { set(NumberFormat::Fix, 2); }},
        {QStringLiteral("Fix 3"), QStringLiteral("3 Dezimalstellen"), [set] { set(NumberFormat::Fix, 3); }},
        {QStringLiteral("Fix 4"), QStringLiteral("4 Dezimalstellen"), [set] { set(NumberFormat::Fix, 4); }},
        {QStringLiteral("Sci 3"), QStringLiteral("3 signifikante Stellen"), [set] { set(NumberFormat::Sci, 2); }},
        {QStringLiteral("Sci 4"), QStringLiteral("4 signifikante Stellen"), [set] { set(NumberFormat::Sci, 3); }},
        {QStringLiteral("Sci 5"), QStringLiteral("5 signifikante Stellen"), [set] { set(NumberFormat::Sci, 4); }}
    };
    openMenu(QStringLiteral("Zahlenformat"), std::move(items), std::move(back));
}

void CasioCalculator::Impl::openSystemSettings(std::function<void()> back)
{
    auto rebuild = [this, back] { openSystemSettings(back); };
    auto items = std::vector<MenuItemDef> {
        {QStringLiteral("Kontrast"), QString::number(settings.contrast), [this, back, rebuild] {
             auto pick = [this, back](int c) {
                 settings.contrast = c;
                 back();
             };
             std::vector<MenuItemDef> choices;
             for (int i = 1; i <= 9; ++i)
                 choices.push_back({QString::number(i), i == settings.contrast ? QStringLiteral("aktuell") : QString(), [pick, i] { pick(i); }});
             openMenu(QStringLiteral("Kontrast"), std::move(choices), rebuild);
         }},
        {QStringLiteral("Autom. Aus"), QStringLiteral("%1 Min").arg(settings.autoPowerOff), [this, rebuild] {
             settings.autoPowerOff = settings.autoPowerOff == 10 ? 60 : 10;
             rebuild();
         }},
        {QStringLiteral("Mehrzeilengröße"), settings.smallMultiLine ? QStringLiteral("Klein") : QStringLiteral("Normal"), [this, rebuild] {
             settings.smallMultiLine = !settings.smallMultiLine;
             rebuild();
         }},
        {QStringLiteral("QR Code"), QStringLiteral("nicht verfügbar"), [this, back] {
             showMessage(QStringLiteral("QR Code"), QStringLiteral("QR-Code wird in dieser App nicht unterstützt."), back);
         }}
    };
    openMenu(QStringLiteral("Systemeinstell."), std::move(items), std::move(back));
}

void CasioCalculator::Impl::openResetMenu(std::function<void()> back)
{
    auto items = std::vector<MenuItemDef> {
        {QStringLiteral("Einstellungen"), QStringLiteral("SETTINGS"), [this, back] {
             resetSettings();
             showMessage(QStringLiteral("Zurücksetzen"), QStringLiteral("Einstellungen wurden zurückgesetzt."), back);
         }},
        {QStringLiteral("Speicher"), QStringLiteral("Variablen"), [this, back] {
             clearMemory();
             showMessage(QStringLiteral("Zurücksetzen"), QStringLiteral("Variablen und Funktionen wurden gelöscht."), back);
         }},
        {QStringLiteral("Alles zurücksetzen"), QStringLiteral("Initialisieren"), [this, back] {
             resetSettings();
             clearMemory();
             histIn.clear();
             histOut.clear();
             histPos = 0;
             input.clear();
             cursor = 0;
             resultLine.clear();
             hasResult = false;
             base = 10;
             baseHasResult = false;
             app = App::Calculate;
             showMessage(QStringLiteral("Zurücksetzen"), QStringLiteral("Rechner wurde initialisiert."), back);
         }}
    };
    openMenu(QStringLiteral("Zurücksetzen"), std::move(items), std::move(back));
}

void CasioCalculator::Impl::openStartGuide(std::function<void()> back)
{
    const QStringList lines = {
        QStringLiteral("Bedienung"),
        QStringLiteral("ON: Einschalten"),
        QStringLiteral("SHIFT + AC: Ausschalten"),
        QStringLiteral("HOME: Anwendung wählen"),
        QStringLiteral("SHIFT: goldene Zweitbelegung"),
        QStringLiteral("EXE: Berechnen / Bestätigen"),
        QStringLiteral("AC: Eingabe löschen"),
        QStringLiteral("FORMAT: Ergebnis umwandeln"),
        QStringLiteral("VARIABLE: Werte speichern"),
        QStringLiteral("TOOLS: Aktionen der App"),
        QStringLiteral("CATALOG: Funktionen"),
        QStringLiteral("Back-Pfeil: zurück"),
        QStringLiteral("— Beispiele —"),
        QStringLiteral("2+3×4 EXE = 14"),
        QStringLiteral("1÷2+1÷3 EXE = 5/6"),
        QStringLiteral("SHIFT+7 = π, SHIFT+√ = ⁿ√"),
        QStringLiteral("x²-2=0: Gleichung → Allgemeine Lösung"),
        QStringLiteral("A:B = X:D: Verhältnis → A:B = X:D")
    };
    openText(QStringLiteral("Beginnen"), lines, std::move(back));
}

void CasioCalculator::Impl::openCatalog(std::function<void()> back)
{
    auto items = std::vector<MenuItemDef> {
        {QStringLiteral("Funktionen"), QStringLiteral("Trigonometrie, Log"), [this, back] { openCatalogGroup(QStringLiteral("func"), back); }},
        {QStringLiteral("Analysis"), QStringLiteral("∫, d/dx, Σ, Π"), [this, back] { openCatalogGroup(QStringLiteral("analysis"), back); }},
        {QStringLiteral("Wahrscheinlichkeit"), QStringLiteral("%, !, nCr"), [this, back] { openCatalogGroup(QStringLiteral("prob"), back); }},
        {QStringLiteral("Komplex"), QStringLiteral("i, conj, arg"), [this, back] { openCatalogGroup(QStringLiteral("complex"), back); }},
        {QStringLiteral("Winkel"), QStringLiteral("°"), [this, back] { openCatalogGroup(QStringLiteral("angle"), back); }},
        {QStringLiteral("Konstanten"), QStringLiteral("π, e, i"), [this, back] { openCatalogGroup(QStringLiteral("const"), back); }},
        {QStringLiteral("Sonstiges"), QStringLiteral("abs, gcd, …"), [this, back] { openCatalogGroup(QStringLiteral("misc"), back); }}
    };
    openMenu(QStringLiteral("CATALOG"), std::move(items), std::move(back));
}

void CasioCalculator::Impl::openCatalogGroup(const QString &group, std::function<void()> back)
{
    auto put = [this](const QString &text, int off = -1) {
        if (view != View::Input) {
            view = View::Input;
        }
        insertInput(text, off, false);
        update();
    };
    auto item = [](const QString &label, std::function<void()> action) { return MenuItemDef {label, QString(), std::move(action)}; };
    std::vector<MenuItemDef> items;
    if (group == QStringLiteral("func")) {
        items = {item(QStringLiteral("sin("), [put] { put(QStringLiteral("sin(")); }),
                 item(QStringLiteral("cos("), [put] { put(QStringLiteral("cos(")); }),
                 item(QStringLiteral("tan("), [put] { put(QStringLiteral("tan(")); }),
                 item(QStringLiteral("sin⁻¹("), [put] { put(QStringLiteral("asin(")); }),
                 item(QStringLiteral("cos⁻¹("), [put] { put(QStringLiteral("acos(")); }),
                 item(QStringLiteral("tan⁻¹("), [put] { put(QStringLiteral("atan(")); }),
                 item(QStringLiteral("sinh("), [put] { put(QStringLiteral("sinh(")); }),
                 item(QStringLiteral("cosh("), [put] { put(QStringLiteral("cosh(")); }),
                 item(QStringLiteral("tanh("), [put] { put(QStringLiteral("tanh(")); }),
                 item(QStringLiteral("log("), [put] { put(QStringLiteral("log(")); }),
                 item(QStringLiteral("ln("), [put] { put(QStringLiteral("ln(")); }),
                 item(QStringLiteral("√("), [put] { put(QStringLiteral("√()"), 2); }),
                 item(QStringLiteral("ⁿ√("), [put] { put(QStringLiteral("nroot(,)"), 6); }),
                 item(QStringLiteral("e^("), [put] { put(QStringLiteral("exp(")); }),
                 item(QStringLiteral("abs("), [put] { put(QStringLiteral("abs(")); }),
                 item(QStringLiteral("floor("), [put] { put(QStringLiteral("floor(")); }),
                 item(QStringLiteral("ceil("), [put] { put(QStringLiteral("ceil(")); }),
                 item(QStringLiteral("round("), [put] { put(QStringLiteral("round(")); })};
    } else if (group == QStringLiteral("analysis")) {
        items = {item(QStringLiteral("∫("), [put] { put(QStringLiteral("integral(")); }),
                 item(QStringLiteral("d/dx("), [put] { put(QStringLiteral("deriv(")); }),
                 item(QStringLiteral("Σ("), [put] { put(QStringLiteral("sum(")); }),
                 item(QStringLiteral("Π("), [put] { put(QStringLiteral("prod(")); }),
                 item(QStringLiteral("solve("), [put] { put(QStringLiteral("solve(")); }),
                 item(QStringLiteral("Mod("), [put] { put(QStringLiteral("mod(")); }),
                 item(QStringLiteral("Rem("), [put] { put(QStringLiteral("rem(")); })};
    } else if (group == QStringLiteral("prob")) {
        items = {item(QStringLiteral("%"), [put] { put(QStringLiteral("%")); }),
                 item(QStringLiteral("!"), [put] { put(QStringLiteral("!")); }),
                 item(QStringLiteral("nPr("), [put] { put(QStringLiteral("nPr(")); }),
                 item(QStringLiteral("nCr("), [put] { put(QStringLiteral("nCr(")); }),
                 item(QStringLiteral("RanInt("), [put] { put(QStringLiteral("RanInt(")); }),
                 item(QStringLiteral("rnd()"), [put] { put(QStringLiteral("rnd()")); })};
    } else if (group == QStringLiteral("complex")) {
        items = {item(QStringLiteral("i"), [put] { put(QStringLiteral("i")); }),
                 item(QStringLiteral("conj("), [put] { put(QStringLiteral("conj(")); }),
                 item(QStringLiteral("arg("), [put] { put(QStringLiteral("arg(")); }),
                 item(QStringLiteral("Re("), [put] { put(QStringLiteral("re(")); }),
                 item(QStringLiteral("Im("), [put] { put(QStringLiteral("im(")); }),
                 item(QStringLiteral("Abs("), [put] { put(QStringLiteral("abs(")); })};
    } else if (group == QStringLiteral("angle")) {
        items = {item(QStringLiteral("Gradzeichen °"), [put] { put(QStringLiteral("°")); }) };
    } else if (group == QStringLiteral("const")) {
        items = {item(QStringLiteral("π"), [put] { put(QStringLiteral("π")); }),
                 item(QStringLiteral("e"), [put] { put(QStringLiteral("e")); }),
                 item(QStringLiteral("i"), [put] { put(QStringLiteral("i")); })};
    } else {
        items = {item(QStringLiteral("Abs("), [put] { put(QStringLiteral("abs(")); }),
                 item(QStringLiteral("gcd("), [put] { put(QStringLiteral("gcd(")); }),
                 item(QStringLiteral("lcm("), [put] { put(QStringLiteral("lcm(")); }),
                 item(QStringLiteral("min("), [put] { put(QStringLiteral("min(")); }),
                 item(QStringLiteral("max("), [put] { put(QStringLiteral("max(")); }),
                 item(QStringLiteral("f("), [put] { put(QStringLiteral("f(")); }),
                 item(QStringLiteral("g("), [put] { put(QStringLiteral("g(")); }),
                 item(QStringLiteral("Ans"), [put] { put(QStringLiteral("Ans")); }),
                 item(QStringLiteral(","), [put] { put(QStringLiteral(",")); }),
                 item(QStringLiteral("="), [put] { put(QStringLiteral("=")); })};
    }
    openMenu(QStringLiteral("CATALOG"), std::move(items), std::move(back));
}

void CasioCalculator::Impl::openTools()
{
    if (view == View::Grid && grid.onTools) {
        grid.onTools(grid);
        return;
    }
    if (view == View::Input || view == View::Home) {
        openInputTools([this] {
            if (app == App::Calculate || app == App::Complex || app == App::BaseN)
                restoreInput();
            else
                openHome();
        });
    }
}

void CasioCalculator::Impl::openInputTools(std::function<void()> back)
{
    auto rebuild = [this, back] { openInputTools(back); };
    auto items = std::vector<MenuItemDef> {
        {QStringLiteral("Berechnungsverlauf"), QStringLiteral("Historie"), [this, back] { openHistory(back); }},
        {QStringLiteral("Variablen"), QStringLiteral("A–F, x, y, z, M"), [this, back] { openVariables(back, true); }},
        {QStringLiteral("Funktionen"), QStringLiteral("f(x), g(x)"), [this, back] { openFunctionMenu(back); }},
        {QStringLiteral("Format"), QStringLiteral("Ergebnis"), [this] { openFormatMenu(); }},
        {QStringLiteral("Verifizieren"), settings.verify ? QStringLiteral("Ein") : QStringLiteral("Aus"), [this, rebuild] {
             settings.verify = !settings.verify;
             rebuild();
         }},
        {QStringLiteral("Einstellungen"), QString(), [this, back] { openSettings(back); }}
    };
    openMenu(QStringLiteral("TOOLS"), std::move(items), std::move(back));
}

void CasioCalculator::Impl::openHistory(std::function<void()> back)
{
    QStringList lines;
    if (histIn.isEmpty())
        lines << QStringLiteral("Kein Berechnungsverlauf");
    for (int i = 0; i < histIn.size(); ++i)
        lines << QStringLiteral("%1: %2 = %3").arg(i + 1).arg(histIn.at(i), histOut.value(i));
    openText(QStringLiteral("Verlauf"), lines, std::move(back));
}

void CasioCalculator::Impl::openVariables(std::function<void()> back, bool allowInsert)
{
    static const QChar names[] = {'A', 'B', 'C', 'D', 'E', 'F', 'x', 'y', 'z', 'M'};
    std::vector<MenuItemDef> items;
    for (QChar n : names) {
        const Complex *v = ectx.variable(n);
        const QString detail = v ? fmtComplex(*v) : QStringLiteral("0");
        const QChar name = n;
        items.push_back({QString(), detail,
                         [this, name, back, allowInsert] { openVariableAction(name, back, allowInsert); }});
    }
    for (size_t i = 0; i < items.size(); ++i)
        items[i].label = QString(names[i]);
    openMenu(QStringLiteral("Variablen"), std::move(items), std::move(back));
}

void CasioCalculator::Impl::openVariableAction(QChar name, std::function<void()> back, bool allowInsert)
{
    QString sym;
    sym += name;
    auto backToVars = [this, back, allowInsert] { openVariables(back, allowInsert); };
    std::vector<MenuItemDef> items;
    if (allowInsert) {
        items.push_back({QStringLiteral("Abrufen"), QStringLiteral("in Eingabe"), [this, sym] {
                            view = View::Input;
                            insertInput(sym, -1, false);
                            update();
                        }});
    }
    items.push_back({QStringLiteral("Speichern"), QStringLiteral("aktueller Wert"), [this, name, backToVars] {
                        Complex *slot = ectx.variable(name);
                        if (slot)
                            *slot = hasResult ? lastValue : ectx.Ans;
                        backToVars();
                    }});
    items.push_back({QStringLiteral("Wert bearbeiten"), QString(), [this, name, back, backToVars] {
                        FormData f;
                        f.title = QStringLiteral("Variable %1").arg(name);
                        Complex *slot = ectx.variable(name);
                        f.fields.push_back({QString(name), slot ? fmtComplex(*slot) : QStringLiteral("0"), 0});
                        f.fields.back().cursor = f.fields.back().value.size();
                        f.onBack = backToVars;
                        f.onSubmit = [this, name, backToVars](FormData &ff) {
                            bool ok = false;
                            const Complex v = parseComplexField(ff.fields[0].value, &ok);
                            if (!ok) {
                                ff.error = QStringLiteral("Ungültiger Wert");
                                return false;
                            }
                            if (Complex *s = ectx.variable(name))
                                *s = v;
                            backToVars();
                            return true;
                        };
                        openForm(std::move(f));
                        Q_UNUSED(back);
                    }});
    openMenu(QStringLiteral("Variable %1").arg(name), std::move(items), std::move(back));
}

void CasioCalculator::Impl::openFunctionMenu(std::function<void()> back)
{
    auto backHere = [this, back] { openFunctionMenu(back); };
    auto edit = [this, back](const QString &which) {
        FormData f;
        f.title = which + QStringLiteral("(x) definieren");
        const QString cur = which == QStringLiteral("f") ? ectx.fExpr : ectx.gExpr;
        f.fields.push_back({which + QStringLiteral("(x) ="), cur, 0});
        f.fields.back().cursor = f.fields.back().value.size();
        f.onBack = back;
        f.onSubmit = [this, which, back](FormData &ff) {
            const QString expr = ff.fields[0].value;
            // Validate the syntax with a harmless evaluation at x = 0.
            EvalContext test = ectx;
            test.angle = settings.angle;
            test.allowComplex = true;
            if (!expr.trimmed().isEmpty()) {
                const QString old = which == QStringLiteral("f") ? ectx.fExpr : ectx.gExpr;
                if (which == QStringLiteral("f"))
                    ectx.fExpr = expr;
                else
                    ectx.gExpr = expr;
                const EvalResult r = Engine::evaluate(QStringLiteral("%1(0)").arg(which), test);
                if (!r.ok) {
                    if (which == QStringLiteral("f"))
                        ectx.fExpr = old;
                    else
                        ectx.gExpr = old;
                    ff.error = r.error.isEmpty() ? QStringLiteral("Syntaxfehler") : r.error;
                    return false;
                }
            } else {
                if (which == QStringLiteral("f"))
                    ectx.fExpr.clear();
                else
                    ectx.gExpr.clear();
            }
            back();
            return true;
        };
        openForm(std::move(f));
    };
    auto items = std::vector<MenuItemDef> {
        {QStringLiteral("f(x) definieren"), ectx.fExpr, [edit] { edit(QStringLiteral("f")); }},
        {QStringLiteral("g(x) definieren"), ectx.gExpr, [edit] { edit(QStringLiteral("g")); }},
        {QStringLiteral("f(x) löschen"), QString(), [this, backHere] { ectx.fExpr.clear(); backHere(); }},
        {QStringLiteral("g(x) löschen"), QString(), [this, backHere] { ectx.gExpr.clear(); backHere(); }}
    };
    openMenu(QStringLiteral("FUNCTION"), std::move(items), std::move(back));
}

void CasioCalculator::Impl::openFormatMenu()
{
    auto back = [this] { restoreInput(); };
    if (!hasResult) {
        showMessage(QStringLiteral("FORMAT"), QStringLiteral("Zuerst eine Berechnung mit EXE ausführen."), back);
        return;
    }
    auto setResult = [this](const QString &s) {
        if (s.isEmpty()) {
            showMessage(QStringLiteral("FORMAT"), QStringLiteral("Nicht verfügbar für dieses Ergebnis."), [this] { restoreInput(); });
            return;
        }
        resultLine = s;
        restoreInput();
    };
    auto items = std::vector<MenuItemDef> {
        {QStringLiteral("Voreinstellung"), QString(), [this, setResult] { setResult(lastFmt.standard); }},
        {QStringLiteral("Dezimal"), QString(), [this, setResult] { setResult(lastFmt.decimal); }},
        {QStringLiteral("Unechter Bruch"), QString(), [this, setResult] {
             bool is = false;
             const QString s = formatFraction(lastValue.re, false, &is);
             setResult(is ? s : QString());
         }},
        {QStringLiteral("Gemischter Bruch"), QString(), [this, setResult] {
             bool is = false;
             const QString s = formatFraction(lastValue.re, true, &is);
             setResult(is ? s : QString());
         }},
        {QStringLiteral("Primfaktor"), QString(), [this, setResult] {
             if (lastValue.isReal(1e-10L) && std::abs(lastValue.re - std::round(lastValue.re)) < 1e-9L
                 && std::llabs(static_cast<long long>(std::llround(lastValue.re))) >= 2)
                 setResult(primeFactors(static_cast<long long>(std::llround(lastValue.re))));
             else
                 setResult(QString());
         }},
        {QStringLiteral("ENG Notation"), QString(), [this, setResult] { setResult(formatEngineering(lastValue.re)); }},
        {QStringLiteral("Sexagesimal"), QString(), [this, setResult] {
             setResult(lastValue.isReal(1e-10L) ? formatSexagesimal(lastValue.re) : QString());
         }},
        {QStringLiteral("Polarkoordinaten"), QString(), [this, setResult] { setResult(lastFmt.polar); }},
        {QStringLiteral("Kartes. Koord."), QString(), [this, setResult] {
             setResult(lastFmt.complex.isEmpty() ? lastFmt.standard : lastFmt.complex);
         }}
    };
    openMenu(QStringLiteral("FORMAT"), std::move(items), back);
}

void CasioCalculator::Impl::openBaseMenu(std::function<void()> back)
{
    auto setBase = [this, back](int b) {
        base = b;
        if (baseHasResult)
            resultLine = baseText(baseLast, base);
        back();
    };
    auto items = std::vector<MenuItemDef> {
        {QStringLiteral("DEC"), QStringLiteral("Dezimal"), [setBase] { setBase(10); }},
        {QStringLiteral("HEX"), QStringLiteral("Hexadezimal"), [setBase] { setBase(16); }},
        {QStringLiteral("BIN"), QStringLiteral("Binär"), [setBase] { setBase(2); }},
        {QStringLiteral("OCT"), QStringLiteral("Oktal"), [setBase] { setBase(8); }}
    };
    openMenu(QStringLiteral("Basis-N"), std::move(items), std::move(back));
}

// ===========================================================================
// Statistics, Distribution, Table, Spreadsheet, Equation, Inequality
// ===========================================================================

static QStringList wrapText(const QString &text, int width = 34)
{
    QStringList out;
    for (const QString &para : text.split(QLatin1Char('\n'))) {
        QString cur;
        for (const QString &word : para.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
            if (!cur.isEmpty() && cur.size() + 1 + word.size() > width) {
                out << cur;
                cur = word;
            } else {
                cur += (cur.isEmpty() ? QString() : QStringLiteral(" ")) + word;
            }
        }
        out << cur;
    }
    return out;
}

void CasioCalculator::Impl::openStatsMenu()
{
    auto items = std::vector<MenuItemDef> {
        {QStringLiteral("1-Variable"), QStringLiteral("x, Häufigkeit"), [this] { startStats(false); }},
        {QStringLiteral("2-Variable"), QStringLiteral("x, y, Häufigkeit"), [this] { startStats(true); }}
    };
    openMenu(QStringLiteral("Statistik"), std::move(items), [this] { openHome(); });
}

void CasioCalculator::Impl::startStats(bool twoVar)
{
    stats.twoVar = twoVar;
    GridData g;
    g.kind = GridData::Kind::Stats;
    g.title = twoVar ? QStringLiteral("Statistik  2-Var") : QStringLiteral("Statistik  1-Var");
    g.headers = twoVar ? QStringList {"x", "y", "Freq"} : QStringList {"x", "Freq"};
    const int cols = g.headers.size();
    g.rowLabels.clear();
    for (int r = 0; r < 12; ++r) {
        g.cells.push_back(std::vector<QString>(cols));
        g.rowLabels << QString::number(r + 1);
    }
    g.addRowsOnLast = true;
    g.onBack = [this] { openStatsMenu(); };
    g.onTools = [this](GridData &) { openStatsTools(); };
    openGrid(std::move(g));
}

bool CasioCalculator::Impl::collectStats(std::vector<std::pair<long double, long double>> &xy,
                                         std::vector<long double> &freq, QString &error) const
{
    xy.clear();
    freq.clear();
    EvalContext c = ectx;
    c.angle = settings.angle;
    for (int r = 0; r < int(grid.cells.size()); ++r) {
        const auto &row = grid.cells[r];
        const QString xs = row.size() > 0 ? row[0].trimmed() : QString();
        if (xs.isEmpty())
            continue;
        bool ok = false;
        const auto xv = parseNumber(xs, &c, &ok);
        if (!ok) {
            error = QStringLiteral("Ungültiger Wert in Zeile %1").arg(r + 1);
            return false;
        }
        long double yv = 0;
        long double fv = 1;
        if (stats.twoVar) {
            const QString ys = row.size() > 1 ? row[1].trimmed() : QString();
            if (ys.isEmpty()) {
                error = QStringLiteral("y fehlt in Zeile %1").arg(r + 1);
                return false;
            }
            const auto parsedY = parseNumber(ys, &c, &ok);
            if (!ok) {
                error = QStringLiteral("Ungültiger y-Wert in Zeile %1").arg(r + 1);
                return false;
            }
            yv = *parsedY;
            const QString fs = row.size() > 2 ? row[2].trimmed() : QString();
            if (!fs.isEmpty()) {
                const auto parsedF = parseNumber(fs, &c, &ok);
                if (!ok || *parsedF <= 0) {
                    error = QStringLiteral("Ungültige Häufigkeit in Zeile %1").arg(r + 1);
                    return false;
                }
                fv = *parsedF;
            }
        } else {
            const QString fs = row.size() > 1 ? row[1].trimmed() : QString();
            if (!fs.isEmpty()) {
                const auto parsedF = parseNumber(fs, &c, &ok);
                if (!ok || *parsedF <= 0) {
                    error = QStringLiteral("Ungültige Häufigkeit in Zeile %1").arg(r + 1);
                    return false;
                }
                fv = *parsedF;
            }
        }
        xy.push_back({*xv, yv});
        freq.push_back(fv);
    }
    if (xy.empty()) {
        error = QStringLiteral("Keine Daten eingegeben");
        return false;
    }
    return true;
}

void CasioCalculator::Impl::openStatsTools()
{
    auto backGrid = [this] { view = View::Grid; update(); };
    std::vector<MenuItemDef> items;
    items.push_back({(stats.twoVar ? QStringLiteral("2-Var-Ergebnisse") : QStringLiteral("1-Var-Ergebnisse")), QString(),
                     [this] { openStatsResults(stats.twoVar); }});
    if (stats.twoVar)
        items.push_back({QStringLiteral("Regression"), QStringLiteral("linear, quad, …"), [this] { openRegressionMenu(); }});
    items.push_back({QStringLiteral("Daten löschen"), QString(), [this] {
                         clearStatsData();
                     }});
    items.push_back({QStringLiteral("Zurück zu Daten"), QString(), backGrid});
    openMenu(QStringLiteral("TOOLS"), std::move(items), backGrid);
}

void CasioCalculator::Impl::clearStatsData()
{
    for (auto &row : grid.cells)
        for (auto &cell : row)
            cell.clear();
    grid.selRow = 0;
    grid.selCol = 0;
    grid.topRow = 0;
    view = View::Grid;
    update();
}

void CasioCalculator::Impl::openStatsResults(bool twoVar)
{
    auto backGrid = [this] { view = View::Grid; update(); };
    std::vector<std::pair<long double, long double>> xy;
    std::vector<long double> freq;
    QString error;
    if (!collectStats(xy, freq, error)) {
        showErrorText(QStringLiteral("Statistik"), error, backGrid);
        return;
    }
    const StatsResult r = computeStats(xy, freq, twoVar);
    QStringList lines;
    lines << QStringLiteral("n = %1").arg(r.n);
    lines << QStringLiteral("x̄ = %1").arg(fmt(r.meanX));
    lines << QStringLiteral("Σx = %1").arg(fmt(r.sumX));
    lines << QStringLiteral("Σx² = %1").arg(fmt(r.sumX2));
    lines << QStringLiteral("σx = %1").arg(fmt(r.sigmaX));
    lines << QStringLiteral("sx = %1").arg(fmt(r.sampleX));
    lines << QStringLiteral("minX = %1").arg(fmt(r.minX));
    lines << QStringLiteral("Q1 = %1").arg(fmt(r.q1));
    lines << QStringLiteral("Med = %1").arg(fmt(r.median));
    lines << QStringLiteral("Q3 = %1").arg(fmt(r.q3));
    lines << QStringLiteral("maxX = %1").arg(fmt(r.maxX));
    if (twoVar) {
        lines << QStringLiteral("ȳ = %1").arg(fmt(r.meanY));
        lines << QStringLiteral("Σy = %1").arg(fmt(r.sumY));
        lines << QStringLiteral("Σy² = %1").arg(fmt(r.sumY2));
        lines << QStringLiteral("Σxy = %1").arg(fmt(r.sumXY));
        lines << QStringLiteral("σy = %1").arg(fmt(r.sigmaY));
        lines << QStringLiteral("sy = %1").arg(fmt(r.sampleY));
    }
    openText(twoVar ? QStringLiteral("2-Var-Ergebnisse") : QStringLiteral("1-Var-Ergebnisse"), lines, backGrid);
}

void CasioCalculator::Impl::openRegressionMenu()
{
    auto backGrid = [this] { view = View::Grid; update(); };
    auto item = [this](const QString &label, const QString &kind) {
        return MenuItemDef {label, QString(), [this, kind] { openRegression(kind); }};
    };
    auto items = std::vector<MenuItemDef> {
        item(QStringLiteral("Linear"), QStringLiteral("y=a+bx")),
        item(QStringLiteral("Quadratisch"), QStringLiteral("y=a+bx+cx²")),
        item(QStringLiteral("Exponentiell"), QStringLiteral("y=a·b^x")),
        item(QStringLiteral("Logarithmisch"), QStringLiteral("y=a+b ln x")),
        item(QStringLiteral("Potenz"), QStringLiteral("y=a·x^b")),
        item(QStringLiteral("Invers"), QStringLiteral("y=a+b/x"))
    };
    openMenu(QStringLiteral("Regression"), std::move(items), backGrid);
}

void CasioCalculator::Impl::openRegression(const QString &kind)
{
    auto backGrid = [this] { view = View::Grid; update(); };
    std::vector<std::pair<long double, long double>> xy;
    std::vector<long double> freq;
    QString error;
    if (!collectStats(xy, freq, error)) {
        showErrorText(QStringLiteral("Regression"), error, backGrid);
        return;
    }
    const RegressionResult r = regression(kind, xy, freq);
    if (!r.ok) {
        showErrorText(QStringLiteral("Regression"), QStringLiteral("Regression nicht möglich. Passende Daten prüfen."), backGrid);
        return;
    }
    QStringList lines;
    lines << r.equation;
    lines << QStringLiteral("a = %1").arg(fmt(r.a));
    lines << QStringLiteral("b = %1").arg(fmt(r.b));
    if (kind.startsWith(QStringLiteral("quad")))
        lines << QStringLiteral("c = %1").arg(fmt(r.c));
    lines << QStringLiteral("r = %1").arg(fmt(r.r));
    openText(QStringLiteral("Regression"), lines, backGrid);
}

void CasioCalculator::Impl::openDistribution()
{
    const QStringList kinds = {"Normal PD", "Normal CD", "Inverse Normal", "Binomial PD", "Binomial CD",
                               "Poisson PD", "Poisson CD"};
    std::vector<MenuItemDef> items;
    for (const QString &k : kinds)
        items.push_back({k, QString(), [this, k] { openDistributionForm(k); }});
    openMenu(QStringLiteral("Verteilung"), std::move(items), [this] { openHome(); });
}

void CasioCalculator::Impl::openDistributionForm(const QString &kind)
{
    FormData f;
    f.title = kind;
    f.onBack = [this] { openDistribution(); };
    if (kind == QStringLiteral("Normal PD")) {
        f.fields = {{"x", "0", 1}, {"σ", "1", 1}, {"μ", "0", 1}};
        f.onSubmit = [this](FormData &ff) {
            bool ok = false;
            const auto x = parseNumber(ff.fields[0].value, &ectx, &ok);
            const auto s = ok ? parseNumber(ff.fields[1].value, &ectx, &ok) : std::nullopt;
            const auto m = ok ? parseNumber(ff.fields[2].value, &ectx, &ok) : std::nullopt;
            if (!ok || !x || !s || !m || *s <= 0) {
                ff.error = QStringLiteral("Ungültige Eingabe (σ > 0)");
                return false;
            }
            const long double z = (*x - *m) / *s;
            const long double val = static_cast<long double>(Engine::normPdf(static_cast<double>(z))) / *s;
            openText(QStringLiteral("Normal PD"), {QStringLiteral("P = %1").arg(fmt(val))}, [this] { openDistribution(); });
            return true;
        };
    } else if (kind == QStringLiteral("Normal CD")) {
        f.fields = {{"lower", "-1", 2}, {"upper", "1", 2}, {"σ", "1", 1}, {"μ", "0", 1}};
        f.onSubmit = [this](FormData &ff) {
            bool ok = false;
            const auto lo = parseNumber(ff.fields[0].value, &ectx, &ok);
            const auto hi = ok ? parseNumber(ff.fields[1].value, &ectx, &ok) : std::nullopt;
            const auto s = ok ? parseNumber(ff.fields[2].value, &ectx, &ok) : std::nullopt;
            const auto m = ok ? parseNumber(ff.fields[3].value, &ectx, &ok) : std::nullopt;
            if (!ok || !lo || !hi || !s || !m || *s <= 0) {
                ff.error = QStringLiteral("Ungültige Eingabe (σ > 0)");
                return false;
            }
            const double zl = static_cast<double>((*lo - *m) / *s);
            const double zh = static_cast<double>((*hi - *m) / *s);
            const double val = (*lo <= -1e90L ? 0.0 : Engine::normCdf(zl)) - (*hi >= 1e90L ? 0.0 : Engine::normCdf(zh));
            openText(QStringLiteral("Normal CD"), {QStringLiteral("P = %1").arg(fmt(std::abs(val)))}, [this] { openDistribution(); });
            return true;
        };
    } else if (kind == QStringLiteral("Inverse Normal")) {
        f.fields = {{"area", "0.5", 3}, {"σ", "1", 1}, {"μ", "0", 1}};
        f.onSubmit = [this](FormData &ff) {
            bool ok = false;
            const auto p = parseNumber(ff.fields[0].value, &ectx, &ok);
            const auto s = ok ? parseNumber(ff.fields[1].value, &ectx, &ok) : std::nullopt;
            const auto m = ok ? parseNumber(ff.fields[2].value, &ectx, &ok) : std::nullopt;
            if (!ok || !p || !s || !m || *p <= 0 || *p >= 1 || *s <= 0) {
                ff.error = QStringLiteral("0 < area < 1 und σ > 0");
                return false;
            }
            const long double val = *m + *s * static_cast<long double>(Engine::invNorm(static_cast<double>(*p)));
            openText(QStringLiteral("Inverse Normal"), {QStringLiteral("x = %1").arg(fmt(val))}, [this] { openDistribution(); });
            return true;
        };
    } else if (kind == QStringLiteral("Binomial PD") || kind == QStringLiteral("Binomial CD")) {
        const bool cd = kind == QStringLiteral("Binomial CD");
        f.fields = {{"x", "0", 1}, {"N", "1", 1}, {"p", "0.5", 3}};
        const QString kname = kind;
        f.onSubmit = [this, kname, cd](FormData &ff) {
            bool ok = false;
            const auto x = parseNumber(ff.fields[0].value, &ectx, &ok);
            const auto n = ok ? parseNumber(ff.fields[1].value, &ectx, &ok) : std::nullopt;
            const auto p = ok ? parseNumber(ff.fields[2].value, &ectx, &ok) : std::nullopt;
            if (!ok || !x || !n || !p || *n < 0 || *n > 1000 || std::abs(*n - std::round(*n)) > 1e-9L
                || *p < 0 || *p > 1 || *x < 0) {
                ff.error = QStringLiteral("0 ≤ p ≤ 1, x ≥ 0, N ganzzahlig");
                return false;
            }
            const int N = int(std::llround(*n));
            const int xmax = std::clamp(int(std::llround(*x)), 0, N);
            long double val = 0;
            auto pmf = [&](int k) {
                const long double comb = static_cast<long double>(Engine::nCr(N, k));
                return comb * std::pow(*p, k) * std::pow(1 - *p, N - k);
            };
            if (std::llround(*x) > N) {
                val = 0;
            } else if (!cd) {
                val = pmf(int(std::llround(*x)));
            } else {
                for (int k = 0; k <= xmax; ++k)
                    val += pmf(k);
            }
            openText(kname, {QStringLiteral("P = %1").arg(fmt(val))}, [this] { openDistribution(); });
            return true;
        };
    } else {
        const bool cd = kind == QStringLiteral("Poisson CD");
        f.fields = {{"x", "0", 1}, {"λ", "1", 1}};
        const QString kname = kind;
        f.onSubmit = [this, kname, cd](FormData &ff) {
            bool ok = false;
            const auto x = parseNumber(ff.fields[0].value, &ectx, &ok);
            const auto lam = ok ? parseNumber(ff.fields[1].value, &ectx, &ok) : std::nullopt;
            if (!ok || !x || !lam || *lam <= 0 || *x < 0 || std::abs(*x - std::round(*x)) > 1e-9L) {
                ff.error = QStringLiteral("x ≥ 0 ganzzahlig, λ > 0");
                return false;
            }
            const int X = int(std::llround(*x));
            long double val = 0;
            auto pmf = [&](int k) {
                long double fact = static_cast<long double>(Engine::gamma(k + 1.0L));
                return std::exp(-*lam) * std::pow(*lam, k) / fact;
            };
            if (cd) {
                for (int k = 0; k <= X; ++k)
                    val += pmf(k);
            } else {
                val = pmf(X);
            }
            openText(kname, {QStringLiteral("P = %1").arg(fmt(val))}, [this] { openDistribution(); });
            return true;
        };
    }
    openForm(std::move(f));
}

void CasioCalculator::Impl::openTableForm()
{
    auto num = [](long double v) { return stripTrailingZeros(QString::number(static_cast<double>(v), 'g', 12)); };
    FormData f;
    f.title = QStringLiteral("Wertetab.");
    f.fields = {{"f(x) =", table.fExpr, int(table.fExpr.size())},
                {"g(x) =", table.gExpr, int(table.gExpr.size())},
                {"Start", num(table.start), int(num(table.start).size())},
                {"Ende", num(table.end), int(num(table.end).size())},
                {"Schritt", num(table.step), int(num(table.step).size())}};
    f.onBack = [this] { openHome(); };
    f.onSubmit = [this](FormData &ff) { return submitTable(ff); };
    openForm(std::move(f));
}

bool CasioCalculator::Impl::submitTable(FormData &f)
{
    const QString fEx = f.fields[0].value.trimmed();
    const QString gEx = f.fields[1].value.trimmed();
    if (fEx.isEmpty() && gEx.isEmpty()) {
        f.error = QStringLiteral("f(x) oder g(x) eingeben");
        return false;
    }
    EvalContext pc = ectx;
    pc.allowComplex = false;
    bool ok = false;
    const auto start = parseNumber(f.fields[2].value, &pc, &ok);
    const auto end = ok ? parseNumber(f.fields[3].value, &pc, &ok) : std::nullopt;
    const auto step = ok ? parseNumber(f.fields[4].value, &pc, &ok) : std::nullopt;
    if (!ok || !start || !end || !step || *step == 0 || std::abs(*step) < 1e-15L) {
        f.error = QStringLiteral("Ungültiger Bereich oder Schritt");
        return false;
    }
    if (std::abs(*end - *start) / std::abs(*step) > 1000) {
        f.error = QStringLiteral("Bereich zu groß (max. 45 Zeilen)");
        return false;
    }
    table.fExpr = fEx;
    table.gExpr = gEx;
    table.start = *start;
    table.end = *end;
    table.step = *step;
    GridData g;
    g.kind = GridData::Kind::ReadOnlyTable;
    g.title = QStringLiteral("Wertetab.");
    g.readOnly = true;
    g.headers = {"x", "f(x)", "g(x)"};
    EvalContext ec = ectx;
    ec.angle = settings.angle;
    ec.allowComplex = false;
    for (int i = 0; i < 45; ++i) {
        const long double x = *start + i * (*step);
        if ((*step > 0 && x > *end + std::abs(*step) * 1e-9L) || (*step < 0 && x < *end - std::abs(*step) * 1e-9L))
            break;
        std::vector<QString> row;
        row.push_back(fmt(x));
        auto cell = [&](const QString &expr) {
            if (expr.trimmed().isEmpty())
                return QStringLiteral("-");
            ec.x = {x, 0};
            const EvalResult r = Engine::evaluate(expr, ec);
            if (!r.ok)
                return QStringLiteral("FEHLER");
            return formatResult(r.value, settings).decimal;
        };
        row.push_back(cell(fEx));
        row.push_back(cell(gEx));
        g.cells.push_back(row);
    }
    if (g.cells.empty()) {
        f.error = QStringLiteral("Keine Werte im Bereich");
        return false;
    }
    g.onBack = [this] { openTableForm(); };
    openGrid(std::move(g));
    return true;
}

void CasioCalculator::Impl::openSpreadsheet()
{
    GridData g;
    g.kind = GridData::Kind::Spreadsheet;
    g.title = QStringLiteral("Tabellenk.");
    g.headers = {"A", "B", "C", "D", "E"};
    for (int r = 0; r < 20; ++r) {
        g.cells.push_back(std::vector<QString>(5));
        g.rowLabels << QString::number(r + 1);
    }
    g.onBack = [this] { openHome(); };
    g.onTools = [this](GridData &) { openSpreadsheetTools(); };
    openGrid(std::move(g));
}

QString CasioCalculator::Impl::evaluateCell(const GridData &g, int row, int col, QSet<int> &visiting) const
{
    if (row < 0 || col < 0 || row >= int(g.cells.size()) || col >= int(g.cells[row].size()))
        return QStringLiteral("0");
    const QString raw = g.cells[row][col].trimmed();
    if (raw.isEmpty())
        return QStringLiteral("0");
    if (!raw.startsWith(QLatin1Char('='))) {
        EvalContext c = ectx;
        c.angle = settings.angle;
        c.allowComplex = false;
        const auto n = parseNumber(raw, &c);
        if (n)
            return QString::number(static_cast<double>(*n), 'g', 14);
        return raw;
    }
    const int key = row * 100 + col;
    if (visiting.contains(key))
        return QStringLiteral("FEHLER");
    visiting.insert(key);
    QString formula = raw.mid(1);
    auto colIndex = [](QChar c) { return c.unicode() - 'A'; };
    // Range functions: SUM(A1:B2), AVERAGE, MIN, MAX, COUNT, PRODUCT.
    QRegularExpression rangeRe(QStringLiteral("(?i)\\b(SUM|AVERAGE|AVG|MIN|MAX|COUNT|PRODUCT)\\s*\\(\\s*([A-E])(\\d{1,2})\\s*:\\s*([A-E])(\\d{1,2})\\s*\\)"));
    for (;;) {
        const auto m = rangeRe.match(formula);
        if (!m.hasMatch())
            break;
        const QString fn = m.captured(1).toUpper();
        const int c1 = colIndex(m.captured(2).at(0)), r1 = m.captured(3).toInt() - 1;
        const int c2 = colIndex(m.captured(4).at(0)), r2 = m.captured(5).toInt() - 1;
        const int rlo = std::min(r1, r2), rhi = std::max(r1, r2), clo = std::min(c1, c2), chi = std::max(c1, c2);
        long double total = 0, product = 1;
        int count = 0;
        bool bad = false;
        for (int r = rlo; r <= rhi && !bad; ++r) {
            for (int c = clo; c <= chi; ++c) {
                const QString v = evaluateCell(g, r, c, visiting);
                bool ok = false;
                const auto n = parseNumber(v, &ectx, &ok);
                if (!ok) {
                    bad = true;
                    break;
                }
                total += *n;
                product *= *n;
                ++count;
            }
        }
        QString repl;
        if (bad)
            repl = QStringLiteral("0/0"); // forces an error in the outer evaluation
        else if (fn == QStringLiteral("SUM"))
            repl = QString::number(static_cast<double>(total), 'g', 14);
        else if (fn == QStringLiteral("AVERAGE") || fn == QStringLiteral("AVG"))
            repl = count ? QString::number(static_cast<double>(total / count), 'g', 14) : QStringLiteral("0/0");
        else if (fn == QStringLiteral("PRODUCT"))
            repl = QString::number(static_cast<double>(product), 'g', 14);
        else if (fn == QStringLiteral("COUNT"))
            repl = QString::number(count);
        else
            repl = QStringLiteral("0");
        if (fn == QStringLiteral("MIN") || fn == QStringLiteral("MAX")) {
            bool first = true;
            long double best = 0;
            for (int r = rlo; r <= rhi; ++r)
                for (int c = clo; c <= chi; ++c) {
                    bool ok = false;
                    const auto n = parseNumber(evaluateCell(g, r, c, visiting), &ectx, &ok);
                    if (ok && (first || (fn == QStringLiteral("MIN") ? *n < best : *n > best))) {
                        best = *n;
                        first = false;
                    }
                }
            repl = QString::number(static_cast<double>(best), 'g', 14);
        }
        formula.replace(m.capturedStart(), m.capturedLength(), QStringLiteral("(") + repl + QStringLiteral(")"));
    }
    // Replace single cell references such as A1, C12.
    QRegularExpression refRe(QStringLiteral("\\b([A-E])(\\d{1,2})\\b"));
    QString expanded;
    int last = 0;
    auto it = refRe.globalMatch(formula);
    bool badRef = false;
    while (it.hasNext()) {
        const auto m = it.next();
        expanded += formula.mid(last, m.capturedStart() - last);
        const int c = colIndex(m.captured(1).at(0));
        const int r = m.captured(2).toInt() - 1;
        if (r < 0 || r >= int(g.cells.size())) {
            badRef = true;
            break;
        }
        const QString v = evaluateCell(g, r, c, visiting);
        bool ok = false;
        const auto n = parseNumber(v, &ectx, &ok);
        if (!ok) {
            badRef = true;
            break;
        }
        expanded += QStringLiteral("(") + QString::number(static_cast<double>(*n), 'g', 14) + QStringLiteral(")");
        last = m.capturedEnd();
    }
    visiting.remove(key);
    if (badRef)
        return QStringLiteral("FEHLER");
    expanded += formula.mid(last);
    EvalContext c = ectx;
    c.angle = settings.angle;
    c.allowComplex = false;
    const EvalResult r = Engine::evaluate(expanded, c);
    if (!r.ok || !r.value.isReal(1e-10L))
        return QStringLiteral("FEHLER");
    return QString::number(static_cast<double>(r.value.re), 'g', 12);
}

QString CasioCalculator::Impl::cellDisplay(const GridData &g, int row, int col) const
{
    if (row < 0 || row >= int(g.cells.size()) || col < 0 || col >= int(g.cells[row].size()))
        return QString();
    if (g.kind == GridData::Kind::Spreadsheet) {
        const QString raw = g.cells[row][col];
        if (raw.trimmed().isEmpty())
            return QString();
        if (!raw.trimmed().startsWith(QLatin1Char('=')))
            return raw;
        QSet<int> visiting;
        return evaluateCell(g, row, col, visiting);
    }
    return g.cells[row][col];
}

void CasioCalculator::Impl::openSpreadsheetTools()
{
    auto backGrid = [this] { view = View::Grid; update(); };
    auto items = std::vector<MenuItemDef> {
        {QStringLiteral("Zelle löschen"), QString(), [this, backGrid] {
             if (grid.selRow < int(grid.cells.size()) && grid.selCol < int(grid.cells[grid.selRow].size()))
                 grid.cells[grid.selRow][grid.selCol].clear();
             backGrid();
         }},
        {QStringLiteral("Alles löschen"), QString(), [this, backGrid] {
             for (auto &row : grid.cells)
                 for (auto &cell : row)
                     cell.clear();
             backGrid();
         }},
        {QStringLiteral("Formel-Hilfe"), QString(), [this, backGrid] {
             showMessage(QStringLiteral("Formeln"),
                         QStringLiteral("Formel mit = beginnen.\nBeispiele:\n=A1+B1*2\n=SUM(A1:A5)\n=AVERAGE(A1:A5)\n=MIN(A1:A5), =MAX(A1:A5)\n=COUNT(A1:A5), =PRODUCT(A1:A5)\nZellbezug: Spalte A-E, Zeile 1-20"),
                         backGrid);
         }}
    };
    openMenu(QStringLiteral("TOOLS"), std::move(items), backGrid);
}

void CasioCalculator::Impl::openEquationMenu()
{
    auto backEq = [this] { openEquationMenu(); };
    auto items = std::vector<MenuItemDef> {
        {QStringLiteral("Simultane Gleichungen"), QStringLiteral("2–4 Unbekannte"), [this, backEq] {
             std::vector<MenuItemDef> sub;
             for (int n = 2; n <= 4; ++n)
                 sub.push_back({QStringLiteral("%1 Unbekannte").arg(n), QString(), [this, n] { openSimultaneous(n); }});
             openMenu(QStringLiteral("Simultane Gl."), std::move(sub), backEq);
         }},
        {QStringLiteral("Polynom-Gleichung"), QStringLiteral("Grad 2–4"), [this, backEq] {
             std::vector<MenuItemDef> sub;
             for (int d = 2; d <= 4; ++d)
                 sub.push_back({QStringLiteral("Grad %1").arg(d), QString(), [this, d] { openPoly(d); }});
             openMenu(QStringLiteral("Polynom-Gleichung"), std::move(sub), backEq);
         }},
        {QStringLiteral("Allgemeine Lösung"), QStringLiteral("Newton"), [this] { openGeneralSolver(); }}
    };
    openMenu(QStringLiteral("Gleichung"), std::move(items), [this] { openHome(); });
}

void CasioCalculator::Impl::openSimultaneous(int n)
{
    GridData g;
    g.title = QStringLiteral("Gleichungssystem");
    static const char *vars[] = {"x", "y", "z", "w"};
    for (int i = 0; i < n; ++i)
        g.headers << QString::fromLatin1(vars[i]);
    g.headers << QStringLiteral("= b");
    for (int r = 0; r < n; ++r) {
        g.cells.push_back(std::vector<QString>(n + 1));
        g.rowLabels << QStringLiteral("Gl %1").arg(r + 1);
    }
    g.finishOnLastCell = true;
    g.onBack = [this] { openEquationMenu(); };
    auto solve = [this, n](GridData &gg) {
        EvalContext c = ectx;
        c.allowComplex = false;
        std::vector<std::vector<long double>> a(n, std::vector<long double>(n));
        std::vector<long double> b(n);
        for (int r = 0; r < n; ++r) {
            for (int col = 0; col < n + 1; ++col) {
                const QString txt = gg.cells[r][col].trimmed();
                bool ok = false;
                const auto v = parseNumber(txt.isEmpty() ? QStringLiteral("0") : txt, &c, &ok);
                if (!ok) {
                    showErrorText(QStringLiteral("Gleichungssystem"), QStringLiteral("Ungültiger Wert in Zeile %1").arg(r + 1),
                                  [this] { view = View::Grid; update(); });
                    return;
                }
                if (col < n)
                    a[r][col] = *v;
                else
                    b[r] = *v;
            }
        }
        std::vector<long double> sol;
        QString err;
        if (!solveLinearSystem(a, b, sol, err)) {
            openText(QStringLiteral("Gleichungssystem"), {err}, [this] { openEquationMenu(); });
            return;
        }
        QStringList lines;
        for (int i = 0; i < n; ++i)
            lines << QStringLiteral("%1 = %2").arg(QString::fromLatin1(vars[i]), fmt(sol[i]));
        openText(QStringLiteral("Gleichungssystem"), lines, [this] { openEquationMenu(); });
    };
    g.onSubmit = solve;
    g.onTools = solve;
    openGrid(std::move(g));
}

void CasioCalculator::Impl::openPoly(int degree)
{
    FormData f;
    f.title = QStringLiteral("Polynom-Gleichung");
    for (int i = degree; i >= 0; --i) {
        const QString label = i == 0 ? QStringLiteral("Konstante") : (i == 1 ? QStringLiteral("x") : QStringLiteral("x^%1").arg(i));
        f.fields.push_back({label, QString(), 0});
    }
    f.onBack = [this] { openEquationMenu(); };
    f.onSubmit = [this, degree](FormData &ff) {
        EvalContext c = ectx;
        c.allowComplex = false;
        std::vector<long double> coeffs;
        for (int i = 0; i < int(ff.fields.size()); ++i) {
            const QString txt = ff.fields[i].value.trimmed();
            bool ok = false;
            const auto v = parseNumber(txt, &c, &ok);
            if (!ok) {
                ff.error = QStringLiteral("Koeffizient %1 ungültig").arg(i + 1);
                return false;
            }
            coeffs.push_back(*v);
        }
        if (std::abs(coeffs.front()) < 1e-18L) {
            ff.error = QStringLiteral("Leitkoeffizient darf nicht 0 sein");
            return false;
        }
        const PolyResult pr = polynomialRoots(coeffs);
        if (!pr.ok) {
            ff.error = pr.error.isEmpty() ? QStringLiteral("Keine Lösung") : pr.error;
            return false;
        }
        QStringList lines;
        for (size_t i = 0; i < pr.roots.size(); ++i)
            lines << QStringLiteral("x%1 = %2").arg(int(i + 1)).arg(fmtComplex(pr.roots[i]));
        openText(QStringLiteral("Grad %1").arg(degree), lines, [this] { openEquationMenu(); });
        return true;
    };
    openForm(std::move(f));
}

void CasioCalculator::Impl::openGeneralSolver()
{
    FormData f;
    f.title = QStringLiteral("Allgemeine Lösung");
    f.fields = {{"f(x) oder Gleichung", QStringLiteral("x²-2=0"), 0}, {"Startwert x", QStringLiteral("1"), 1}};
    f.fields[0].cursor = f.fields[0].value.size();
    f.onBack = [this] { openEquationMenu(); };
    f.onSubmit = [this](FormData &ff) {
        const QString expr = ff.fields[0].value.trimmed();
        if (expr.isEmpty()) {
            ff.error = QStringLiteral("Gleichung eingeben");
            return false;
        }
        EvalContext c = ectx;
        c.angle = settings.angle;
        c.allowComplex = settings.complexResult;
        bool ok = false;
        const auto guess = parseNumber(ff.fields[1].value, &c, &ok);
        if (!ok || !guess) {
            ff.error = QStringLiteral("Startwert ungültig");
            return false;
        }
        bool converged = false;
        const EvalResult r = Engine::solveEquation(expr, static_cast<double>(*guess), c, &converged);
        if (!r.ok || !converged) {
            ff.error = r.error.isEmpty() ? QStringLiteral("Keine Lösung gefunden") : r.error;
            return false;
        }
        openText(QStringLiteral("Allgemeine Lösung"), {QStringLiteral("x = %1").arg(fmtComplex(r.value))},
                 [this] { openEquationMenu(); });
        return true;
    };
    openForm(std::move(f));
}

void CasioCalculator::Impl::openInequalityMenu()
{
    std::vector<MenuItemDef> sub;
    for (int d = 2; d <= 4; ++d)
        sub.push_back({QStringLiteral("Grad %1").arg(d), QString(), [this, d] { openInequalityDegree(d); }});
    openMenu(QStringLiteral("Ungleichung"), std::move(sub), [this] { openHome(); });
}

void CasioCalculator::Impl::openInequalityDegree(int degree)
{
    auto back = [this] { openInequalityMenu(); };
    auto items = std::vector<MenuItemDef> {
        {QStringLiteral("> 0"), QStringLiteral("größer als 0"), [this, degree, back] { openInequalityRelation(degree, 0); }},
        {QStringLiteral("< 0"), QStringLiteral("kleiner als 0"), [this, degree, back] { openInequalityRelation(degree, 1); }},
        {QStringLiteral("≥ 0"), QStringLiteral("größer oder gleich"), [this, degree, back] { openInequalityRelation(degree, 2); }},
        {QStringLiteral("≤ 0"), QStringLiteral("kleiner oder gleich"), [this, degree, back] { openInequalityRelation(degree, 3); }}
    };
    openMenu(QStringLiteral("Ungleichung"), std::move(items), back);
}

void CasioCalculator::Impl::openInequalityRelation(int degree, int relation)
{
    const char *rels[] = {">", "<", "≥", "≤"};
    FormData f;
    f.title = QStringLiteral("Ungleichung  (%1)").arg(QString::fromUtf8(rels[relation]));
    for (int i = degree; i >= 0; --i) {
        const QString label = i == 0 ? QStringLiteral("Konstante") : (i == 1 ? QStringLiteral("x") : QStringLiteral("x^%1").arg(i));
        f.fields.push_back({label, QString(), 0});
    }
    f.onBack = [this] { openInequalityMenu(); };
    f.onSubmit = [this, relation](FormData &ff) {
        EvalContext c = ectx;
        c.allowComplex = false;
        std::vector<long double> coeffs;
        for (int i = 0; i < int(ff.fields.size()); ++i) {
            bool ok = false;
            const auto v = parseNumber(ff.fields[i].value, &c, &ok);
            if (!ok) {
                ff.error = QStringLiteral("Koeffizient %1 ungültig").arg(i + 1);
                return false;
            }
            coeffs.push_back(*v);
        }
        if (std::abs(coeffs.front()) < 1e-18L) {
            ff.error = QStringLiteral("Leitkoeffizient darf nicht 0 sein");
            return false;
        }
        const char *rels[] = {">", "<", "≥", "≤"};
        const QString result = formatInequality(coeffs, QString::fromUtf8(rels[relation]), settings);
        openText(QStringLiteral("Ungleichung"), wrapText(result, 32), [this] { openInequalityMenu(); });
        return true;
    };
    openForm(std::move(f));
}

// ===========================================================================
// Matrix, Vector, Ratio, Math Box
// ===========================================================================

void CasioCalculator::Impl::showMatrix(const QString &title, const Matrix &m, std::function<void()> back)
{
    openText(title, formatMatrix(m, settings).split(QLatin1Char('\n')), std::move(back));
}

void CasioCalculator::Impl::openMatrixMenu()
{
    static const char *names[] = {"A", "B", "C", "D"};
    std::vector<MenuItemDef> items;
    for (int i = 0; i < 4; ++i) {
        const Matrix &m = matrix.mats[i];
        const QString detail = m.empty() ? QStringLiteral("leer") : QStringLiteral("%1×%2").arg(m.rows).arg(m.cols);
        const int idx = i;
        items.push_back({QStringLiteral("Mat%1 bearbeiten").arg(QString::fromLatin1(names[i])), detail, [this, idx] {
                            if (matrix.mats[idx].empty())
                                openMatrixDimensions(idx);
                            else
                                openMatrixEdit(idx, matrix.mats[idx].rows, matrix.mats[idx].cols);
                        }});
    }
    items.push_back({QStringLiteral("Matrixrechnung"), QStringLiteral("Rechnen"), [this] { openMatrixOps(); }});
    items.push_back({QStringLiteral("Identität"), QStringLiteral("Einheitsmatrix"), [this] { openMatrixIdentity(); }});
    items.push_back({QStringLiteral("Matrix neu definieren"), QStringLiteral("Größe wählen"), [this] {
                         std::vector<MenuItemDef> sub;
                         for (int i = 0; i < 4; ++i) {
                             const int idx = i;
                             sub.push_back({QStringLiteral("Mat%1").arg(QString::fromLatin1(names[i])), QString(), [this, idx] { openMatrixDimensions(idx); }});
                         }
                         openMenu(QStringLiteral("Matrix definieren"), std::move(sub), [this] { openMatrixMenu(); });
                     }});
    openMenu(QStringLiteral("Matrix"), std::move(items), [this] { openHome(); });
}

void CasioCalculator::Impl::openMatrixDimensions(int index)
{
    static const char *names[] = {"A", "B", "C", "D"};
    std::vector<MenuItemDef> rows;
    for (int r = 1; r <= 4; ++r)
        rows.push_back({QStringLiteral("%1 Zeilen").arg(r), QString(), [this, index, r] {
                            std::vector<MenuItemDef> cols;
                            for (int c = 1; c <= 4; ++c)
                                cols.push_back({QStringLiteral("%1 Spalten").arg(c), QString(), [this, index, r, c] {
                                                    openMatrixEdit(index, r, c);
                                                }});
                            openMenu(QStringLiteral("Spalten (Mat%1)").arg(QString::fromLatin1(names[index])), std::move(cols),
                                     [this] { openMatrixMenu(); });
                        }});
    openMenu(QStringLiteral("Zeilen (Mat%1)").arg(QString::fromLatin1(names[index])), std::move(rows),
             [this] { openMatrixMenu(); });
}

void CasioCalculator::Impl::openMatrixEdit(int index, int rows, int cols)
{
    static const char *names[] = {"A", "B", "C", "D"};
    GridData g;
    g.kind = GridData::Kind::MatrixEdit;
    g.title = QStringLiteral("Mat%1 bearbeiten").arg(QString::fromLatin1(names[index]));
    for (int c = 0; c < cols; ++c)
        g.headers << QString::number(c + 1);
    for (int r = 0; r < rows; ++r) {
        g.cells.push_back(std::vector<QString>(cols));
        g.rowLabels << QString::number(r + 1);
        if (!matrix.mats[index].empty() && r < matrix.mats[index].rows) {
            for (int c = 0; c < cols && c < matrix.mats[index].cols; ++c) {
                const Complex v = matrix.mats[index].a[r][c];
                if (std::abs(v.re) > 1e-14L || std::abs(v.im) > 1e-14L)
                    g.cells[r][c] = fmtComplex(v);
            }
        }
    }
    g.finishOnLastCell = true;
    g.onBack = [this] { openMatrixMenu(); };
    auto store = [this, index, rows, cols](GridData &gg) {
        EvalContext c = ectx;
        c.angle = settings.angle;
        c.allowComplex = settings.complexResult;
        Matrix m;
        m.resize(rows, cols);
        for (int r = 0; r < rows; ++r) {
            for (int cc = 0; cc < cols; ++cc) {
                const QString txt = gg.cells[r][cc].trimmed();
                if (txt.isEmpty())
                    continue;
                const EvalResult ev = Engine::evaluate(txt, c);
                if (!ev.ok) {
                    showErrorText(QStringLiteral("Matrix"), QStringLiteral("Ungültiger Wert in Zeile %1, Spalte %2").arg(r + 1).arg(cc + 1),
                                  [this] { view = View::Grid; update(); });
                    return;
                }
                m.a[r][cc] = ev.value;
            }
        }
        matrix.mats[index] = m;
        openMatrixMenu();
    };
    g.onSubmit = store;
    g.onTools = store;
    openGrid(std::move(g));
}

void CasioCalculator::Impl::openMatrixOps()
{
    auto back = [this] { openMatrixOps(); };
    auto items = std::vector<MenuItemDef> {
        {QStringLiteral("MatA + MatB"), QString(), [this] { openMatrixBinary(QStringLiteral("add")); }},
        {QStringLiteral("MatA − MatB"), QString(), [this] { openMatrixBinary(QStringLiteral("sub")); }},
        {QStringLiteral("MatA × MatB"), QString(), [this] { openMatrixBinary(QStringLiteral("mul")); }},
        {QStringLiteral("s × MatA"), QString(), [this] { openMatrixBinary(QStringLiteral("scalar")); }},
        {QStringLiteral("det(MatA)"), QString(), [this] { openMatrixUnary(QStringLiteral("det")); }},
        {QStringLiteral("MatA⁻¹"), QString(), [this] { openMatrixUnary(QStringLiteral("inv")); }},
        {QStringLiteral("MatAᵀ"), QString(), [this] { openMatrixUnary(QStringLiteral("transpose")); }},
        {QStringLiteral("RREF(MatA)"), QString(), [this] { openMatrixUnary(QStringLiteral("rref")); }},
        {QStringLiteral("Identität"), QString(), [this] { openMatrixIdentity(); }}
    };
    openMenu(QStringLiteral("Matrixrechnung"), std::move(items), back);
}

void CasioCalculator::Impl::openMatrixBinary(const QString &op)
{
    FormData f;
    f.title = op == QStringLiteral("add") ? QStringLiteral("A + B")
            : op == QStringLiteral("sub") ? QStringLiteral("A − B")
            : op == QStringLiteral("mul") ? QStringLiteral("A × B")
                                            : QStringLiteral("s × A");
    if (op == QStringLiteral("scalar")) {
        f.fields = {{"Matrix (A–D)", QStringLiteral("A"), 1}, {"Skalar s", QStringLiteral("2"), 1}};
    } else {
        f.fields = {{"Matrix 1 (A–D)", QStringLiteral("A"), 1}, {"Matrix 2 (A–D)", QStringLiteral("B"), 1}};
    }
    f.onBack = [this] { openMatrixOps(); };
    f.onSubmit = [this, op](FormData &ff) {
        auto indexOf = [&](const QString &txt, int *idx) -> bool {
            const QString t = txt.trimmed().toUpper();
            if (t.size() == 1 && t.at(0) >= QLatin1Char('A') && t.at(0) <= QLatin1Char('D')) {
                *idx = t.at(0).unicode() - 'A';
                return true;
            }
            return false;
        };
        int i1 = -1, i2 = -1;
        if (!indexOf(ff.fields[0].value, &i1) || matrix.mats[i1].empty()) {
            ff.error = QStringLiteral("Matrix A–D eingeben (nicht leer)");
            return false;
        }
        if (op == QStringLiteral("scalar")) {
            bool ok = false;
            const Complex s = parseComplexField(ff.fields[1].value, &ok);
            if (!ok) {
                ff.error = QStringLiteral("Skalar ungültig");
                return false;
            }
            showMatrix(QStringLiteral("s × Mat%1").arg(QChar('A' + i1)), scalarMatrix(matrix.mats[i1], s),
                       [this] { openMatrixOps(); });
            return true;
        }
        if (!indexOf(ff.fields[1].value, &i2) || matrix.mats[i2].empty()) {
            ff.error = QStringLiteral("Zweite Matrix A–D eingeben (nicht leer)");
            return false;
        }
        const Matrix &a = matrix.mats[i1], &b = matrix.mats[i2];
        bool ok = false;
        Matrix result;
        if (op == QStringLiteral("add"))
            result = addMatrix(a, b, false, &ok);
        else if (op == QStringLiteral("sub"))
            result = addMatrix(a, b, true, &ok);
        else
            result = multiplyMatrix(a, b, &ok);
        if (!ok) {
            ff.error = (op == QStringLiteral("mul")) ? QStringLiteral("Spalten(Mat1) ≠ Zeilen(Mat2)")
                                                      : QStringLiteral("Dimensionen passen nicht");
            return false;
        }
        showMatrix(QStringLiteral("Ergebnis"), result, [this] { openMatrixOps(); });
        return true;
    };
    openForm(std::move(f));
}

void CasioCalculator::Impl::openMatrixUnary(const QString &op)
{
    FormData f;
    f.title = op == QStringLiteral("det") ? QStringLiteral("Determinante")
            : op == QStringLiteral("inv") ? QStringLiteral("Inverse")
            : op == QStringLiteral("transpose") ? QStringLiteral("Transponierte")
                                                  : QStringLiteral("RREF");
    f.fields = {{"Matrix (A–D)", QStringLiteral("A"), 1}};
    f.onBack = [this] { openMatrixOps(); };
    f.onSubmit = [this, op](FormData &ff) {
        const QString t = ff.fields[0].value.trimmed().toUpper();
        if (t.size() != 1 || t.at(0) < QLatin1Char('A') || t.at(0) > QLatin1Char('D')) {
            ff.error = QStringLiteral("Matrix A–D eingeben");
            return false;
        }
        const int idx = t.at(0).unicode() - 'A';
        const Matrix &m = matrix.mats[idx];
        if (m.empty()) {
            ff.error = QStringLiteral("Matrix ist leer");
            return false;
        }
        const QString name = QStringLiteral("Mat") + t;
        if (op == QStringLiteral("transpose")) {
            showMatrix(QStringLiteral("%1ᵀ").arg(name), m.transpose(), [this] { openMatrixOps(); });
            return true;
        }
        if (op == QStringLiteral("det")) {
            bool ok = false;
            const Complex det = m.determinant(&ok);
            if (!ok) {
                ff.error = QStringLiteral("Nur quadratische Matrizen");
                return false;
            }
            openText(QStringLiteral("det(%1)").arg(name), {QStringLiteral("det = %1").arg(fmtComplex(det))},
                     [this] { openMatrixOps(); });
            return true;
        }
        bool ok = false;
        if (op == QStringLiteral("inv")) {
            const Matrix inv = m.inverse(&ok);
            if (!ok) {
                ff.error = QStringLiteral("Matrix ist nicht invertierbar");
                return false;
            }
            showMatrix(QStringLiteral("%1⁻¹").arg(name), inv, [this] { openMatrixOps(); });
        } else {
            showMatrix(QStringLiteral("RREF(%1)").arg(name), m.rref(&ok), [this] { openMatrixOps(); });
        }
        return true;
    };
    openForm(std::move(f));
}

void CasioCalculator::Impl::openMatrixIdentity()
{
    FormData f;
    f.title = QStringLiteral("Identität");
    f.fields = {{"Größe n (1–4)", QStringLiteral("2"), 1}};
    f.onBack = [this] { openMatrixOps(); };
    f.onSubmit = [this](FormData &ff) {
        bool ok = false;
        const auto n = parseNumber(ff.fields[0].value, &ectx, &ok);
        if (!ok || !n || std::abs(*n - std::round(*n)) > 1e-9L || *n < 1 || *n > 4) {
            ff.error = QStringLiteral("n muss 1 bis 4 sein");
            return false;
        }
        showMatrix(QStringLiteral("Identität"), identityMatrix(int(std::llround(*n))), [this] { openMatrixOps(); });
        return true;
    };
    openForm(std::move(f));
}

void CasioCalculator::Impl::showVector(const QString &title, const Vector3 &v, std::function<void()> back)
{
    openText(title, {formatVector(v, settings)}, std::move(back));
}

void CasioCalculator::Impl::openVectorMenu()
{
    static const char *names[] = {"A", "B", "C", "D"};
    std::vector<MenuItemDef> items;
    for (int i = 0; i < 4; ++i) {
        const QString detail = vectors.set[i] ? QStringLiteral("%1D").arg(vectors.vecs[i].dim) : QStringLiteral("leer");
        const int idx = i;
        items.push_back({QStringLiteral("Vct%1 bearbeiten").arg(QString::fromLatin1(names[i])), detail,
                         [this, idx] { openVectorEdit(idx); }});
    }
    items.push_back({QStringLiteral("Vektoroperation"), QStringLiteral("Rechnen"), [this] { openVectorOps(); }});
    openMenu(QStringLiteral("Vektor"), std::move(items), [this] { openHome(); });
}

void CasioCalculator::Impl::openVectorEdit(int index)
{
    static const char *names[] = {"A", "B", "C", "D"};
    const QString name = QString::fromLatin1(names[index]);
    auto dimMenu = [this, index, name] {
        auto choose = [this, index, name](int dim) {
            FormData f;
            f.title = QStringLiteral("Vct%1 bearbeiten").arg(name);
            const Vector3 &cur = vectors.vecs[index];
            auto val = [this](const Complex &c) {
                return (c.abs() < 1e-14L) ? QString() : fmtComplex(c);
            };
            f.fields = {{"x", val(cur.x), 0}, {"y", val(cur.y), 0}};
            if (dim == 3)
                f.fields.push_back({"z", val(cur.z), 0});
            for (auto &field : f.fields)
                field.cursor = field.value.size();
            f.onBack = [this] { openVectorMenu(); };
            f.onSubmit = [this, index, dim](FormData &ff) {
                bool ok = true;
                auto component = [this](const QString &txt, bool *valid) {
                    if (txt.trimmed().isEmpty())
                        return Complex();
                    return parseComplexField(txt, valid);
                };
                const Complex x = component(ff.fields[0].value, &ok);
                const Complex y = ok ? component(ff.fields[1].value, &ok) : Complex();
                const Complex z = (ok && dim == 3) ? component(ff.fields[2].value, &ok) : Complex();
                if (!ok) {
                    ff.error = QStringLiteral("Ungültiger Wert");
                    return false;
                }
                vectors.vecs[index].dim = dim;
                vectors.vecs[index].x = x;
                vectors.vecs[index].y = y;
                vectors.vecs[index].z = dim == 3 ? z : Complex();
                vectors.set[index] = true;
                openVectorMenu();
                return true;
            };
            openForm(std::move(f));
        };
        std::vector<MenuItemDef> items = {
            {QStringLiteral("2 Dimensionen"), QStringLiteral("x, y"), [choose] { choose(2); }},
            {QStringLiteral("3 Dimensionen"), QStringLiteral("x, y, z"), [choose] { choose(3); }}
        };
        openMenu(QStringLiteral("Dimension (Vct%1)").arg(name), std::move(items), [this] { openVectorMenu(); });
    };
    dimMenu();
}

void CasioCalculator::Impl::openVectorOps()
{
    auto items = std::vector<MenuItemDef> {
        {QStringLiteral("VctA + VctB"), QString(), [this] { openVectorBinary(QStringLiteral("add")); }},
        {QStringLiteral("VctA − VctB"), QString(), [this] { openVectorBinary(QStringLiteral("sub")); }},
        {QStringLiteral("s × VctA"), QString(), [this] { openVectorBinary(QStringLiteral("scalar")); }},
        {QStringLiteral("VctA · VctB"), QStringLiteral("Skalarprodukt"), [this] { openVectorBinary(QStringLiteral("dot")); }},
        {QStringLiteral("VctA × VctB"), QStringLiteral("Kreuzprodukt"), [this] { openVectorBinary(QStringLiteral("cross")); }},
        {QStringLiteral("|VctA|"), QStringLiteral("Betrag"), [this] { openVectorBinary(QStringLiteral("abs")); }},
        {QStringLiteral("Winkel(A, B)"), QString(), [this] { openVectorBinary(QStringLiteral("angle")); }},
        {QStringLiteral("Einheitsvektor A"), QString(), [this] { openVectorBinary(QStringLiteral("unit")); }}
    };
    openMenu(QStringLiteral("Vektoroperation"), std::move(items), [this] { openVectorMenu(); });
}

void CasioCalculator::Impl::openVectorBinary(const QString &op)
{
    const bool twoVec = op == QStringLiteral("add") || op == QStringLiteral("sub") || op == QStringLiteral("dot")
            || op == QStringLiteral("cross") || op == QStringLiteral("angle");
    const bool needScalar = op == QStringLiteral("scalar");
    FormData f;
    f.title = op == QStringLiteral("add") ? QStringLiteral("Vektor + Vektor")
            : op == QStringLiteral("sub") ? QStringLiteral("Vektor − Vektor")
            : op == QStringLiteral("dot") ? QStringLiteral("Skalarprodukt")
            : op == QStringLiteral("cross") ? QStringLiteral("Kreuzprodukt")
            : op == QStringLiteral("angle") ? QStringLiteral("Winkel")
            : op == QStringLiteral("abs") ? QStringLiteral("Betrag")
            : op == QStringLiteral("unit") ? QStringLiteral("Einheitsvektor")
                                            : QStringLiteral("s × Vektor");
    if (twoVec)
        f.fields = {{"Vektor 1 (A–D)", QStringLiteral("A"), 1}, {"Vektor 2 (A–D)", QStringLiteral("B"), 1}};
    else if (needScalar)
        f.fields = {{"Vektor (A–D)", QStringLiteral("A"), 1}, {"Skalar s", QStringLiteral("2"), 1}};
    else
        f.fields = {{"Vektor (A–D)", QStringLiteral("A"), 1}};
    f.onBack = [this] { openVectorOps(); };
    f.onSubmit = [this, op, twoVec, needScalar](FormData &ff) {
        auto getVec = [&](const QString &txt, int *idx) -> bool {
            const QString t = txt.trimmed().toUpper();
            if (t.size() == 1 && t.at(0) >= QLatin1Char('A') && t.at(0) <= QLatin1Char('D')) {
                *idx = t.at(0).unicode() - 'A';
                return vectors.set[*idx];
            }
            return false;
        };
        int i1 = -1, i2 = -1;
        if (!getVec(ff.fields[0].value, &i1)) {
            ff.error = QStringLiteral("Vektor A–D wählen (definiert)");
            return false;
        }
        const Vector3 &a = vectors.vecs[i1];
        const QString name = QStringLiteral("Vct%1").arg(QChar('A' + i1));
        if (twoVec) {
            if (!getVec(ff.fields[1].value, &i2)) {
                ff.error = QStringLiteral("Zweiten Vektor A–D wählen");
                return false;
            }
            const Vector3 &b = vectors.vecs[i2];
            if (op == QStringLiteral("add") || op == QStringLiteral("sub")) {
                if (a.dim != b.dim) {
                    ff.error = QStringLiteral("Dimensionen verschieden");
                    return false;
                }
                Vector3 r;
                r.dim = a.dim;
                r.x = op == QStringLiteral("add") ? a.x + b.x : a.x - b.x;
                r.y = op == QStringLiteral("add") ? a.y + b.y : a.y - b.y;
                r.z = op == QStringLiteral("add") ? a.z + b.z : a.z - b.z;
                showVector(QStringLiteral("Ergebnis"), r, [this] { openVectorOps(); });
            } else if (op == QStringLiteral("dot")) {
                openText(QStringLiteral("Skalarprodukt"), {QStringLiteral("Ergebnis = %1").arg(fmtComplex(dotProduct(a, b)))},
                         [this] { openVectorOps(); });
            } else if (op == QStringLiteral("cross")) {
                if (a.dim != 3 || b.dim != 3) {
                    ff.error = QStringLiteral("Kreuzprodukt braucht 3D-Vektoren");
                    return false;
                }
                showVector(QStringLiteral("Kreuzprodukt"), crossProduct(a, b), [this] { openVectorOps(); });
            } else {
                const long double na = std::sqrt((a.x * a.x.conj() + a.y * a.y.conj() + a.z * a.z.conj()).re);
                const long double nb = std::sqrt((b.x * b.x.conj() + b.y * b.y.conj() + b.z * b.z.conj()).re);
                if (na < 1e-18L || nb < 1e-18L) {
                    ff.error = QStringLiteral("Nullvektor");
                    return false;
                }
                const long double ang = vectorAngle(a, b, settings.angle);
                const char *unit = settings.angle == AngleUnit::Deg ? "°" : settings.angle == AngleUnit::Rad ? " rad" : " gon";
                openText(QStringLiteral("Winkel"), {QStringLiteral("θ = %1%2").arg(fmt(ang), QString::fromUtf8(unit))},
                         [this] { openVectorOps(); });
            }
            return true;
        }
        if (op == QStringLiteral("abs")) {
            const Complex nrm = std::sqrt((a.x * a.x.conj() + a.y * a.y.conj() + a.z * a.z.conj()).re);
            openText(QStringLiteral("Betrag |%1|").arg(name), {QStringLiteral("|%1| = %2").arg(name, fmt(nrm.re))},
                     [this] { openVectorOps(); });
            return true;
        }
        if (op == QStringLiteral("unit")) {
            bool ok = false;
            const Vector3 u = unitVector(a, &ok);
            if (!ok) {
                ff.error = QStringLiteral("Nullvektor");
                return false;
            }
            showVector(QStringLiteral("Einheitsvektor"), u, [this] { openVectorOps(); });
            return true;
        }
        if (needScalar) {
            bool ok = false;
            const Complex s = parseComplexField(ff.fields[1].value, &ok);
            if (!ok) {
                ff.error = QStringLiteral("Skalar ungültig");
                return false;
            }
            Vector3 r;
            r.dim = a.dim;
            r.x = s * a.x;
            r.y = s * a.y;
            r.z = s * a.z;
            showVector(QStringLiteral("Ergebnis"), r, [this] { openVectorOps(); });
            return true;
        }
        return false;
    };
    openForm(std::move(f));
}

void CasioCalculator::Impl::openRatioMenu()
{
    auto items = std::vector<MenuItemDef> {
        {QStringLiteral("A:B = X:D"), QStringLiteral("X berechnen"), [this] { openRatioForm(0); }},
        {QStringLiteral("A:B = C:X"), QStringLiteral("X berechnen"), [this] { openRatioForm(1); }},
        {QStringLiteral("A:B:C = X:D:E"), QStringLiteral("X berechnen"), [this] { openRatioForm(2); }}
    };
    openMenu(QStringLiteral("Verhältnis"), std::move(items), [this] { openHome(); });
}

void CasioCalculator::Impl::openRatioForm(int which)
{
    FormData f;
    f.title = which == 0 ? QStringLiteral("A:B = X:D") : which == 1 ? QStringLiteral("A:B = C:X") : QStringLiteral("A:B:C = X:D:E");
    if (which == 0)
        f.fields = {{"A", QString(), 0}, {"B", QString(), 0}, {"D", QString(), 0}};
    else if (which == 1)
        f.fields = {{"A", QString(), 0}, {"B", QString(), 0}, {"C", QString(), 0}};
    else
        f.fields = {{"A", QString(), 0}, {"B", QString(), 0}, {"C", QString(), 0}, {"D", QString(), 0}, {"E", QString(), 0}};
    f.onBack = [this] { openRatioMenu(); };
    f.onSubmit = [this, which](FormData &ff) {
        EvalContext c = ectx;
        c.allowComplex = false;
        std::vector<long double> v;
        for (auto &field : ff.fields) {
            bool ok = false;
            const auto n = parseNumber(field.value, &c, &ok);
            if (!ok) {
                ff.error = QStringLiteral("Ungültiger Wert");
                return false;
            }
            v.push_back(*n);
        }
        long double x = 0;
        if (which == 0) {
            if (std::abs(v[1]) < 1e-18L) {
                ff.error = QStringLiteral("B darf nicht 0 sein");
                return false;
            }
            x = v[0] * v[2] / v[1];
        } else if (which == 1) {
            if (std::abs(v[0]) < 1e-18L) {
                ff.error = QStringLiteral("A darf nicht 0 sein");
                return false;
            }
            x = v[1] * v[2] / v[0];
        } else {
            if (std::abs(v[1]) < 1e-18L) {
                ff.error = QStringLiteral("B darf nicht 0 sein");
                return false;
            }
            x = v[0] * v[3] / v[1];
            const long double left = v[2] * v[3], right = v[4] * v[1];
            if (std::abs(left - right) > 1e-8L * std::max<long double>(1.0L, std::max(std::abs(left), std::abs(right)))) {
                ff.error = QStringLiteral("Verhältnis nicht erfüllbar");
                return false;
            }
        }
        openText(form.title, {QStringLiteral("X = %1").arg(fmt(x))}, [this] { openRatioMenu(); });
        return true;
    };
    openForm(std::move(f));
}

void CasioCalculator::Impl::openMathBoxMenu()
{
    auto back = [this] { openMathBoxMenu(); };
    auto items = std::vector<MenuItemDef> {
        {QStringLiteral("Würfelwurf"), QStringLiteral("1–6"), [this, back] {
             const int n = 1 + int(QRandomGenerator::global()->bounded(6));
             openText(QStringLiteral("Würfelwurf"), {QStringLiteral("Augenzahl: %1").arg(n)}, back);
         }},
        {QStringLiteral("Münzwurf"), QStringLiteral("Kopf/Zahl"), [this, back] {
             const bool head = QRandomGenerator::global()->bounded(2) == 0;
             openText(QStringLiteral("Münzwurf"), {head ? QStringLiteral("Kopf") : QStringLiteral("Zahl")}, back);
         }},
        {QStringLiteral("Zahlengerade"), QStringLiteral("Wert einordnen"), [this] { openMathBoxLine(); }},
        {QStringLiteral("Kreis"), QStringLiteral("Einheitskreis"), [this] { openMathBoxCircle(); }}
    };
    openMenu(QStringLiteral("Mathebox"), std::move(items), [this] { openHome(); });
}

void CasioCalculator::Impl::openMathBoxCircle()
{
    FormData f;
    f.title = QStringLiteral("Kreis");
    f.fields = {{"Winkel θ", QStringLiteral("0"), 1}};
    f.onBack = [this] { openMathBoxMenu(); };
    f.onSubmit = [this](FormData &ff) {
        bool ok = false;
        const auto deg = parseNumber(ff.fields[0].value, &ectx, &ok);
        if (!ok || !deg) {
            ff.error = QStringLiteral("Winkel ungültig");
            return false;
        }
        const long double rad = Engine::toRadians(static_cast<double>(*deg), settings.angle);
        const long double cx = std::cos(rad), cy = std::sin(rad);
        const char *unit = settings.angle == AngleUnit::Deg ? "°" : settings.angle == AngleUnit::Rad ? " rad" : " gon";
        openText(QStringLiteral("Kreis"),
                 {QStringLiteral("θ = %1%2").arg(fmt(*deg), QString::fromUtf8(unit)),
                  QStringLiteral("x = cos θ = %1").arg(fmt(cx)), QStringLiteral("y = sin θ = %1").arg(fmt(cy)),
                  QStringLiteral("r = 1")},
                 [this] { openMathBoxMenu(); });
        return true;
    };
    openForm(std::move(f));
}

void CasioCalculator::Impl::openMathBoxLine()
{
    FormData f;
    f.title = QStringLiteral("Zahlengerade");
    f.fields = {{"Wert (−5 bis 5)", QStringLiteral("0"), 1}};
    f.onBack = [this] { openMathBoxMenu(); };
    f.onSubmit = [this](FormData &ff) {
        bool ok = false;
        const auto x = parseNumber(ff.fields[0].value, &ectx, &ok);
        if (!ok || !x || *x < -5 || *x > 5) {
            ff.error = QStringLiteral("Wert zwischen −5 und 5");
            return false;
        }
        const QString ruler = QStringLiteral("-5   -4   -3   -2   -1    0    1    2    3    4    5");
        const int col = int(std::lround((static_cast<double>(*x) + 5.0) / 10.0 * (ruler.size() - 1)));
        QString marker(ruler.size(), QLatin1Char(' '));
        if (col >= 0 && col < marker.size())
            marker[col] = QChar(0x25B2);
        openText(QStringLiteral("Zahlengerade"), {marker, ruler, QStringLiteral("Wert: %1").arg(fmt(*x))},
                 [this] { openMathBoxMenu(); });
        return true;
    };
    openForm(std::move(f));
}

void CasioCalculator::Impl::resetAll()
{
    settings = Settings {};
    ectx = EvalContext {};
    ectx.angle = AngleUnit::Deg;
    ectx.allowComplex = true;
    histIn.clear();
    histOut.clear();
    histPos = 0;
    input.clear();
    cursor = 0;
    resultLine.clear();
    hasResult = false;
    showDecimal = false;
    base = 10;
    baseHasResult = false;
    for (auto &m : matrix.mats)
        m = Matrix();
    vectors = VectorState();
    table = TableState();
    stats = StatsState();
    app = App::Calculate;
    on = true;
    shift = false;
    openHome();
}

// === CASIO IMPL CONTINUES ===
