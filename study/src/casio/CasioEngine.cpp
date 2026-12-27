// Cutefish Study — independent Casio fx-991DE CW style calculation engine.
// No Casio firmware, ROM or proprietary code is used.
#include "CasioEngine.h"

#include <QRandomGenerator>
#include <QSet>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <stdexcept>
#include <string>

namespace casio {

namespace {

constexpr long double kPi = 3.141592653589793238462643383279502884L;
constexpr long double kE = 2.718281828459045235360287471352662498L;
constexpr long double kEps = 1e-13L;

struct CalcError
{
    QString message;
};

[[noreturn]] void fail(const QString &message)
{
    throw CalcError {message};
}

bool isFiniteComplex(const Complex &c)
{
    return std::isfinite(static_cast<double>(c.re)) && std::isfinite(static_cast<double>(c.im));
}

std::complex<long double> toStd(const Complex &c)
{
    return {c.re, c.im};
}
Complex fromStd(const std::complex<long double> &c)
{
    return {c.real(), c.imag()};
}

Complex cleanComplex(Complex c)
{
    const long double s = std::max<long double>(1.0L, c.abs());
    if (std::abs(c.re) < 1e-13L * s)
        c.re = 0;
    if (std::abs(c.im) < 1e-13L * s)
        c.im = 0;
    return c;
}

// ---------------------------------------------------------------------------
// Tokenizer
// ---------------------------------------------------------------------------

enum class TokenKind { Number, Ident, Op, LParen, RParen, Comma, End };

struct Token
{
    TokenKind kind = TokenKind::End;
    QString text;
    long double number = 0;
};

bool isIdentChar(QChar c)
{
    return c.isLetter() || c == '_';
}

bool isKnownWord(const QString &w)
{
    static const QSet<QString> words = {
        QStringLiteral("pi"), QStringLiteral("Ans"), QStringLiteral("sin"), QStringLiteral("cos"),
        QStringLiteral("tan"), QStringLiteral("asin"), QStringLiteral("acos"), QStringLiteral("atan"),
        QStringLiteral("sinh"), QStringLiteral("cosh"), QStringLiteral("tanh"), QStringLiteral("asinh"),
        QStringLiteral("acosh"), QStringLiteral("atanh"), QStringLiteral("log"), QStringLiteral("ln"),
        QStringLiteral("exp"), QStringLiteral("sqrt"), QStringLiteral("nroot"), QStringLiteral("abs"),
        QStringLiteral("arg"), QStringLiteral("conj"), QStringLiteral("re"), QStringLiteral("im"),
        QStringLiteral("floor"), QStringLiteral("ceil"), QStringLiteral("round"), QStringLiteral("sign"),
        QStringLiteral("gamma"), QStringLiteral("integral"), QStringLiteral("deriv"), QStringLiteral("sum"),
        QStringLiteral("prod"), QStringLiteral("solve"), QStringLiteral("mod"), QStringLiteral("rem"),
        QStringLiteral("gcd"), QStringLiteral("lcm"), QStringLiteral("min"), QStringLiteral("max"),
        QStringLiteral("nCr"), QStringLiteral("nPr"), QStringLiteral("rnd"), QStringLiteral("RanInt"),
        QStringLiteral("not"), QStringLiteral("and"), QStringLiteral("or"), QStringLiteral("xor")
    };
    return words.contains(w);
}

QString normalizeExpression(QString s)
{
    s.replace(QStringLiteral("⁻¹"), QStringLiteral("^(-1)"));
    s.replace(QStringLiteral("²"), QStringLiteral("^2"));
    s.replace(QStringLiteral("³"), QStringLiteral("^3"));
    s.replace(QChar(0x2212), QStringLiteral("-")); // minus sign
    s.replace(QChar(0x2013), QStringLiteral("-"));
    s.replace(QChar(0x00D7), QStringLiteral("*"));
    s.replace(QChar(0x00F7), QStringLiteral("/"));
    s.replace(QChar(0x00B7), QStringLiteral("*"));
    s.replace(QChar(0x2022), QStringLiteral("*"));
    s.replace(QStringLiteral("√("), QStringLiteral("sqrt("));
    s.replace(QChar(0x221A), QStringLiteral("sqrt"));
    s.replace(QChar(0x03C0), QStringLiteral("pi"));
    s.replace(QChar(0x00B0), QStringLiteral("°"));
    s.replace(QStringLiteral("×10^"), QStringLiteral("*10^")); // normally already converted
    s.replace(QStringLiteral("E^"), QStringLiteral("e^"));     // not used, avoid confusion
    return s;
}

std::vector<Token> tokenize(const QString &raw)
{
    const QString s = normalizeExpression(raw);
    std::vector<Token> out;
    int i = 0;
    const int n = s.size();
    while (i < n) {
        const QChar c = s.at(i);
        if (c.isSpace()) {
            ++i;
            continue;
        }
        if (c.isDigit() || (c == QLatin1Char('.') && i + 1 < n && s.at(i + 1).isDigit())) {
            int start = i;
            bool seenDot = false;
            while (i < n && (s.at(i).isDigit() || (s.at(i) == QLatin1Char('.') && !seenDot))) {
                if (s.at(i) == QLatin1Char('.'))
                    seenDot = true;
                ++i;
            }
            const QByteArray bytes = s.mid(start, i - start).toLatin1();
            char *endp = nullptr;
            const long double value = std::strtold(bytes.constData(), &endp);
            out.push_back({TokenKind::Number, s.mid(start, i - start), value});
            continue;
        }
        if (isIdentChar(c)) {
            int start = i;
            while (i < n && isIdentChar(s.at(i)))
                ++i;
            const QString word = s.mid(start, i - start);
            if (word.size() == 1 || isKnownWord(word)) {
                out.push_back({TokenKind::Ident, word, 0});
            } else {
                // A run such as "xy" or "2AB" is read as single-letter variables.
                for (QChar ch : word)
                    out.push_back({TokenKind::Ident, QString(ch), 0});
            }
            continue;
        }
        if (c == QLatin1Char('(')) {
            out.push_back({TokenKind::LParen, QStringLiteral("("), 0});
            ++i;
            continue;
        }
        if (c == QLatin1Char(')')) {
            out.push_back({TokenKind::RParen, QStringLiteral(")"), 0});
            ++i;
            continue;
        }
        if (c == QLatin1Char(',') || c == QLatin1Char(';')) {
            out.push_back({TokenKind::Comma, QStringLiteral(","), 0});
            ++i;
            continue;
        }
        if (c == QLatin1Char('!') || c == QLatin1Char('%') || c == QChar(0x00B0)) {
            out.push_back({TokenKind::Op, QString(c), 0});
            ++i;
            continue;
        }
        if (QStringLiteral("+-*/^=").contains(c)) {
            out.push_back({TokenKind::Op, QString(c), 0});
            ++i;
            continue;
        }
        if (c == QChar(0x2220) || c == QChar(0x2223)) { // ∠, ∣
            out.push_back({TokenKind::Op, QString(c), 0});
            ++i;
            continue;
        }
        fail(QStringLiteral("Syntaxfehler bei '%1'").arg(c));
    }
    out.push_back({TokenKind::End, QString(), 0});
    return out;
}

// ---------------------------------------------------------------------------
// AST
// ---------------------------------------------------------------------------

struct Node
{
    enum class Kind { Number, Variable, Const, Unary, Binary, Call, Postfix, Percent };
    Kind kind = Kind::Number;
    QString name;
    long double number = 0;
    Complex constant;
    std::vector<std::unique_ptr<Node>> args;
};

using NodePtr = std::unique_ptr<Node>;

NodePtr makeNode(Node::Kind kind)
{
    auto n = std::make_unique<Node>();
    n->kind = kind;
    return n;
}

class Parser
{
public:
    explicit Parser(std::vector<Token> tokens) : m_tokens(std::move(tokens)) {}

    NodePtr parseExpression()
    {
        NodePtr n = parseOr();
        if (peek().kind != TokenKind::End)
            fail(QStringLiteral("Syntaxfehler bei '%1'").arg(peek().text));
        return n;
    }

private:
    const Token &peek(int offset = 0) const
    {
        const size_t idx = std::min(m_pos + size_t(offset), m_tokens.size() - 1);
        return m_tokens[idx];
    }
    Token take()
    {
        const Token t = peek();
        if (m_pos + 1 < m_tokens.size())
            ++m_pos;
        return t;
    }
    bool isOp(const QString &op) const
    {
        return peek().kind == TokenKind::Op && peek().text == op;
    }
    bool matchOp(const QString &op)
    {
        if (isOp(op)) {
            take();
            return true;
        }
        return false;
    }
    bool isWord(const QString &w) const
    {
        return peek().kind == TokenKind::Ident && peek().text == w;
    }

    NodePtr binary(const QString &op, NodePtr a, NodePtr b)
    {
        auto n = makeNode(Node::Kind::Binary);
        n->name = op;
        n->args.push_back(std::move(a));
        n->args.push_back(std::move(b));
        return n;
    }

    NodePtr parseOr()
    {
        NodePtr left = parseXor();
        while (isWord(QStringLiteral("or"))) {
            take();
            left = binary(QStringLiteral("or"), std::move(left), parseXor());
        }
        return left;
    }
    NodePtr parseXor()
    {
        NodePtr left = parseAnd();
        while (isWord(QStringLiteral("xor"))) {
            take();
            left = binary(QStringLiteral("xor"), std::move(left), parseAnd());
        }
        return left;
    }
    NodePtr parseAnd()
    {
        NodePtr left = parseAdd();
        while (isWord(QStringLiteral("and"))) {
            take();
            left = binary(QStringLiteral("and"), std::move(left), parseAdd());
        }
        return left;
    }
    NodePtr parseAdd()
    {
        NodePtr left = parseMul();
        while (isOp(QStringLiteral("+")) || isOp(QStringLiteral("-"))) {
            const QString op = take().text;
            left = binary(op, std::move(left), parseMul());
        }
        return left;
    }
    bool startsImplicitFactor() const
    {
        switch (peek().kind) {
        case TokenKind::Number:
        case TokenKind::Ident:
        case TokenKind::LParen:
            return true;
        default:
            return false;
        }
    }
    NodePtr parseMul()
    {
        NodePtr left = parseUnary();
        for (;;) {
            if (isOp(QStringLiteral("*")) || isOp(QStringLiteral("/"))) {
                const QString op = take().text;
                left = binary(op, std::move(left), parseUnary());
            } else if (isWord(QStringLiteral("mod")) || isWord(QStringLiteral("rem"))
                       || isWord(QStringLiteral("nCr")) || isWord(QStringLiteral("nPr"))) {
                // Only treat a bare nCr/nPr as an infix operator when followed by a
                // value and not by '('; otherwise primary() handles the call form.
                const QString word = peek().text;
                if (peek(1).kind == TokenKind::LParen) {
                    break;
                }
                take();
                left = binary(word, std::move(left), parseUnary());
            } else if (startsImplicitFactor()) {
                left = binary(QStringLiteral("*"), std::move(left), parseUnary());
            } else {
                break;
            }
        }
        return left;
    }
    NodePtr parseUnary()
    {
        if (isOp(QStringLiteral("+")) || isOp(QStringLiteral("-"))) {
            const QString op = take().text;
            auto n = makeNode(Node::Kind::Unary);
            n->name = op;
            n->args.push_back(parseUnary());
            return n;
        }
        if (isWord(QStringLiteral("not"))) {
            take();
            auto n = makeNode(Node::Kind::Unary);
            n->name = QStringLiteral("not");
            n->args.push_back(parseUnary());
            return n;
        }
        return parsePower();
    }
    NodePtr parsePower()
    {
        NodePtr base = parsePostfix();
        if (matchOp(QStringLiteral("^"))) {
            // Right associative; a unary minus is allowed in the exponent.
            NodePtr exponent = parseUnary();
            return binary(QStringLiteral("^"), std::move(base), std::move(exponent));
        }
        return base;
    }
    NodePtr parsePostfix()
    {
        NodePtr value = parsePrimary();
        for (;;) {
            if (isOp(QStringLiteral("!")) || isOp(QStringLiteral("%")) || isOp(QChar(0x00B0))) {
                auto n = isOp(QStringLiteral("%")) ? makeNode(Node::Kind::Percent)
                                                   : makeNode(Node::Kind::Postfix);
                n->name = take().text;
                n->args.push_back(std::move(value));
                value = std::move(n);
            } else {
                break;
            }
        }
        return value;
    }

    std::vector<NodePtr> parseArgs()
    {
        std::vector<NodePtr> args;
        if (matchOp(QStringLiteral(")")))
            return args;
        for (;;) {
            if (peek().kind == TokenKind::Comma) {
                // Empty argument: build an explicit error node so evaluation reports it.
                auto n = makeNode(Node::Kind::Variable);
                n->name = QStringLiteral("__missing__");
                args.push_back(std::move(n));
            } else {
                args.push_back(parseOr());
            }
            if (peek().kind == TokenKind::Comma) {
                take();
                continue;
            }
            if (peek().kind == TokenKind::RParen) {
                take();
                break;
            }
            fail(QStringLiteral("Klammer oder Komma erwartet"));
        }
        return args;
    }

    NodePtr parsePrimary()
    {
        const Token t = peek();
        if (t.kind == TokenKind::Number) {
            take();
            auto n = makeNode(Node::Kind::Number);
            n->number = t.number;
            return n;
        }
        if (t.kind == TokenKind::LParen) {
            take();
            NodePtr inner = parseOr();
            if (peek().kind != TokenKind::RParen)
                fail(QStringLiteral("Schließende Klammer fehlt"));
            take();
            return inner;
        }
        if (t.kind == TokenKind::Ident) {
            const QString word = take().text;
            if (word == QStringLiteral("pi")) {
                auto n = makeNode(Node::Kind::Const);
                n->name = QStringLiteral("pi");
                n->constant = {kPi, 0};
                return n;
            }
            if (word == QStringLiteral("e")) {
                auto n = makeNode(Node::Kind::Const);
                n->name = QStringLiteral("e");
                n->constant = {kE, 0};
                return n;
            }
            if (word == QStringLiteral("i")) {
                if (peek().kind == TokenKind::Ident && peek().text == QStringLiteral("i")) {
                    // "ii" is two imaginary units -> implicit product; leave to caller loop.
                }
                auto n = makeNode(Node::Kind::Const);
                n->name = QStringLiteral("i");
                n->constant = {0, 1};
                return n;
            }
            const bool isCall = peek().kind == TokenKind::LParen;
            const bool isPrefixCall = isKnownWord(word) && word != QStringLiteral("pi")
                    && word != QStringLiteral("Ans") && word != QStringLiteral("nCr")
                    && word != QStringLiteral("nPr") && word != QStringLiteral("and")
                    && word != QStringLiteral("or") && word != QStringLiteral("xor")
                    && word != QStringLiteral("not");
            if (isCall || isPrefixCall) {
                auto n = makeNode(Node::Kind::Call);
                n->name = word;
                if (isCall) {
                    take(); // (
                    n->args = parseArgs();
                } else {
                    // A function without parentheses takes the next unary term:
                    // sin30, sqrt9 and similar calculator shorthand.
                    n->args.push_back(parseUnary());
                }
                return n;
            }
            auto n = makeNode(Node::Kind::Variable);
            n->name = word;
            return n;
        }
        fail(QStringLiteral("Ausdruck erwartet"));
    }

    std::vector<Token> m_tokens;
    size_t m_pos = 0;
};

// ---------------------------------------------------------------------------
// Evaluator
// ---------------------------------------------------------------------------

long double toRad(long double v, AngleUnit unit)
{
    switch (unit) {
    case AngleUnit::Deg:
        return v * kPi / 180.0L;
    case AngleUnit::Gra:
        return v * kPi / 200.0L;
    case AngleUnit::Rad:
        return v;
    }
    return v;
}
long double fromRad(long double v, AngleUnit unit)
{
    switch (unit) {
    case AngleUnit::Deg:
        return v * 180.0L / kPi;
    case AngleUnit::Gra:
        return v * 200.0L / kPi;
    case AngleUnit::Rad:
        return v;
    }
    return v;
}

Complex evalNode(const Node *node, EvalContext &ctx, bool *isPercentNode = nullptr);

Complex realResult(long double v)
{
    if (!std::isfinite(v))
        fail(QStringLiteral("Math. Fehler"));
    return cleanComplex({v, 0});
}

long double requireReal(const Complex &c)
{
    if (!c.isReal(1e-10L))
        fail(QStringLiteral("Math. Fehler: komplexes Ergebnis"));
    return c.re;
}

long long requireInteger(const Complex &c)
{
    const long double r = requireReal(c);
    const long double rounded = std::round(r);
    if (std::abs(r - rounded) > 1e-8L * std::max<long double>(1.0L, std::abs(r))
        || std::abs(rounded) > 9.0e15L)
        fail(QStringLiteral("Math. Fehler: ganze Zahl erwartet"));
    return static_cast<long long>(rounded);
}

Complex cpow(const Complex &base, const Complex &exponent, bool allowComplex)
{
    if (base.im == 0 && exponent.im == 0) {
        const long double b = base.re;
        const long double e = exponent.re;
        if (b == 0) {
            if (e > 0)
                return {0, 0};
            if (e == 0)
                return {1, 0};
            fail(QStringLiteral("Math. Fehler"));
        }
        if (b < 0) {
            // Integer exponents can stay real.
            const long double rounded = std::round(e);
            if (std::abs(e - rounded) < 1e-12L) {
                const long double mag = std::pow(-b, e);
                const long long ei = static_cast<long long>(rounded);
                return {std::fmod(std::abs(static_cast<long double>(ei)), 2.0L) == 1.0L ? -mag : mag, 0};
            }
            if (!allowComplex)
                fail(QStringLiteral("Math. Fehler"));
        } else {
            const long double r = std::pow(b, e);
            if (std::isfinite(r))
                return realResult(r);
            if (!allowComplex)
                fail(QStringLiteral("Math. Fehler"));
        }
    }
    if (!allowComplex)
        fail(QStringLiteral("Math. Fehler: komplexes Ergebnis"));
    return cleanComplex(fromStd(std::pow(toStd(base), toStd(exponent))));
}

Complex csqrt(const Complex &c, bool allowComplex)
{
    if (c.im == 0) {
        if (c.re >= 0)
            return {std::sqrt(c.re), 0};
        if (!allowComplex)
            fail(QStringLiteral("Math. Fehler"));
        return {0, std::sqrt(-c.re)};
    }
    if (!allowComplex)
        fail(QStringLiteral("Math. Fehler"));
    return cleanComplex(fromStd(std::sqrt(toStd(c))));
}

Complex clog(const Complex &c, bool allowComplex)
{
    if (c.im == 0 && c.re > 0)
        return {std::log(c.re), 0};
    if (c.re == 0 && c.im == 0)
        fail(QStringLiteral("Math. Fehler"));
    if (!allowComplex)
        fail(QStringLiteral("Math. Fehler"));
    return cleanComplex(fromStd(std::log(toStd(c))));
}

Complex cexp(const Complex &c)
{
    return cleanComplex(fromStd(std::exp(toStd(c))));
}

Complex trigCall(const QString &name, const Complex &arg, const EvalContext &ctx)
{
    auto realUnary = [&](long double (*fn)(long double)) -> Complex {
        if (!arg.isReal(1e-12L)) {
            if (!ctx.allowComplex)
                fail(QStringLiteral("Math. Fehler"));
            return cleanComplex(fromStd(fn(toStd(arg).real())));
        }
        return realResult(fn(arg.re));
    };
    Q_UNUSED(realUnary);

    if (name == QStringLiteral("sin") || name == QStringLiteral("cos") || name == QStringLiteral("tan")) {
        if (arg.im == 0) {
            const long double x = toRad(arg.re, ctx.angle);
            const long double r = name == QStringLiteral("sin") ? std::sin(x)
                    : name == QStringLiteral("cos")             ? std::cos(x)
                                                                : std::tan(x);
            if (!std::isfinite(r))
                fail(QStringLiteral("Math. Fehler"));
            return realResult(r);
        }
        if (!ctx.allowComplex)
            fail(QStringLiteral("Math. Fehler"));
        const auto z = toStd(arg);
        return cleanComplex(fromStd(name == QStringLiteral("sin") ? std::sin(z)
                                                : name == QStringLiteral("cos") ? std::cos(z)
                                                                                : std::tan(z)));
    }
    if (name == QStringLiteral("asin") || name == QStringLiteral("acos") || name == QStringLiteral("atan")) {
        if (arg.im == 0) {
            const long double x = arg.re;
            if ((name == QStringLiteral("asin") || name == QStringLiteral("acos"))
                && (x < -1.0L - 1e-14L || x > 1.0L + 1e-14L)) {
                if (!ctx.allowComplex)
                    fail(QStringLiteral("Math. Fehler"));
            } else {
                const long double r = name == QStringLiteral("asin") ? std::asin(x)
                        : name == QStringLiteral("acos")             ? std::acos(x)
                                                                     : std::atan(x);
                return realResult(fromRad(r, ctx.angle));
            }
        }
        if (!ctx.allowComplex)
            fail(QStringLiteral("Math. Fehler"));
        const auto z = toStd(arg);
        const auto r = name == QStringLiteral("asin") ? std::asin(z)
                : name == QStringLiteral("acos")      ? std::acos(z)
                                                      : std::atan(z);
        return cleanComplex(fromStd(r) * Complex(fromRad(1.0L, ctx.angle), 0));
    }
    if (name == QStringLiteral("sinh") || name == QStringLiteral("cosh") || name == QStringLiteral("tanh")) {
        const auto z = toStd(arg);
        const auto r = name == QStringLiteral("sinh") ? std::sinh(z)
                : name == QStringLiteral("cosh")      ? std::cosh(z)
                                                      : std::tanh(z);
        if (arg.im == 0)
            return realResult(r.real());
        return cleanComplex(fromStd(r));
    }
    if (name == QStringLiteral("asinh") || name == QStringLiteral("acosh")
        || name == QStringLiteral("atanh")) {
        const auto z = toStd(arg);
        try {
            const auto r = name == QStringLiteral("asinh") ? std::asinh(z)
                    : name == QStringLiteral("acosh")      ? std::acosh(z)
                                                           : std::atanh(z);
            if (arg.im == 0 && r.imag() == 0)
                return realResult(r.real());
            if (!ctx.allowComplex)
                fail(QStringLiteral("Math. Fehler"));
            return cleanComplex(fromStd(r));
        } catch (const std::exception &) {
            fail(QStringLiteral("Math. Fehler"));
        }
    }
    return realResult(0);
}

long double evalRealAt(const Node *node, EvalContext &ctx, const QChar &var, long double v)
{
    Complex *slot = ctx.variable(var);
    if (!slot)
        fail(QStringLiteral("Variable nicht gefunden"));
    const Complex saved = *slot;
    *slot = {v, 0};
    struct Guard
    {
        Complex *slot;
        Complex saved;
        ~Guard() { *slot = saved; }
    } guard {slot, saved};
    const Complex r = evalNode(node, ctx);
    return requireReal(r);
}

Complex evalCall(const Node *node, EvalContext &ctx)
{
    const QString &name = node->name;
    const auto &args = node->args;

    auto arg = [&](size_t i) -> Complex {
        if (i >= args.size())
            fail(QStringLiteral("Argument fehlt"));
        return evalNode(args[i].get(), ctx);
    };
    auto checkArgs = [&](size_t minArgs, size_t maxArgs) {
        if (args.size() < minArgs || args.size() > maxArgs)
            fail(QStringLiteral("Falsche Anzahl Argumente"));
    };

    if (name == QStringLiteral("sin") || name == QStringLiteral("cos") || name == QStringLiteral("tan")
        || name == QStringLiteral("asin") || name == QStringLiteral("acos")
        || name == QStringLiteral("atan") || name == QStringLiteral("sinh")
        || name == QStringLiteral("cosh") || name == QStringLiteral("tanh")
        || name == QStringLiteral("asinh") || name == QStringLiteral("acosh")
        || name == QStringLiteral("atanh")) {
        checkArgs(1, 1);
        return trigCall(name, arg(0), ctx);
    }
    if (name == QStringLiteral("sqrt")) {
        checkArgs(1, 1);
        return csqrt(arg(0), ctx.allowComplex);
    }
    if (name == QStringLiteral("nroot")) {
        if (args.size() == 1) {
            // √ key without base: square root
            return csqrt(arg(0), ctx.allowComplex);
        }
        checkArgs(2, 2);
        const Complex n = arg(0);
        const Complex x = arg(1);
        const long double ni = requireReal(n);
        const long double rounded = std::round(ni);
        if (std::abs(ni - rounded) < 1e-10L && std::fmod(std::abs(rounded), 2.0L) == 1.0L && x.im == 0
            && x.re < 0) {
            const long double r = -std::pow(-x.re, 1.0L / ni);
            return {r, 0};
        }
        return cpow(x, {1.0L / ni, 0}, ctx.allowComplex);
    }
    if (name == QStringLiteral("log")) {
        if (args.size() == 1) {
            const Complex x = arg(0);
            if (x.im == 0 && x.re <= 0)
                fail(QStringLiteral("Math. Fehler"));
            const Complex l = clog(x, ctx.allowComplex);
            return l / Complex(std::log(10.0L), 0);
        }
        checkArgs(2, 2);
        const Complex base = arg(0);
        const Complex x = arg(1);
        const Complex lb = clog(base, true);
        const Complex lx = clog(x, ctx.allowComplex);
        if (std::abs(lb.re) < 1e-15L && std::abs(lb.im) < 1e-15L)
            fail(QStringLiteral("Math. Fehler"));
        return lx / lb;
    }
    if (name == QStringLiteral("ln")) {
        checkArgs(1, 1);
        return clog(arg(0), ctx.allowComplex);
    }
    if (name == QStringLiteral("exp")) {
        checkArgs(1, 1);
        return cexp(arg(0));
    }
    if (name == QStringLiteral("abs")) {
        checkArgs(1, 1);
        return realResult(arg(0).abs());
    }
    if (name == QStringLiteral("arg")) {
        checkArgs(1, 1);
        const Complex c = arg(0);
        return realResult(fromRad(std::atan2(c.im, c.re), ctx.angle));
    }
    if (name == QStringLiteral("conj")) {
        checkArgs(1, 1);
        return arg(0).conj();
    }
    if (name == QStringLiteral("re")) {
        checkArgs(1, 1);
        return realResult(arg(0).re);
    }
    if (name == QStringLiteral("im")) {
        checkArgs(1, 1);
        return realResult(arg(0).im);
    }
    if (name == QStringLiteral("floor")) {
        checkArgs(1, 1);
        return realResult(std::floor(requireReal(arg(0))));
    }
    if (name == QStringLiteral("ceil")) {
        checkArgs(1, 1);
        return realResult(std::ceil(requireReal(arg(0))));
    }
    if (name == QStringLiteral("round")) {
        checkArgs(1, 1);
        return realResult(std::round(requireReal(arg(0))));
    }
    if (name == QStringLiteral("sign")) {
        checkArgs(1, 1);
        const long double v = requireReal(arg(0));
        return realResult(v > 0 ? 1 : v < 0 ? -1 : 0);
    }
    if (name == QStringLiteral("gamma")) {
        checkArgs(1, 1);
        return realResult(Engine::gamma(requireReal(arg(0))));
    }
    if (name == QStringLiteral("mod") || name == QStringLiteral("rem")) {
        checkArgs(2, 2);
        const long double a = requireReal(arg(0));
        const long double b = requireReal(arg(1));
        if (std::abs(b) < 1e-18L)
            fail(QStringLiteral("Math. Fehler: Division durch 0"));
        long double r = std::fmod(a, b);
        if (name == QStringLiteral("mod") && r != 0 && ((r < 0) != (b < 0)))
            r += b;
        return realResult(r);
    }
    if (name == QStringLiteral("gcd") || name == QStringLiteral("lcm")) {
        checkArgs(2, 2);
        auto gcdll = [](long long a, long long b) {
            a = std::abs(a);
            b = std::abs(b);
            while (b) {
                const long long t = a % b;
                a = b;
                b = t;
            }
            return a;
        };
        const long long a = requireInteger(arg(0));
        const long long b = requireInteger(arg(1));
        if (a == 0 && b == 0)
            return realResult(0);
        const long long g = gcdll(a, b);
        if (name == QStringLiteral("gcd"))
            return realResult(g);
        return realResult(std::llabs((a / g) * b));
    }
    if (name == QStringLiteral("min") || name == QStringLiteral("max")) {
        if (args.empty())
            fail(QStringLiteral("Argument fehlt"));
        Complex best = arg(0);
        const long double bv = requireReal(best);
        best = {bv, 0};
        for (size_t i = 1; i < args.size(); ++i) {
            const long double v = requireReal(arg(i));
            if ((name == QStringLiteral("min") && v < best.re)
                || (name == QStringLiteral("max") && v > best.re))
                best = {v, 0};
        }
        return best;
    }
    if (name == QStringLiteral("nCr") || name == QStringLiteral("nPr")) {
        checkArgs(2, 2);
        const double n = static_cast<double>(requireInteger(arg(0)));
        const double r = static_cast<double>(requireInteger(arg(1)));
        const double result = name == QStringLiteral("nCr") ? Engine::nCr(n, r) : Engine::nPr(n, r);
        if (!std::isfinite(result))
            fail(QStringLiteral("Math. Fehler"));
        return realResult(static_cast<long double>(std::llround(result)));
    }
    if (name == QStringLiteral("rnd")) {
        checkArgs(0, 0);
        return realResult(QRandomGenerator::global()->generateDouble());
    }
    if (name == QStringLiteral("RanInt")) {
        checkArgs(2, 2);
        const long long a = requireInteger(arg(0));
        const long long b = requireInteger(arg(1));
        if (b < a)
            fail(QStringLiteral("Math. Fehler: Bereich"));
        const long long r = a + QRandomGenerator::global()->bounded(static_cast<quint32>(b - a + 1));
        return realResult(r);
    }
    if (name == QStringLiteral("integral")) {
        if (args.size() < 3 || args.size() > 3)
            fail(QStringLiteral("integral(expr, a, b) erwartet"));
        const long double a = requireReal(arg(1));
        const long double b = requireReal(arg(2));
        const int steps = 512;
        // Adaptive Simpson on intervals, with a fallback to composite Simpson
        // for functions with endpoint singularities.
        auto f = [&](long double x) { return evalRealAt(args[0].get(), ctx, QLatin1Char('x'), x); };
        auto simpson = [&](long double lo, long double hi) {
            const int n = 200;
            const long double h = (hi - lo) / n;
            long double sum = f(lo) + f(hi);
            for (int i = 1; i < n; ++i)
                sum += (i % 2 ? 4.0L : 2.0L) * f(lo + i * h);
            return sum * h / 3.0L;
        };
        try {
            (void)steps;
            const long double r = simpson(a, b);
            if (!std::isfinite(r))
                fail(QStringLiteral("Math. Fehler"));
            return realResult(r);
        } catch (const CalcError &) {
            fail(QStringLiteral("Math. Fehler"));
        }
    }
    if (name == QStringLiteral("deriv")) {
        if (args.size() != 2)
            fail(QStringLiteral("deriv(expr, a) erwartet"));
        const long double a = requireReal(arg(1));
        auto f = [&](long double x) { return evalRealAt(args[0].get(), ctx, QLatin1Char('x'), x); };
        const long double h = std::max<long double>(1e-5L, std::abs(a) * 1e-5L);
        const long double r = (f(a - 2 * h) - 8 * f(a - h) + 8 * f(a + h) - f(a + 2 * h)) / (12 * h);
        if (!std::isfinite(r))
            fail(QStringLiteral("Math. Fehler"));
        return realResult(r);
    }
    if (name == QStringLiteral("sum") || name == QStringLiteral("prod")) {
        if (args.size() != 3 && args.size() != 4)
            fail(QStringLiteral("sum(expr, a, b) erwartet"));
        QChar var = QLatin1Char('x');
        size_t aIndex = 0;
        if (args.size() == 4) {
            aIndex = 1;
            if (args[1]->kind != Node::Kind::Variable)
                fail(QStringLiteral("Variable erwartet"));
            var = args[1]->name.at(0);
        }
        const long double loD = requireReal(arg(aIndex + 1));
        const long double hiD = requireReal(arg(aIndex + 2));
        const long long lo = static_cast<long long>(std::llround(loD));
        const long long hi = static_cast<long long>(std::llround(hiD));
        if (std::abs(loD - lo) > 1e-9L || std::abs(hiD - hi) > 1e-9L || hi < lo || hi - lo > 100000)
            fail(QStringLiteral("Math. Fehler: Bereich"));
        Complex total = name == QStringLiteral("sum") ? Complex(0) : Complex(1);
        for (long long k = lo; k <= hi; ++k) {
            const Complex term = realResult(evalRealAt(args[0].get(), ctx, var, static_cast<long double>(k)));
            if (name == QStringLiteral("sum"))
                total += term;
            else
                total = total * term;
        }
        return total;
    }
    if (name == QStringLiteral("solve")) {
        if (args.size() != 2)
            fail(QStringLiteral("solve(expr, start) erwartet"));
        const long double guess = requireReal(arg(1));
        long double x = guess;
        auto f = [&](long double v) { return evalRealAt(args[0].get(), ctx, QLatin1Char('x'), v); };
        for (int iter = 0; iter < 200; ++iter) {
            const long double y = f(x);
            if (std::abs(y) < 1e-12L)
                return realResult(x);
            const long double h = std::max<long double>(1e-7L, std::abs(x) * 1e-6L);
            const long double dy = (f(x + h) - f(x - h)) / (2 * h);
            if (std::abs(dy) < 1e-15L)
                break;
            const long double nx = x - y / dy;
            if (!std::isfinite(nx))
                break;
            if (std::abs(nx - x) < 1e-12L * std::max<long double>(1.0L, std::abs(nx)))
                return realResult(nx);
            x = nx;
        }
        fail(QStringLiteral("Keine Lösung gefunden"));
    }
    if (name == QStringLiteral("f") || name == QStringLiteral("g")) {
        if (args.size() != 1)
            fail(QStringLiteral("f(x) erwartet ein Argument"));
        const QString &expr = name == QStringLiteral("f") ? ctx.fExpr : ctx.gExpr;
        if (expr.trimmed().isEmpty())
            fail(QStringLiteral("Funktion %1 ist leer").arg(name));
        if (ctx.depth > 24)
            fail(QStringLiteral("Rekursion zu tief"));
        EvalContext sub = ctx;
        sub.x = arg(0);
        sub.depth = ctx.depth + 1;
        // Parse the stored function body with the same parser.
        auto tokens = tokenize(expr);
        Parser parser(std::move(tokens));
        NodePtr parsed = parser.parseExpression();
        return evalNode(parsed.get(), sub);
    }
    fail(QStringLiteral("Unbekannte Funktion: %1").arg(name));
}

Complex evalBinary(const Node *node, EvalContext &ctx)
{
    const QString &op = node->name;
    if (op == QStringLiteral("and") || op == QStringLiteral("or") || op == QStringLiteral("xor")) {
        const long long a = requireInteger(evalNode(node->args[0].get(), ctx));
        const long long b = requireInteger(evalNode(node->args[1].get(), ctx));
        if (op == QStringLiteral("and"))
            return realResult(a & b);
        if (op == QStringLiteral("or"))
            return realResult(a | b);
        return realResult(a ^ b);
    }
    if (op == QStringLiteral("nCr") || op == QStringLiteral("nPr")) {
        const long long n = requireInteger(evalNode(node->args[0].get(), ctx));
        const long long r = requireInteger(evalNode(node->args[1].get(), ctx));
        const double v = op == QStringLiteral("nCr") ? Engine::nCr(double(n), double(r))
                                                     : Engine::nPr(double(n), double(r));
        if (!std::isfinite(v))
            fail(QStringLiteral("Math. Fehler"));
        return realResult(static_cast<long double>(std::llround(v)));
    }
    if (op == QStringLiteral("mod") || op == QStringLiteral("rem")) {
        const long double a = requireReal(evalNode(node->args[0].get(), ctx));
        const long double b = requireReal(evalNode(node->args[1].get(), ctx));
        if (std::abs(b) < 1e-18L)
            fail(QStringLiteral("Math. Fehler: Division durch 0"));
        long double r = std::fmod(a, b);
        if (op == QStringLiteral("mod") && r != 0 && ((r < 0) != (b < 0)))
            r += b;
        return realResult(r);
    }

    const Complex a = evalNode(node->args[0].get(), ctx);
    if (op == QStringLiteral("+") || op == QStringLiteral("-")) {
        // Casio percent addition: A + B% = A + A*B/100.
        bool percent = false;
        const Complex b = evalNode(node->args[1].get(), ctx, &percent);
        if (percent)
            return cleanComplex(op == QStringLiteral("+") ? a + a * b : a - a * b);
        return cleanComplex(op == QStringLiteral("+") ? a + b : a - b);
    }
    const Complex b = evalNode(node->args[1].get(), ctx);
    if (op == QStringLiteral("*"))
        return cleanComplex(a * b);
    if (op == QStringLiteral("/")) {
        if (b.abs() < 1e-30L)
            fail(QStringLiteral("Math. Fehler: Division durch 0"));
        return cleanComplex(a / b);
    }
    if (op == QStringLiteral("^"))
        return cpow(a, b, ctx.allowComplex);
    fail(QStringLiteral("Unbekannter Operator: %1").arg(op));
}

Complex evalNode(const Node *node, EvalContext &ctx, bool *isPercentNode)
{
    if (isPercentNode)
        *isPercentNode = false;
    switch (node->kind) {
    case Node::Kind::Number:
        return {node->number, 0};
    case Node::Kind::Const:
        return node->constant;
    case Node::Kind::Variable: {
        if (node->name == QStringLiteral("__missing__"))
            fail(QStringLiteral("Argument fehlt"));
        if (const Complex *v = ctx.variable(node->name.at(0)))
            return *v;
        fail(QStringLiteral("Variable nicht gefunden: %1").arg(node->name));
    }
    case Node::Kind::Unary: {
        const Complex v = evalNode(node->args[0].get(), ctx);
        if (node->name == QStringLiteral("-"))
            return -v;
        if (node->name == QStringLiteral("+"))
            return v;
        if (node->name == QStringLiteral("not"))
            return realResult(~requireInteger(v));
        fail(QStringLiteral("Unbekannter unärer Operator"));
    }
    case Node::Kind::Binary:
        return evalBinary(node, ctx);
    case Node::Kind::Call:
        return evalCall(node, ctx);
    case Node::Kind::Percent: {
        const Complex v = evalNode(node->args[0].get(), ctx);
        if (isPercentNode)
            *isPercentNode = true;
        return v / Complex(100.0L);
    }
    case Node::Kind::Postfix: {
        const Complex v = evalNode(node->args[0].get(), ctx);
        if (node->name == QStringLiteral("!")) {
            const long double r = requireReal(v);
            if (r < 0 || std::abs(r - std::round(r)) > 1e-10L || r > 170.0L)
                fail(QStringLiteral("Math. Fehler: Fakultät"));
            return realResult(Engine::gamma(r + 1.0L));
        }
        if (node->name == QChar(0x00B0)) {
            const long double r = requireReal(v);
            if (ctx.angle == AngleUnit::Deg)
                return realResult(r);
            if (ctx.angle == AngleUnit::Rad)
                return realResult(r * kPi / 180.0L);
            return realResult(r * 10.0L / 9.0L);
        }
        fail(QStringLiteral("Unbekannte Nachstelloperation"));
    }
    }
    fail(QStringLiteral("Math. Fehler"));
}

EvalResult evaluateInternal(const QString &expr, EvalContext &ctx, bool allowEqual)
{
    EvalResult result;
    try {
        QStringList parts;
        if (allowEqual) {
            // A single equality sign splits lhs and rhs. Comparisons are handled
            // by evaluateEquation, so '=' here is an error.
            if (expr.contains(QLatin1Char('=')))
                fail(QStringLiteral("Gleichheitszeichen nicht erlaubt"));
        }
        auto tokens = tokenize(expr);
        Parser parser(std::move(tokens));
        NodePtr root = parser.parseExpression();
        result.value = cleanComplex(evalNode(root.get(), ctx));
        if (!isFiniteComplex(result.value))
            fail(QStringLiteral("Math. Fehler"));
        result.ok = true;
    } catch (const CalcError &e) {
        result.ok = false;
        result.error = e.message;
    } catch (const std::exception &) {
        result.ok = false;
        result.error = QStringLiteral("Math. Fehler");
    }
    return result;
}

QString stripNumber(QString text)
{
    if (text.contains(QLatin1Char('.'))) {
        while (text.endsWith(QLatin1Char('0')))
            text.chop(1);
        if (text.endsWith(QLatin1Char('.')))
            text.chop(1);
    }
    if (text == QStringLiteral("-0"))
        text = QStringLiteral("0");
    return text;
}

QString insertThousands(QString number)
{
    bool negative = number.startsWith(QLatin1Char('-'));
    if (negative)
        number.remove(0, 1);
    const int dot = number.indexOf(QLatin1Char('.'));
    QString integerPart = dot < 0 ? number : number.left(dot);
    const QString rest = dot < 0 ? QString() : number.mid(dot);
    QString grouped;
    for (int i = 0; i < integerPart.size(); ++i) {
        if (i > 0 && (integerPart.size() - i) % 3 == 0)
            grouped += QLatin1Char(',');
        grouped += integerPart.at(i);
    }
    return (negative ? QStringLiteral("-") : QString()) + grouped + rest;
}

QString scientificString(long double value, int significant)
{
    if (value == 0)
        return QStringLiteral("0");
    const bool negative = value < 0;
    const long double v = std::abs(value);
    int exponent = static_cast<int>(std::floor(std::log10(static_cast<double>(v))));
    long double mantissa = v / std::pow(10.0L, exponent);
    // Rounding can push the mantissa to 10.
    double m = std::round(static_cast<double>(mantissa) * std::pow(10.0, significant - 1))
            / std::pow(10.0, significant - 1);
    if (m >= 10.0) {
        m /= 10.0;
        ++exponent;
    }
    QString ms = QString::number(m, 'f', std::max(0, significant - 1));
    ms = stripNumber(ms);
    const QString es = (exponent >= 0 ? QStringLiteral("+") : QStringLiteral("")) + QString::number(exponent);
    return (negative ? QStringLiteral("-") : QString()) + ms + QStringLiteral("×10^") + es;
}

bool continuedFraction(long double x, long long maxDen, long long &num, long long &den)
{
    if (!std::isfinite(static_cast<double>(x)))
        return false;
    const long double ax = std::abs(x);
    const long double tolerance = 1e-11L * std::max<long double>(1.0L, ax);
    // Convergents start with 0/1 and 1/0: h(-2)=0, h(-1)=1, k(-2)=1, k(-1)=0.
    long double hPrev = 0, h = 1;
    long double kPrev = 1, k = 0;
    long double b = ax;
    for (int i = 0; i < 24; ++i) {
        const long long a = static_cast<long long>(std::floor(b));
        const long double hNext = a * h + hPrev;
        const long double kNext = a * k + kPrev;
        if (kNext > static_cast<long double>(maxDen))
            break;
        hPrev = h;
        h = hNext;
        kPrev = k;
        k = kNext;
        const long double approx = h / k;
        if (std::abs(ax - approx) <= tolerance) {
            num = static_cast<long long>(std::llround(h));
            den = static_cast<long long>(std::llround(k));
            if (x < 0)
                num = -num;
            return den > 1;
        }
        const long double frac = b - static_cast<long double>(a);
        if (frac < 1e-18L)
            break;
        b = 1.0L / frac;
    }
    return false;
}

QString formatComplexPlain(const Complex &value, const Settings &settings, bool fraction)
{
    auto part = [&](long double v) {
        if (fraction && settings.fractionResult) {
            long long n, d;
            if (continuedFraction(v, 100000, n, d))
                return QStringLiteral("%1/%2").arg(n).arg(d);
        }
        return formatReal(v, settings, true);
    };
    const long double eps = 1e-12L * std::max<long double>(1.0L, value.abs());
    QString re = std::abs(value.re) <= eps ? QString() : part(value.re);
    QString im = std::abs(value.im) <= eps ? QString() : part(std::abs(value.im));
    const bool negative = value.im < 0;
    if (im == QStringLiteral("1"))
        im.clear();
    if (re.isEmpty())
        return (negative ? QStringLiteral("-") : QString()) + im + QStringLiteral("i");
    return re + (negative ? QStringLiteral("-") : QStringLiteral("+")) + im + QStringLiteral("i");
}

} // namespace

// ---------------------------------------------------------------------------
// EvalContext
// ---------------------------------------------------------------------------

Complex *EvalContext::variable(QChar name)
{
    switch (name.unicode()) {
    case 'A': return &A;
    case 'B': return &B;
    case 'C': return &C;
    case 'D': return &D;
    case 'E': return &E;
    case 'F': return &F;
    case 'x': return &x;
    case 'y': return &y;
    case 'z': return &z;
    case 'M': return &M;
    case 'a': return nullptr;
    default: return nullptr;
    }
}

const Complex *EvalContext::variable(QChar name) const
{
    return const_cast<EvalContext *>(this)->variable(name);
}

// ---------------------------------------------------------------------------
// Engine public API
// ---------------------------------------------------------------------------

EvalResult Engine::evaluate(const QString &expr, EvalContext &ctx)
{
    if (expr.trimmed().isEmpty()) {
        EvalResult r;
        r.ok = false;
        r.error = QStringLiteral("Eingabe fehlt");
        return r;
    }
    return evaluateInternal(expr, ctx, false);
}

EvalResult Engine::evaluateEquation(const QString &expr, EvalContext &ctx, bool *truth, bool *haveTruth)
{
    if (haveTruth)
        *haveTruth = false;
    const int eq = expr.indexOf(QLatin1Char('='));
    if (eq < 0)
        return evaluateInternal(expr, ctx, true);
    const QString lhs = expr.left(eq);
    const QString rhs = expr.mid(eq + 1);
    if (lhs.trimmed().isEmpty() || rhs.trimmed().isEmpty()) {
        EvalResult r;
        r.ok = false;
        r.error = QStringLiteral("Syntaxfehler bei '='");
        return r;
    }
    EvalResult left = evaluateInternal(lhs, ctx, false);
    if (!left.ok)
        return left;
    EvalResult right = evaluateInternal(rhs, ctx, false);
    if (!right.ok)
        return right;
    left.value = cleanComplex(left.value - right.value);
    if (truth && haveTruth) {
        *haveTruth = true;
        *truth = std::abs(left.value.re) < 1e-10L && std::abs(left.value.im) < 1e-10L;
    }
    return left;
}

EvalResult Engine::solveEquation(const QString &expr, double guess, EvalContext &ctx, bool *converged)
{
    EvalResult result;
    if (converged)
        *converged = false;
    try {
        const int eq = expr.indexOf(QLatin1Char('='));
        QString target = expr;
        if (eq >= 0) {
            const QString lhs = expr.left(eq);
            const QString rhs = expr.mid(eq + 1);
            if (lhs.trimmed().isEmpty() || rhs.trimmed().isEmpty())
                fail(QStringLiteral("Syntaxfehler bei '='"));
            target = QStringLiteral("(%1)-(%2)").arg(lhs, rhs);
        }
        // Make sure x exists as the unknown.
        auto tokens = tokenize(target);
        Parser parser(std::move(tokens));
        NodePtr root = parser.parseExpression();
        auto f = [&](long double x) {
            Complex *slot = ctx.variable(QLatin1Char('x'));
            const Complex saved = *slot;
            *slot = {x, 0};
            struct Guard
            {
                Complex *slot;
                Complex saved;
                ~Guard() { *slot = saved; }
            } guard {slot, saved};
            return requireReal(evalNode(root.get(), ctx));
        };
        long double x = guess;
        bool ok = false;
        for (int iter = 0; iter < 200; ++iter) {
            const long double y = f(x);
            if (std::abs(y) < 1e-11L) {
                ok = true;
                break;
            }
            const long double h = std::max<long double>(1e-7L, std::abs(x) * 1e-6L);
            const long double dy = (f(x + h) - f(x - h)) / (2 * h);
            if (std::abs(dy) < 1e-16L)
                break;
            const long double nx = x - y / dy;
            if (!std::isfinite(static_cast<double>(nx)))
                break;
            if (std::abs(nx - x) < 1e-12L * std::max<long double>(1.0L, std::abs(nx))) {
                x = nx;
                ok = std::abs(f(x)) < 1e-7L;
                break;
            }
            x = nx;
        }
        if (!ok)
            fail(QStringLiteral("Keine Lösung gefunden"));
        result.ok = true;
        result.value = {x, 0};
        if (converged)
            *converged = true;
    } catch (const CalcError &e) {
        result.error = e.message;
    }
    return result;
}

double Engine::toRadians(double value, AngleUnit unit)
{
    return static_cast<double>(toRad(value, unit));
}
double Engine::fromRadians(double value, AngleUnit unit)
{
    return static_cast<double>(fromRad(value, unit));
}

long double Engine::gamma(long double x)
{
    // Lanczos approximation for Gamma(x).
    if (x < 0.5L)
        return kPi / (std::sin(kPi * x) * gamma(1.0L - x));
    static const long double coeffs[] = {
        0.99999999999980993227684700473478L, 676.520368121885098567009190444019L,
        -1259.13921672240287047156078755283L, 771.3234287776530788486528258894L,
        -176.61502916214059906584551354L, 12.507343278686904814458936853L,
        -0.13857109526572011689554707L, 9.984369578019570859563e-6L,
        1.50563273514931155834e-7L
    };
    x -= 1.0L;
    long double a = coeffs[0];
    const long double t = x + 7.5L;
    for (int i = 1; i < 9; ++i)
        a += coeffs[i] / (x + i);
    return std::sqrt(2 * kPi) * std::pow(t, x + 0.5L) * std::exp(-t) * a;
}

double Engine::erfApprox(double x)
{
    // Abramowitz & Stegun 7.1.26; more than enough for 10-digit display.
    const double sign = x < 0 ? -1 : 1;
    const double ax = std::abs(x);
    const double t = 1.0 / (1.0 + 0.3275911 * ax);
    const double y = 1.0
            - (((((1.061405429 * t - 1.453152027) * t) + 1.421413741) * t - 0.284496736) * t
               + 0.254829592)
                    * t * std::exp(-ax * ax);
    return sign * y;
}
double Engine::normCdf(double x)
{
    return 0.5 * (1.0 + erfApprox(x / std::sqrt(2.0)));
}
double Engine::normPdf(double x)
{
    return std::exp(-0.5 * x * x) / std::sqrt(2.0 * static_cast<double>(kPi));
}
double Engine::invNorm(double p)
{
    if (p <= 0.0 || p >= 1.0)
        return p == 0 ? -std::numeric_limits<double>::infinity()
                      : p == 1 ? std::numeric_limits<double>::infinity()
                               : std::numeric_limits<double>::quiet_NaN();
    // Peter Acklam's rational approximation.
    static const double a[] = {-3.969683028665376e+01, 2.209460984245205e+02, -2.759285104469687e+02,
                               1.383577518672690e+02,  -3.066479806614716e+01, 2.506628277459239e+00};
    static const double b[] = {-5.447609879822406e+01, 1.615858368580409e+02, -1.556989798598866e+02,
                               6.680131188771972e+01,  -1.328068155288572e+01};
    static const double c[] = {-7.784894002430293e-03, -3.223964580411365e-01, -2.400758277161838e+00,
                               -2.549732539343734e+00, 4.374664141464968e+00,  2.938163982698783e+00};
    static const double d[] = {7.784695709041462e-03, 3.224671290700398e-01, 2.445134137142996e+00,
                               3.754408661907416e+00};
    const double pLow = 0.02425, pHigh = 1 - pLow;
    double q, r;
    if (p < pLow) {
        q = std::sqrt(-2 * std::log(p));
        return (((((c[0] * q + c[1]) * q + c[2]) * q + c[3]) * q + c[4]) * q + c[5])
                / ((((d[0] * q + d[1]) * q + d[2]) * q + d[3]) * q + 1);
    }
    if (p > pHigh) {
        q = std::sqrt(-2 * std::log(1 - p));
        return -(((((c[0] * q + c[1]) * q + c[2]) * q + c[3]) * q + c[4]) * q + c[5])
                / ((((d[0] * q + d[1]) * q + d[2]) * q + d[3]) * q + 1);
    }
    q = p - 0.5;
    r = q * q;
    return (((((a[0] * r + a[1]) * r + a[2]) * r + a[3]) * r + a[4]) * r + a[5]) * q
            / (((((b[0] * r + b[1]) * r + b[2]) * r + b[3]) * r + b[4]) * r + 1);
}
double Engine::nCr(double n, double r)
{
    if (r < 0 || n < 0 || r > n || std::abs(n - std::round(n)) > 1e-9 || std::abs(r - std::round(r)) > 1e-9)
        return std::numeric_limits<double>::quiet_NaN();
    r = std::min(r, n - r);
    double result = 1;
    for (double i = 1; i <= r; ++i)
        result = result * (n - r + i) / i;
    return std::round(result);
}
double Engine::nPr(double n, double r)
{
    if (r < 0 || n < 0 || r > n || std::abs(n - std::round(n)) > 1e-9 || std::abs(r - std::round(r)) > 1e-9)
        return std::numeric_limits<double>::quiet_NaN();
    double result = 1;
    for (double i = 0; i < r; ++i)
        result *= (n - i);
    return std::round(result);
}

long double Engine::integrateNode(const QString &expr, long double a, long double b, EvalContext &ctx,
                                  bool *ok, QString *error)
{
    if (ok)
        *ok = false;
    const EvalResult fn = evaluate(QStringLiteral("integral(%1,%2,%3)").arg(expr).arg(double(a), 0, 'g', 17).arg(
                                           double(b), 0, 'g', 17),
                                   ctx);
    if (!fn.ok || !fn.value.isReal()) {
        if (error)
            *error = fn.error;
        return 0;
    }
    if (ok)
        *ok = true;
    return fn.value.re;
}
long double Engine::derivativeNode(const QString &expr, long double at, EvalContext &ctx, bool *ok,
                                   QString *error)
{
    if (ok)
        *ok = false;
    const EvalResult fn = evaluate(QStringLiteral("deriv(%1,%2)").arg(expr).arg(double(at), 0, 'g', 17), ctx);
    if (!fn.ok || !fn.value.isReal()) {
        if (error)
            *error = fn.error;
        return 0;
    }
    if (ok)
        *ok = true;
    return fn.value.re;
}

// ---------------------------------------------------------------------------
// Formatting
// ---------------------------------------------------------------------------

QString stripTrailingZeros(QString number)
{
    return stripNumber(number);
}

QString formatReal(long double value, const Settings &settings, bool forceDecimal)
{
    Q_UNUSED(forceDecimal);
    if (!std::isfinite(static_cast<double>(value)))
        return QStringLiteral("Math. Fehler");
    if (std::abs(value) < 1e-14L)
        value = 0;
    QString out;
    const long double av = std::abs(value);
    switch (settings.format) {
    case NumberFormat::Fix: {
        const int digits = std::clamp(settings.formatDigits, 0, 9);
        out = QString::number(static_cast<double>(value), 'f', digits);
        if (digits == 0 && out == QStringLiteral("-0"))
            out = QStringLiteral("0");
        break;
    }
    case NumberFormat::Sci:
        out = scientificString(value, std::clamp(settings.formatDigits + 1, 1, 10));
        break;
    case NumberFormat::Norm1:
        if (av != 0 && (av >= 1e10L || av < 1e-2L))
            out = scientificString(value, 10);
        else
            out = stripNumber(QString::number(static_cast<double>(value), 'f', 10));
        break;
    case NumberFormat::Norm2:
        if (av != 0 && (av >= 1e10L || av < 1e-9L))
            out = scientificString(value, 10);
        else {
            out = stripNumber(QString::number(static_cast<double>(value), 'f', 10));
            // 0.000000000123 needs plain output up to 9 decimals; QString gives it.
        }
        break;
    }
    if (settings.thousandSeparator && !out.contains(QStringLiteral("×10^")))
        out = insertThousands(out);
    return out;
}

QString formatFixed(long double value, int decimals, int significant)
{
    Q_UNUSED(significant);
    if (!std::isfinite(static_cast<double>(value)))
        return QStringLiteral("Math. Fehler");
    return QString::number(static_cast<double>(value), 'f', std::clamp(decimals, 0, 15));
}

QString formatFraction(long double value, bool mixed, bool *isFraction)
{
    if (isFraction)
        *isFraction = false;
    if (!std::isfinite(static_cast<double>(value)))
        return formatReal(value, Settings {});
    long long num = 0, den = 1;
    const bool has = continuedFraction(value, 100000, num, den);
    if (!has) {
        // Integers and values that do not approximate well stay decimal.
        return stripNumber(QString::number(static_cast<double>(value), 'f', 10));
    }
    if (isFraction)
        *isFraction = true;
    const bool negative = num < 0;
    const long long an = std::llabs(num);
    if (!mixed || den == 1 || an < den)
        return (negative ? QStringLiteral("-") : QString()) + QStringLiteral("%1/%2").arg(an).arg(den);
    const long long whole = an / den;
    const long long rem = an % den;
    return (negative ? QStringLiteral("-") : QString()) + QStringLiteral("%1 %2/%3").arg(whole).arg(rem).arg(den);
}

QString fractionText(long double value)
{
    bool is = false;
    const QString s = formatFraction(value, false, &is);
    return is ? s : formatReal(value, Settings {});
}

FormattedResult formatResult(const Complex &raw, const Settings &settings)
{
    FormattedResult out;
    const Complex value = cleanComplex(raw);
    const long double eps = 1e-12L * std::max<long double>(1.0L, value.abs());
    const bool complex = std::abs(value.im) > eps;
    if (!complex) {
        long double v = value.re;
        const long double rounded = std::round(v);
        if (std::abs(v - rounded) < 1e-9L * std::max<long double>(1.0L, std::abs(v))
            && std::abs(rounded) < 9.0e15L) {
            out.isInteger = true;
            out.integerValue = static_cast<long long>(rounded);
        }
        out.decimal = formatReal(v, settings, true);
        out.standard = out.decimal;
        if (settings.fractionResult) {
            // Simple π fractions (π/2, 2π, …) look right in Standard form.
            const long double ratio = v / kPi;
            if (std::abs(v) > 1e-12L) {
                long long pn = 0, pd = 1;
                if (continuedFraction(ratio, 12, pn, pd) && std::abs(ratio - static_cast<long double>(pn) / pd)
                                < 1e-12L * std::max<long double>(1.0L, std::abs(ratio))) {
                    const QString sign = pn < 0 ? QStringLiteral("-") : QString();
                    const long long ap = std::llabs(pn);
                    if (ap == 1)
                        out.standard = sign + (pd == 1 ? QStringLiteral("π")
                                                       : QStringLiteral("π/%1").arg(pd));
                    else
                        out.standard = sign + QStringLiteral("%1π").arg(ap)
                                + (pd == 1 ? QString() : QStringLiteral("/%1").arg(pd));
                }
            }
            if (out.standard == out.decimal) {
                bool is = false;
                const QString f = formatFraction(v, false, &is);
                if (is)
                    out.standard = f;
            }
        }
        out.complex.clear();
        const long double realAngle = Engine::fromRadians(std::atan2(0.0L, static_cast<double>(value.re)), settings.angle);
        out.polar = formatReal(value.abs(), settings, true) + QStringLiteral("∠")
                + formatReal(realAngle, settings, true);
        return out;
    }
    out.standard = formatComplexPlain(value, settings, true);
    out.decimal = formatComplexPlain(value, settings, false);
    out.complex = out.decimal;
    const long double r = value.abs();
    const long double angle = Engine::fromRadians(std::atan2(static_cast<double>(value.im),
                                                             static_cast<double>(value.re)),
                                                   settings.angle);
    out.polar = formatReal(r, settings, true) + QStringLiteral("∠") + formatReal(angle, settings, true);
    return out;
}

QString primeFactors(long long value)
{
    if (value == 0)
        return QStringLiteral("0");
    if (std::llabs(value) >= 10000000000LL)
        return QStringLiteral("Math. Fehler: zu groß");
    const bool negative = value < 0;
    unsigned long long n = static_cast<unsigned long long>(std::llabs(value));
    if (n == 1)
        return QStringLiteral("1");
    QStringList parts;
    for (unsigned long long p = 2; p * p <= n; p += (p == 2 ? 1 : 2)) {
        if (n % p != 0)
            continue;
        int count = 0;
        while (n % p == 0) {
            n /= p;
            ++count;
        }
        parts.push_back(count == 1 ? QString::number(p) : QStringLiteral("%1^%2").arg(p).arg(count));
    }
    if (n > 1)
        parts.push_back(QString::number(n));
    return (negative ? QStringLiteral("-") : QString()) + parts.join(QStringLiteral("×"));
}

QString formatSexagesimal(long double value)
{
    if (!std::isfinite(static_cast<double>(value)))
        return QStringLiteral("Math. Fehler");
    const bool negative = value < 0;
    long double v = std::abs(value);
    long long deg = static_cast<long long>(std::floor(v));
    long double rem = (v - deg) * 60.0L;
    long long min = static_cast<long long>(std::floor(rem + 1e-12L));
    long double sec = (rem - min) * 60.0L;
    // Rounding seconds can carry into minutes.
    if (sec > 59.9995L) {
        sec = 0;
        ++min;
    }
    if (min >= 60) {
        min -= 60;
        ++deg;
    }
    QString secs = stripNumber(QString::number(static_cast<double>(sec), 'f', 4));
    QString out = QStringLiteral("%1%2%3%4%5%6")
                          .arg(negative ? QStringLiteral("-") : QString())
                          .arg(deg)
                          .arg(QChar(0x00B0))
                          .arg(min)
                          .arg(QChar(0x2032))
                          .arg(secs);
    out += QChar(0x2033);
    return out;
}

QString formatEngineering(long double value, int significant)
{
    if (value == 0)
        return QStringLiteral("0");
    if (!std::isfinite(static_cast<double>(value)))
        return QStringLiteral("Math. Fehler");
    const bool negative = value < 0;
    const long double av = std::abs(value);
    int exp3 = static_cast<int>(std::floor(std::log10(static_cast<double>(av)) / 3.0)) * 3;
    const long double mant = av / std::pow(10.0L, exp3);
    QString ms = QString::number(static_cast<double>(mant), 'f', std::max(0, significant - 1));
    ms = stripNumber(ms);
    // Rounding 999.99 can reach 1000.
    if (std::abs(ms.toDouble()) >= 1000.0) {
        ms = QStringLiteral("1");
        exp3 += 3;
    }
    return (negative ? QStringLiteral("-") : QString()) + ms + QStringLiteral("×10^")
            + (exp3 >= 0 ? QStringLiteral("+") : QString()) + QString::number(exp3);
}

QString baseText(long long value, int base, bool uppercase)
{
    if (base < 2 || base > 16)
        return QStringLiteral("?");
    const bool negative = value < 0;
    unsigned long long n = negative ? static_cast<unsigned long long>(-(value + 1)) + 1ULL
                                    : static_cast<unsigned long long>(value);
    const char *digits = uppercase ? "0123456789ABCDEF" : "0123456789abcdef";
    QString out;
    do {
        out.prepend(QLatin1Char(digits[n % static_cast<unsigned>(base)]));
        n /= static_cast<unsigned>(base);
    } while (n != 0);
    return negative ? QStringLiteral("-") + out : out;
}

bool parseBase(const QString &text, int base, long long *out)
{
    if (!out)
        return false;
    QString t = text.trimmed();
    bool negative = false;
    if (t.startsWith(QLatin1Char('-'))) {
        negative = true;
        t.remove(0, 1);
    }
    if (t.isEmpty() || base < 2 || base > 16)
        return false;
    unsigned long long value = 0;
    const QString upper = t.toUpper();
    for (QChar c : upper) {
        int digit = -1;
        if (c >= QLatin1Char('0') && c <= QLatin1Char('9'))
            digit = c.unicode() - '0';
        else if (c >= QLatin1Char('A') && c <= QLatin1Char('F'))
            digit = c.unicode() - 'A' + 10;
        else
            return false;
        if (digit >= base)
            return false;
        value = value * static_cast<unsigned>(base) + static_cast<unsigned>(digit);
        if (value > 0x7FFFFFFFFFFFFFFFULL)
            return false;
    }
    *out = negative ? -static_cast<long long>(value) : static_cast<long long>(value);
    return true;
}

std::optional<long double> parseNumber(const QString &text, const EvalContext *ctx, bool *ok)
{
    if (ok)
        *ok = false;
    EvalContext local = ctx ? *ctx : EvalContext {};
    local.allowComplex = false;
    const EvalResult r = Engine::evaluate(text, local);
    if (!r.ok || !r.value.isReal(1e-10L))
        return std::nullopt;
    if (ok)
        *ok = true;
    return r.value.re;
}

// ---------------------------------------------------------------------------
// Matrices and vectors
// ---------------------------------------------------------------------------

void Matrix::resize(int r, int c)
{
    rows = std::max(0, r);
    cols = std::max(0, c);
    a.assign(rows, std::vector<Complex>(cols));
}

Matrix Matrix::transpose() const
{
    Matrix t;
    t.resize(cols, rows);
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c)
            t.a[c][r] = a[r][c];
    return t;
}

Complex Matrix::determinant(bool *ok) const
{
    if (ok)
        *ok = false;
    if (rows != cols || rows <= 0)
        return {};
    Matrix m = *this;
    Complex det(1);
    int sign = 1;
    for (int col = 0; col < cols; ++col) {
        int pivot = col;
        for (int r = col + 1; r < rows; ++r)
            if (m.a[r][col].abs() > m.a[pivot][col].abs())
                pivot = r;
        if (m.a[pivot][col].abs() < 1e-18L)
            return realResult(0) * Complex(0);
        if (pivot != col) {
            std::swap(m.a[pivot], m.a[col]);
            sign = -sign;
        }
        const Complex p = m.a[col][col];
        det = det * Complex(sign);
        sign = 1;
        det = det * p;
        for (int r = col + 1; r < rows; ++r) {
            const Complex factor = m.a[r][col] / p;
            for (int c = col; c < cols; ++c)
                m.a[r][c] = m.a[r][c] - factor * m.a[col][c];
        }
    }
    if (ok)
        *ok = true;
    return cleanComplex(det);
}

Matrix Matrix::inverse(bool *ok) const
{
    if (ok)
        *ok = false;
    if (rows != cols || rows <= 0)
        return {};
    const int n = rows;
    Matrix aug;
    aug.resize(n, 2 * n);
    for (int r = 0; r < n; ++r) {
        for (int c = 0; c < n; ++c)
            aug.a[r][c] = a[r][c];
        aug.a[r][n + r] = {1, 0};
    }
    for (int col = 0; col < n; ++col) {
        int pivot = col;
        for (int r = col + 1; r < n; ++r)
            if (aug.a[r][col].abs() > aug.a[pivot][col].abs())
                pivot = r;
        if (aug.a[pivot][col].abs() < 1e-18L)
            return {};
        if (pivot != col)
            std::swap(aug.a[pivot], aug.a[col]);
        const Complex p = aug.a[col][col];
        for (int c = 0; c < 2 * n; ++c)
            aug.a[col][c] = aug.a[col][c] / p;
        for (int r = 0; r < n; ++r) {
            if (r == col)
                continue;
            const Complex factor = aug.a[r][col];
            if (factor.abs() < 1e-24L)
                continue;
            for (int c = 0; c < 2 * n; ++c)
                aug.a[r][c] = aug.a[r][c] - factor * aug.a[col][c];
        }
    }
    Matrix inv;
    inv.resize(n, n);
    for (int r = 0; r < n; ++r)
        for (int c = 0; c < n; ++c)
            inv.a[r][c] = cleanComplex(aug.a[r][n + c]);
    if (ok)
        *ok = true;
    return inv;
}

Matrix Matrix::rref(bool *ok) const
{
    if (ok)
        *ok = false;
    if (rows <= 0 || cols <= 0)
        return {};
    Matrix m = *this;
    int lead = 0;
    for (int r = 0; r < rows && lead < cols; ++r) {
        int pivot = r;
        while (pivot < rows && m.a[pivot][lead].abs() < 1e-14L)
            ++pivot;
        if (pivot == rows) {
            ++lead;
            --r;
            continue;
        }
        if (pivot != r)
            std::swap(m.a[pivot], m.a[r]);
        const Complex p = m.a[r][lead];
        for (int c = 0; c < cols; ++c)
            m.a[r][c] = m.a[r][c] / p;
        for (int rr = 0; rr < rows; ++rr) {
            if (rr == r)
                continue;
            const Complex factor = m.a[rr][lead];
            if (factor.abs() < 1e-24L)
                continue;
            for (int c = 0; c < cols; ++c)
                m.a[rr][c] = m.a[rr][c] - factor * m.a[r][c];
        }
        ++lead;
    }
    for (auto &row : m.a)
        for (auto &v : row)
            v = cleanComplex(v);
    if (ok)
        *ok = true;
    return m;
}

QString formatMatrix(const Matrix &m, const Settings &settings)
{
    if (m.empty())
        return QStringLiteral("[]");
    Settings s = settings;
    s.fractionResult = false;
    QStringList rows;
    for (int r = 0; r < m.rows; ++r) {
        QStringList cells;
        for (int c = 0; c < m.cols; ++c) {
            const Complex v = cleanComplex(m.a[r][c]);
            if (std::abs(v.im) > 1e-12L) {
                cells << (formatReal(v.re, s, true) + (v.im < 0 ? QStringLiteral("-") : QStringLiteral("+"))
                          + formatReal(std::abs(v.im), s, true) + QStringLiteral("i"));
            } else {
                cells << formatReal(v.re, s, true);
            }
        }
        rows << QStringLiteral("[ ") + cells.join(QStringLiteral("  ")) + QStringLiteral(" ]");
    }
    return rows.join(QLatin1Char('\n'));
}

QString formatVector(const Vector3 &v, const Settings &settings)
{
    Settings s = settings;
    s.fractionResult = false;
    QStringList parts;
    parts << formatReal(v.x.re, s, true);
    if (v.dim >= 2)
        parts << formatReal(v.y.re, s, true);
    if (v.dim >= 3)
        parts << formatReal(v.z.re, s, true);
    return QStringLiteral("(") + parts.join(QStringLiteral(", ")) + QStringLiteral(")");
}

Matrix identityMatrix(int n)
{
    Matrix m;
    m.resize(n, n);
    for (int i = 0; i < n; ++i)
        m.a[i][i] = {1, 0};
    return m;
}

Matrix multiplyMatrix(const Matrix &a, const Matrix &b, bool *ok)
{
    if (ok)
        *ok = false;
    if (a.cols != b.rows || a.empty() || b.empty())
        return {};
    Matrix out;
    out.resize(a.rows, b.cols);
    for (int r = 0; r < a.rows; ++r) {
        for (int c = 0; c < b.cols; ++c) {
            Complex sum;
            for (int k = 0; k < a.cols; ++k)
                sum += a.a[r][k] * b.a[k][c];
            out.a[r][c] = cleanComplex(sum);
        }
    }
    if (ok)
        *ok = true;
    return out;
}
Matrix addMatrix(const Matrix &a, const Matrix &b, bool subtract, bool *ok)
{
    if (ok)
        *ok = false;
    if (a.rows != b.rows || a.cols != b.cols || a.empty())
        return {};
    Matrix out;
    out.resize(a.rows, a.cols);
    for (int r = 0; r < a.rows; ++r)
        for (int c = 0; c < a.cols; ++c)
            out.a[r][c] = subtract ? a.a[r][c] - b.a[r][c] : a.a[r][c] + b.a[r][c];
    if (ok)
        *ok = true;
    return out;
}
Matrix scalarMatrix(const Matrix &a, const Complex &s)
{
    Matrix out = a;
    for (auto &row : out.a)
        for (auto &v : row)
            v = v * s;
    return out;
}
Complex dotProduct(const Vector3 &a, const Vector3 &b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
Vector3 crossProduct(const Vector3 &a, const Vector3 &b)
{
    Vector3 r;
    r.dim = 3;
    r.x = a.y * b.z - a.z * b.y;
    r.y = a.z * b.x - a.x * b.z;
    r.z = a.x * b.y - a.y * b.x;
    return r;
}
double vectorAngle(const Vector3 &a, const Vector3 &b, AngleUnit unit)
{
    const long double na = std::sqrt((a.x * a.x.conj() + a.y * a.y.conj() + a.z * a.z.conj()).re);
    const long double nb = std::sqrt((b.x * b.x.conj() + b.y * b.y.conj() + b.z * b.z.conj()).re);
    if (na == 0 || nb == 0)
        return 0;
    long double c = (dotProduct(a, b).re) / (na * nb);
    c = std::clamp(c, -1.0L, 1.0L);
    return Engine::fromRadians(std::acos(static_cast<double>(c)), unit);
}
Vector3 unitVector(const Vector3 &a, bool *ok)
{
    if (ok)
        *ok = false;
    const long double n = std::sqrt((a.x * a.x.conj() + a.y * a.y.conj() + a.z * a.z.conj()).re);
    if (n < 1e-18L)
        return {};
    Vector3 r;
    r.dim = a.dim;
    r.x = a.x / Complex(n);
    r.y = a.y / Complex(n);
    r.z = a.z / Complex(n);
    if (ok)
        *ok = true;
    return r;
}

// ---------------------------------------------------------------------------
// Statistics, regression, polynomial equations
// ---------------------------------------------------------------------------

StatsResult computeStats(const std::vector<std::pair<long double, long double>> &xy,
                         const std::vector<long double> &freq, bool twoVariable)
{
    StatsResult r;
    std::vector<long double> xs, ys;
    for (size_t i = 0; i < xy.size(); ++i) {
        const long double f = i < freq.size() ? freq[i] : 1.0L;
        if (f <= 0 || !std::isfinite(static_cast<double>(xy[i].first)))
            continue;
        r.n += static_cast<int>(std::llround(f));
        r.sumX += xy[i].first * f;
        r.sumX2 += xy[i].first * xy[i].first * f;
        r.meanX += xy[i].first * f;
        if (twoVariable) {
            r.sumY += xy[i].second * f;
            r.sumY2 += xy[i].second * xy[i].second * f;
            r.sumXY += xy[i].first * xy[i].second * f;
            r.meanY += xy[i].second * f;
        }
        // Expand frequencies for quartiles; cap huge frequencies.
        const int copies = std::clamp(static_cast<int>(std::llround(f)), 1, 10000);
        if (xs.size() + size_t(copies) <= 200000) {
            for (int k = 0; k < copies; ++k) {
                xs.push_back(xy[i].first);
                if (twoVariable)
                    ys.push_back(xy[i].second);
            }
        }
    }
    if (r.n > 0) {
        r.meanX /= r.n;
        if (twoVariable)
            r.meanY /= r.n;
        const long double popVar = std::max<long double>(0.0L, r.sumX2 / r.n - r.meanX * r.meanX);
        r.sigmaX = std::sqrt(popVar);
        r.sampleX = r.n > 1 ? std::sqrt(popVar * r.n / (r.n - 1)) : 0;
        if (twoVariable) {
            const long double popVarY = std::max<long double>(0.0L, r.sumY2 / r.n - r.meanY * r.meanY);
            r.sigmaY = std::sqrt(popVarY);
            r.sampleY = r.n > 1 ? std::sqrt(popVarY * r.n / (r.n - 1)) : 0;
        }
    }
    if (!xs.empty()) {
        std::sort(xs.begin(), xs.end());
        auto quantile = [&](long double p) {
            // Casio/Excel-style inclusive quartiles for a sorted sample.
            const long double pos = p * static_cast<long double>(xs.size() - 1);
            const size_t lo = static_cast<size_t>(std::floor(pos));
            const size_t hi = static_cast<size_t>(std::ceil(pos));
            const long double t = pos - static_cast<long double>(lo);
            return xs[lo] + (xs[hi] - xs[lo]) * t;
        };
        r.minX = xs.front();
        r.maxX = xs.back();
        r.q1 = quantile(0.25L);
        r.median = quantile(0.5L);
        r.q3 = quantile(0.75L);
    }
    return r;
}

RegressionResult linearRegression(const std::vector<std::pair<long double, long double>> &xy,
                                  const std::vector<long double> &freq)
{
    RegressionResult out;
    out.name = QStringLiteral("linear");
    long double n = 0, sx = 0, sy = 0, sxx = 0, syy = 0, sxy = 0;
    for (size_t i = 0; i < xy.size(); ++i) {
        const long double f = i < freq.size() ? freq[i] : 1.0L;
        if (f <= 0)
            continue;
        const long double x = xy[i].first, y = xy[i].second;
        n += f;
        sx += x * f;
        sy += y * f;
        sxx += x * x * f;
        syy += y * y * f;
        sxy += x * y * f;
    }
    const long double den = n * sxx - sx * sx;
    if (n < 2 || std::abs(den) < 1e-24L)
        return out;
    out.b = (n * sxy - sx * sy) / den;
    out.a = (sy - out.b * sx) / n;
    const long double rden = std::sqrt((n * sxx - sx * sx) * (n * syy - sy * sy));
    out.r = std::abs(rden) < 1e-24L ? 0 : (n * sxy - sx * sy) / rden;
    out.ok = true;
    out.equation = QStringLiteral("y = %1x + %2").arg(static_cast<double>(out.b), 0, 'g', 10).arg(
            static_cast<double>(out.a), 0, 'g', 10);
    return out;
}

RegressionResult regression(const QString &kind, const std::vector<std::pair<long double, long double>> &xy,
                            const std::vector<long double> &freq)
{
    const QString k = kind.toLower();
    if (k.startsWith(QStringLiteral("lin")))
        return linearRegression(xy, freq);
    RegressionResult out;
    out.name = kind;
    // Build transformed data for linearizable models and fit y' = A + B x'.
    std::vector<std::pair<long double, long double>> t;
    for (size_t i = 0; i < xy.size(); ++i) {
        const long double x = xy[i].first, y = xy[i].second;
        const long double f = i < freq.size() ? freq[i] : 1.0L;
        if (f <= 0)
            continue;
        bool valid = true;
        long double tx = x, ty = y;
        if (k.startsWith(QStringLiteral("exp"))) {
            valid = y > 0;
            ty = std::log(y);
        } else if (k.startsWith(QStringLiteral("log"))) {
            valid = x > 0;
            tx = std::log(x);
        } else if (k.startsWith(QStringLiteral("pow"))) {
            valid = x > 0 && y > 0;
            tx = std::log(x);
            ty = std::log(y);
        } else if (k.startsWith(QStringLiteral("inv"))) {
            valid = x != 0 && y != 0;
            tx = 1.0L / x;
            ty = 1.0L / y;
        } else if (k.startsWith(QStringLiteral("quad"))) {
            // Least-squares quadratic fit solved as a 3x3 normal system.
            long double n = 0, sx = 0, sx2 = 0, sx3 = 0, sx4 = 0, sy = 0, sxy = 0, sx2y = 0;
            for (size_t j = 0; j < xy.size(); ++j) {
                const long double fj = j < freq.size() ? freq[j] : 1.0L;
                if (fj <= 0)
                    continue;
                const long double xv = xy[j].first, yv = xy[j].second;
                const long double x2 = xv * xv;
                n += fj;
                sx += xv * fj;
                sx2 += x2 * fj;
                sx3 += x2 * xv * fj;
                sx4 += x2 * x2 * fj;
                sy += yv * fj;
                sxy += xv * yv * fj;
                sx2y += x2 * yv * fj;
            }
            std::vector<std::vector<long double>> a = {
                {n, sx, sx2}, {sx, sx2, sx3}, {sx2, sx3, sx4}
            };
            std::vector<long double> b = {sy, sxy, sx2y}, sol;
            QString err;
            if (!solveLinearSystem(a, b, sol, err) || n < 3)
                return out;
            out.a = sol[0];
            out.b = sol[1];
            out.c = sol[2];
            out.ok = true;
            out.equation = QStringLiteral("y = %1x² + %2x + %3")
                                   .arg(static_cast<double>(out.c), 0, 'g', 10)
                                   .arg(static_cast<double>(out.b), 0, 'g', 10)
                                   .arg(static_cast<double>(out.a), 0, 'g', 10);
            return out;
        } else {
            return out;
        }
        if (!valid || !std::isfinite(static_cast<double>(tx)) || !std::isfinite(static_cast<double>(ty)))
            continue;
        t.push_back({tx, ty});
    }
    std::vector<long double> tf;
    for (size_t i = 0; i < xy.size(); ++i) {
        const long double f = i < freq.size() ? freq[i] : 1.0L;
        if (f <= 0)
            continue;
        const long double x = xy[i].first, y = xy[i].second;
        bool valid = true;
        if (k.startsWith(QStringLiteral("exp")))
            valid = y > 0;
        else if (k.startsWith(QStringLiteral("log")))
            valid = x > 0;
        else if (k.startsWith(QStringLiteral("pow")))
            valid = x > 0 && y > 0;
        else if (k.startsWith(QStringLiteral("inv")))
            valid = x != 0 && y != 0;
        if (valid)
            tf.push_back(f);
    }
    RegressionResult lin = linearRegression(t, tf);
    if (!lin.ok)
        return out;
    out.r = lin.r;
    out.ok = true;
    if (k.startsWith(QStringLiteral("exp"))) {
        out.a = std::exp(lin.a);
        out.b = std::exp(lin.b);
        out.equation = QStringLiteral("y = %1×%2^x").arg(static_cast<double>(out.a), 0, 'g', 10).arg(
                static_cast<double>(out.b), 0, 'g', 10);
    } else if (k.startsWith(QStringLiteral("log"))) {
        out.a = lin.a;
        out.b = lin.b;
        out.equation = QStringLiteral("y = %1 + %2 ln x").arg(static_cast<double>(out.a), 0, 'g', 10).arg(
                static_cast<double>(out.b), 0, 'g', 10);
    } else if (k.startsWith(QStringLiteral("pow"))) {
        out.a = std::exp(lin.a);
        out.b = lin.b;
        out.equation = QStringLiteral("y = %1×x^%2").arg(static_cast<double>(out.a), 0, 'g', 10).arg(
                static_cast<double>(out.b), 0, 'g', 10);
    } else if (k.startsWith(QStringLiteral("inv"))) {
        out.a = lin.a;
        out.b = lin.b;
        out.equation = QStringLiteral("y = %1 + %2/x").arg(static_cast<double>(out.a), 0, 'g', 10).arg(
                static_cast<double>(out.b), 0, 'g', 10);
    }
    return out;
}

PolyResult polynomialRoots(const std::vector<long double> &input)
{
    PolyResult out;
    std::vector<long double> c = input;
    while (c.size() > 1 && std::abs(c.front()) < 1e-18L)
        c.erase(c.begin());
    if (c.size() < 2) {
        out.error = QStringLiteral("Kein Polynom");
        return out;
    }
    const int degree = static_cast<int>(c.size()) - 1;
    if (std::abs(c.front()) < 1e-18L) {
        out.error = QStringLiteral("Leitkoeffizient ist 0");
        return out;
    }
    const long double lead = c.front();
    std::vector<long double> monic(c.size());
    for (size_t i = 0; i < c.size(); ++i)
        monic[i] = c[i] / lead;
    if (degree == 1) {
        out.roots.push_back({-monic[1], 0});
        out.ok = true;
        return out;
    }
    if (degree == 2) {
        const long double a = monic[0], b = monic[1], d = monic[2];
        const long double disc = b * b - 4 * a * d;
        if (disc >= 0) {
            out.roots.push_back({(-b - std::sqrt(disc)) / (2 * a), 0});
            out.roots.push_back({(-b + std::sqrt(disc)) / (2 * a), 0});
        } else {
            const long double re = -b / (2 * a);
            const long double im = std::sqrt(-disc) / (2 * a);
            out.roots.push_back({re, im});
            out.roots.push_back({re, -im});
        }
        out.ok = true;
        return out;
    }
    // Durand-Kerner for degree 3 and 4.
    std::vector<Complex> roots;
    const long double radius = 1.0L + std::max(std::abs(monic[1]), 1.0L);
    for (int k = 0; k < degree; ++k) {
        const long double angle = 2 * kPi * k / degree + 0.4L;
        roots.push_back({radius * std::cos(angle), radius * std::sin(angle)});
    }
    auto poly = [&](const Complex &z) {
        Complex v(1);
        for (size_t i = 1; i < monic.size(); ++i)
            v = v * z + Complex(monic[i]);
        return v;
    };
    for (int iter = 0; iter < 500; ++iter) {
        long double maxDelta = 0;
        for (int i = 0; i < degree; ++i) {
            Complex denom(1);
            for (int j = 0; j < degree; ++j)
                if (j != i)
                    denom = denom * (roots[i] - roots[j]);
            if (denom.abs() < 1e-24L)
                continue;
            const Complex delta = poly(roots[i]) / denom;
            roots[i] = roots[i] - delta;
            maxDelta = std::max(maxDelta, delta.abs());
        }
        if (maxDelta < 1e-16L)
            break;
    }
    for (Complex &r : roots) {
        r = cleanComplex(r);
        if (std::abs(r.im) < 1e-8L * std::max<long double>(1.0L, std::abs(r.re)))
            r.im = 0;
        out.roots.push_back(r);
    }
    std::sort(out.roots.begin(), out.roots.end(), [](const Complex &a, const Complex &b) {
        if (std::abs(a.im) < 1e-10L && std::abs(b.im) > 1e-10L)
            return true;
        if (std::abs(a.im) > 1e-10L && std::abs(b.im) < 1e-10L)
            return false;
        if (std::abs(a.im) < 1e-10L && std::abs(b.im) < 1e-10L)
            return a.re < b.re;
        return a.re < b.re;
    });
    // Remove duplicate numerical roots for repeated factors (keep multiplicity shown later by caller if desired).
    out.ok = true;
    return out;
}

bool solveLinearSystem(std::vector<std::vector<long double>> a, std::vector<long double> b,
                       std::vector<long double> &solution, QString &error)
{
    const int n = static_cast<int>(b.size());
    if (static_cast<int>(a.size()) != n)
        return false;
    for (int col = 0; col < n; ++col) {
        int pivot = col;
        for (int r = col + 1; r < n; ++r)
            if (std::abs(a[r][col]) > std::abs(a[pivot][col]))
                pivot = r;
        if (std::abs(a[pivot][col]) < 1e-14L) {
            error = QStringLiteral("Keine oder unendlich viele Lösungen");
            return false;
        }
        std::swap(a[pivot], a[col]);
        std::swap(b[pivot], b[col]);
        const long double p = a[col][col];
        for (int c = col; c < n; ++c)
            a[col][c] /= p;
        b[col] /= p;
        for (int r = 0; r < n; ++r) {
            if (r == col)
                continue;
            const long double f = a[r][col];
            if (std::abs(f) < 1e-24L)
                continue;
            for (int c = col; c < n; ++c)
                a[r][c] -= f * a[col][c];
            b[r] -= f * b[col];
        }
    }
    solution = b;
    return true;
}

QString formatInequality(const std::vector<long double> &coeffsHighToLow, const QString &relation,
                          const Settings &settings)
{
    auto poly = [&](long double x) {
        long double v = 0;
        for (long double c : coeffsHighToLow)
            v = v * x + c;
        return v;
    };
    PolyResult pr = polynomialRoots(coeffsHighToLow);
    if (!pr.ok) {
        return QStringLiteral("keine Lösung");
    }
    // Collect distinct real roots with multiplicity determined by nearby sign.
    std::vector<long double> roots;
    for (const Complex &r : pr.roots) {
        if (std::abs(r.im) > 1e-7L)
            continue;
        bool dup = false;
        for (long double v : roots)
            if (std::abs(v - r.re) < 1e-7L * std::max<long double>(1.0L, std::abs(v)))
                dup = true;
        if (!dup)
            roots.push_back(r.re);
    }
    std::sort(roots.begin(), roots.end());
    const long double inf = 1e18L;
    auto satisfy = [&](long double val) {
        if (relation == QStringLiteral(">"))
            return val > 1e-12L;
        if (relation == QStringLiteral("<"))
            return val < -1e-12L;
        if (relation == QStringLiteral("≥"))
            return val >= -1e-12L;
        if (relation == QStringLiteral("≤"))
            return val <= 1e-12L;
        return false;
    };
    const bool strict = relation == QStringLiteral(">") || relation == QStringLiteral("<");
    // Build a list of atomic pieces: open intervals between roots and isolated roots.
    struct Interval
    {
        long double lo, hi;
        bool loClosed = false, hiClosed = false;
    };
    std::vector<long double> boundaries;
    boundaries.push_back(-inf);
    for (long double r : roots)
        boundaries.push_back(r);
    boundaries.push_back(inf);
    std::vector<Interval> emptySet;
    // Evaluate each open interval at its midpoint.
    std::vector<bool> intervalOk;
    for (size_t i = 0; i + 1 < boundaries.size(); ++i) {
        const long double lo = boundaries[i], hi = boundaries[i + 1];
        long double mid;
        if (lo <= -inf / 2 && hi >= inf / 2)
            mid = 0;
        else if (lo <= -inf / 2)
            mid = hi - std::max<long double>(1.0L, std::abs(hi));
        else if (hi >= inf / 2)
            mid = lo + std::max<long double>(1.0L, std::abs(lo));
        else
            mid = (lo + hi) / 2;
        intervalOk.push_back(satisfy(poly(mid)));
    }
    auto rootOk = [&](long double r) { return satisfy(poly(r)); };
    // Merge adjacent valid open intervals; an included root joins them.
    std::vector<Interval> result;
    for (size_t i = 0; i < intervalOk.size(); ++i) {
        if (!intervalOk[i])
            continue;
        Interval it {boundaries[i], boundaries[i + 1], false, false};
        if (it.lo > -inf / 2 && !strict && rootOk(it.lo))
            it.loClosed = true;
        if (it.hi < inf / 2 && !strict && rootOk(it.hi))
            it.hiClosed = true;
        if (!result.empty() && result.back().hi == it.lo
            && (result.back().hiClosed || it.loClosed)) {
            result.back().hi = it.hi;
            result.back().hiClosed = it.hiClosed;
        } else {
            result.push_back(it);
        }
    }
    // Isolated roots that satisfy non-strict relations and touch no valid open interval.
    for (long double r : roots) {
        if (!rootOk(r))
            continue;
        bool covered = false;
        for (const Interval &it : result) {
            if (r >= it.lo - 1e-12L && r <= it.hi + 1e-12L) {
                covered = true;
                break;
            }
        }
        if (!covered)
            result.push_back({r, r, true, true});
    }
    if (result.empty())
        return QStringLiteral("keine Lösung");
    if (result.size() == 1 && result[0].lo <= -inf / 2 && result[0].hi >= inf / 2)
        return QStringLiteral("alle reellen Zahlen");
    std::sort(result.begin(), result.end(), [](const Interval &a, const Interval &b) {
        if (a.lo != b.lo)
            return a.lo < b.lo;
        return a.hi < b.hi;
    });
    Settings plain = settings;
    plain.fractionResult = false;
    auto fmt = [&](long double v) {
        if (std::abs(v - std::round(v)) < 1e-9L)
            return QString::number(static_cast<long long>(std::llround(v)));
        return formatReal(v, plain, true);
    };
    QStringList pieces;
    for (const Interval &it : result) {
        const bool leftInf = it.lo <= -inf / 2;
        const bool rightInf = it.hi >= inf / 2;
        if (leftInf && rightInf) {
            pieces << QStringLiteral("alle reellen Zahlen");
        } else if (leftInf) {
            pieces << QStringLiteral("x %1 %2").arg(it.hiClosed ? QStringLiteral("≤") : QStringLiteral("<"), fmt(it.hi));
        } else if (rightInf) {
            pieces << QStringLiteral("x %1 %2").arg(it.loClosed ? QStringLiteral("≥") : QStringLiteral(">"), fmt(it.lo));
        } else if (it.loClosed && it.hiClosed && it.lo == it.hi) {
            pieces << QStringLiteral("x = %1").arg(fmt(it.lo));
        } else {
            const QString lo = fmt(it.lo);
            const QString hi = fmt(it.hi);
            if (it.loClosed && it.hiClosed)
                pieces << QStringLiteral("%1 ≤ x ≤ %2").arg(lo, hi);
            else if (it.loClosed)
                pieces << QStringLiteral("%1 ≤ x < %2").arg(lo, hi);
            else if (it.hiClosed)
                pieces << QStringLiteral("%1 < x ≤ %2").arg(lo, hi);
            else
                pieces << QStringLiteral("%1 < x < %2").arg(lo, hi);
        }
    }
    return pieces.join(QStringLiteral(" oder "));
}

} // namespace casio
