// Cutefish Study — independent Casio fx-991DE CW style calculation engine.
// No Casio firmware, ROM or proprietary code is used.
#pragma once

#include <QChar>
#include <QString>
#include <QStringList>
#include <array>
#include <complex>
#include <memory>
#include <optional>
#include <vector>

namespace casio {

enum class AngleUnit { Deg, Rad, Gra };
enum class NumberFormat { Norm1, Norm2, Fix, Sci };
enum class InputOutput { MathMath, MathDec, LineLine, LineDec };

struct Settings
{
    AngleUnit angle = AngleUnit::Deg;
    NumberFormat format = NumberFormat::Norm1;
    int formatDigits = 2;             // Fix / Sci digits
    InputOutput io = InputOutput::MathMath;
    bool fractionResult = true;       // Standard form prefers fractions/radicals
    bool complexResult = true;
    bool decimalPrefix = false;
    bool thousandSeparator = false;
    int contrast = 5;
    int autoPowerOff = 10;
    bool smallMultiLine = false;
    bool verify = false;
};

struct Complex
{
    long double re = 0;
    long double im = 0;

    Complex() = default;
    Complex(long double r) : re(r) {}
    Complex(long double r, long double i) : re(r), im(i) {}

    bool isReal(long double eps = 1e-14L) const
    {
        return std::abs(im) <= eps * std::max<long double>(1.0L, std::abs(re));
    }
    long double abs2() const { return re * re + im * im; }
    long double abs() const { return std::hypotl(re, im); }
    Complex conj() const { return {re, -im}; }
    Complex operator+(const Complex &o) const { return {re + o.re, im + o.im}; }
    Complex operator-(const Complex &o) const { return {re - o.re, im - o.im}; }
    Complex operator-() const { return {-re, -im}; }
    Complex operator*(const Complex &o) const
    {
        return {re * o.re - im * o.im, re * o.im + im * o.re};
    }
    Complex operator/(const Complex &o) const
    {
        const long double d = o.abs2();
        return {(re * o.re + im * o.im) / d, (im * o.re - re * o.im) / d};
    }
    Complex &operator+=(const Complex &o)
    {
        re += o.re;
        im += o.im;
        return *this;
    }
};

struct EvalContext
{
    Complex A, B, C, D, E, F, x, y, z, Ans, M;
    QString fExpr;                    // function memory f(x)
    QString gExpr;                    // function memory g(x)
    AngleUnit angle = AngleUnit::Deg;
    bool allowComplex = true;
    int depth = 0;

    Complex *variable(QChar name);
    const Complex *variable(QChar name) const;
};

struct EvalResult
{
    bool ok = false;
    Complex value;
    QString error;
    bool isPercent = false;
};

struct Matrix
{
    int rows = 0;
    int cols = 0;
    std::vector<std::vector<Complex>> a;
    bool empty() const { return rows == 0 || cols == 0; }
    void resize(int r, int c);
    Complex &at(int r, int c) { return a[r][c]; }
    const Complex &at(int r, int c) const { return a[r][c]; }
    Matrix transpose() const;
    Complex determinant(bool *ok = nullptr) const;
    Matrix inverse(bool *ok = nullptr) const;
    Matrix rref(bool *ok = nullptr) const;
};

struct Vector3
{
    int dim = 3;
    Complex x, y, z;
};

// ---------------------------------------------------------------------------
// Expression parser / evaluator
// ---------------------------------------------------------------------------

class Engine
{
public:
    // Evaluate an algebraic expression in Casio syntax. `expr` may use display
    // symbols (×, ÷, −, π, √) or ASCII. Does not accept '='.
    static EvalResult evaluate(const QString &expr, EvalContext &ctx);

    // Evaluate an equation with '=': returns lhs-rhs and the truth value in
    // `truth` when both sides are real. `haveTruth` is set when not an equality.
    static EvalResult evaluateEquation(const QString &expr, EvalContext &ctx, bool *truth = nullptr,
                                       bool *haveTruth = nullptr);

    // Solve lhs = rhs (or expr = 0) with Newton's method.
    static EvalResult solveEquation(const QString &expr, double guess, EvalContext &ctx,
                                    bool *converged = nullptr);

    // Numeric helpers used by the calculator applications.
    static double toRadians(double value, AngleUnit unit);
    static double fromRadians(double value, AngleUnit unit);
    static long double gamma(long double x);
    static double erfApprox(double x);
    static double normCdf(double x);
    static double normPdf(double x);
    static double invNorm(double p);
    static double nCr(double n, double r);
    static double nPr(double n, double r);
    static long double integrateNode(const QString &expr, long double a, long double b,
                                     EvalContext &ctx, bool *ok, QString *error = nullptr);
    static long double derivativeNode(const QString &expr, long double at, EvalContext &ctx,
                                      bool *ok, QString *error = nullptr);
};

// ---------------------------------------------------------------------------
// Formatting
// ---------------------------------------------------------------------------

struct FormattedResult
{
    QString standard;      // standard result (fraction, π or decimal)
    QString decimal;       // decimal approximation
    QString complex;       // a+bi (empty when real)
    QString polar;         // r∠θ
    bool isInteger = false;
    long long integerValue = 0;
};

QString formatReal(long double value, const Settings &settings, bool forceDecimal = false);
FormattedResult formatResult(const Complex &value, const Settings &settings);
QString formatFixed(long double value, int decimals, int significant = 10);
QString formatFraction(long double value, bool mixed = false, bool *isFraction = nullptr);
QString primeFactors(long long value);
QString formatSexagesimal(long double value);
QString formatEngineering(long double value, int significant = 10);
QString stripTrailingZeros(QString number);
QString fractionText(long double value); // "5/6" or decimal fallback
QString baseText(long long value, int base, bool uppercase = true);
bool parseBase(const QString &text, int base, long long *out);
std::optional<long double> parseNumber(const QString &text, const EvalContext *ctx = nullptr,
                                       bool *ok = nullptr);

// Matrix / vector helpers
Matrix identityMatrix(int n);
Matrix multiplyMatrix(const Matrix &a, const Matrix &b, bool *ok = nullptr);
Matrix addMatrix(const Matrix &a, const Matrix &b, bool subtract, bool *ok = nullptr);
Matrix scalarMatrix(const Matrix &a, const Complex &s);
Complex dotProduct(const Vector3 &a, const Vector3 &b);
Vector3 crossProduct(const Vector3 &a, const Vector3 &b);
double vectorAngle(const Vector3 &a, const Vector3 &b, AngleUnit unit);
Vector3 unitVector(const Vector3 &a, bool *ok = nullptr);

// Statistics / distributions used by the modes.
struct StatsResult
{
    int n = 0;
    long double sumX = 0;
    long double sumX2 = 0;
    long double meanX = 0;
    long double sigmaX = 0;
    long double sampleX = 0;
    long double minX = 0;
    long double q1 = 0;
    long double median = 0;
    long double q3 = 0;
    long double maxX = 0;
    long double sumY = 0;
    long double sumY2 = 0;
    long double sumXY = 0;
    long double meanY = 0;
    long double sigmaY = 0;
    long double sampleY = 0;
};

StatsResult computeStats(const std::vector<std::pair<long double, long double>> &xy,
                         const std::vector<long double> &freq, bool twoVariable);

struct RegressionResult
{
    bool ok = false;
    QString name;
    long double a = 0;
    long double b = 0;
    long double c = 0;
    long double r = 0;
    QString equation;
};

RegressionResult linearRegression(const std::vector<std::pair<long double, long double>> &xy,
                                  const std::vector<long double> &freq);
RegressionResult regression(const QString &kind, const std::vector<std::pair<long double, long double>> &xy,
                            const std::vector<long double> &freq);

struct PolyResult
{
    bool ok = false;
    std::vector<Complex> roots;
    QString error;
};
PolyResult polynomialRoots(const std::vector<long double> &coeffsHighToLow);
bool solveLinearSystem(std::vector<std::vector<long double>> a, std::vector<long double> b,
                       std::vector<long double> &solution, QString &error);
QString formatInequality(const std::vector<long double> &coeffsHighToLow, const QString &relation,
                         const Settings &settings);
QString formatMatrix(const Matrix &m, const Settings &settings);
QString formatVector(const Vector3 &v, const Settings &settings);

} // namespace casio
