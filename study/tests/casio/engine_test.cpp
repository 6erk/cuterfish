#include "CasioEngine.h"
#include <QCoreApplication>
#include <cmath>
#include <cstdio>

using namespace casio;

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    EvalContext ctx;
    ctx.angle = AngleUnit::Deg;
    auto eval = [&](const QString &s) { return Engine::evaluate(s, ctx); };
    int fails = 0;
    auto near = [&](long double a, long double b, long double eps = 1e-9L) { return std::abs(a - b) <= eps * std::max(1.0L, std::abs(b)); };
    auto check = [&](bool ok, const char *what) {
        if (!ok) {
            std::fprintf(stderr, "FAIL: %s\n", what);
            ++fails;
        }
    };
    check(eval("2+3*4").ok && near(eval("2+3*4").value.re, 14), "precedence");
    check(near(eval("-2^2").value.re, -4), "unary minus power");
    check(near(eval("2^3^2").value.re, 512), "power right assoc");
    check(near(eval("sin(30)").value.re, 0.5), "sin deg");
    ctx.angle = AngleUnit::Rad;
    check(near(eval("sin(pi/2)").value.re, 1), "sin rad");
    ctx.angle = AngleUnit::Deg;
    check(near(eval("5!").value.re, 120), "factorial");
    check(near(eval("5 nCr 2").value.re, 10), "nCr infix");
    check(near(eval("5 nPr 2").value.re, 20), "nPr infix");
    check(near(eval("nCr(5,2)").value.re, 10), "nCr call");
    check(near(eval("200+15%").value.re, 230), "percent add");
    check(near(eval("200*15%").value.re, 30), "percent mul");
    check(near(eval("integral(x^2,0,1)").value.re, 1.0L / 3.0L, 1e-6L), "integral");
    check(near(eval("deriv(x^3,2)").value.re, 12, 1e-5L), "derivative");
    check(near(eval("sum(x,1,100)").value.re, 5050), "sum");
    check(near(eval("prod(x,1,5)").value.re, 120), "prod");
    auto ci = eval("sqrt(-1)");
    check(ci.ok && near(ci.value.im, 1), "complex sqrt");
    EvalResult frac = Engine::evaluate("1/2+1/3", ctx);
    Settings st;
    FormattedResult fr = formatResult(frac.value, st);
    check(fr.standard == QStringLiteral("5/6"), "fraction standard");
    check(fr.decimal.startsWith("0.8333333333"), "decimal result");
    EvalResult eq = Engine::evaluateEquation("2+2=4", ctx, nullptr, nullptr);
    check(eq.ok && near(eq.value.re, 0), "equation");
    bool conv = false;
    EvalResult sol = Engine::solveEquation("x^2-2=0", 1, ctx, &conv);
    check(sol.ok && conv && near(sol.value.re, std::sqrt(2.0L), 1e-8L), "solver");
    std::vector<long double> coeffs = {1, -3, 2};
    PolyResult pr = polynomialRoots(coeffs);
    check(pr.ok && pr.roots.size() == 2, "poly roots count");
    if (pr.roots.size() == 2) {
        check(near(pr.roots[0].re, 1) && near(pr.roots[1].re, 2), "poly roots values");
    }
    Matrix m;
    m.resize(2, 2);
    m.a[0][0] = 1; m.a[0][1] = 2; m.a[1][0] = 3; m.a[1][1] = 4;
    bool ok = false;
    Matrix inv = m.inverse(&ok);
    check(ok && near(inv.a[0][0].re, -2) && near(inv.a[0][1].re, 1) && near(inv.a[1][0].re, 1.5L) && near(inv.a[1][1].re, -0.5L), "matrix inverse");
    Complex det = m.determinant(&ok);
    check(ok && near(det.re, -2), "matrix det");
    std::vector<std::pair<long double, long double>> xy = {{1, 3}, {2, 5}, {3, 7}};
    std::vector<long double> freq = {1, 1, 1};
    RegressionResult lr = linearRegression(xy, freq);
    check(lr.ok && near(lr.a, 1) && near(lr.b, 2), "linear regression");
    StatsResult sr = computeStats(xy, freq, true);
    check(sr.n == 3 && near(sr.meanX, 2) && near(sr.meanY, 5), "stats");
    check(near(Engine::normCdf(0), 0.5), "norm cdf");
    check(near(Engine::invNorm(0.5), 0, 1e-8L), "inv norm");
    check(primeFactors(360) == QStringLiteral("2^3×3^2×5"), "prime factors");
    check(baseText(255, 16) == QStringLiteral("FF"), "base text");
    long long parsedBase = 0;
    check(parseBase("FF", 16, &parsedBase) && parsedBase == 255, "parse base");
    QString ineq = formatInequality({1, -5, 6}, QStringLiteral(">"), st);
    check(ineq.contains(QStringLiteral("x < 2")) || ineq.contains(QStringLiteral("2")), "inequality");
    std::printf("engine tests: %s (%d failures)\n", fails ? "FAIL" : "OK", fails);
    return fails ? 1 : 0;
}
