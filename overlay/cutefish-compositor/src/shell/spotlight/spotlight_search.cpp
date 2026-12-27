// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/spotlight/spotlight_search.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string_view>
#include <utility>

#include "base/desktop_entry.h"
#include "shell/common/applications.h"
#include "shell/common/task_manager.h"
#include "shell/common/task_windows.h"
#include "shell/shell.h"

namespace cutefish::shell {

namespace {

bool isSpace(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

std::vector<std::string> splitLines(const std::string &text)
{
    std::vector<std::string> lines;
    std::string line;
    for (char c : text) {
        if (c == '\n') {
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            lines.push_back(std::move(line));
            line.clear();
        } else {
            line += c;
        }
    }
    if (!line.empty()) {
        if (line.back() == '\r')
            line.pop_back();
        lines.push_back(std::move(line));
    }
    return lines;
}

bool isDigits(const std::string &text)
{
    if (text.empty())
        return false;
    return std::all_of(text.begin(), text.end(), [](char c) { return c >= '0' && c <= '9'; });
}

std::string appIcon(const base::DesktopEntry &entry)
{
    return entry.icon.empty() ? std::string("application-x-executable") : entry.icon;
}

SpotlightResult appResult(const DesktopEntryPtr &entry)
{
    SpotlightResult result;
    result.kind = SpotlightResult::Kind::Application;
    result.title = entry->name;
    result.subtitle = entry->genericName.empty() ? "Application" : entry->genericName;
    result.icon = appIcon(*entry);
    result.payload = entry->id;
    return result;
}

// --- Calculator: a small recursive descent parser; no shell evaluation. ---

class CalculatorParser
{
public:
    explicit CalculatorParser(const std::string &expression)
        : m_text(expression)
    {
    }

    std::optional<double> parse()
    {
        const double value = sum();
        skipSpace();
        if (m_failed || m_pos != m_text.size() || !std::isfinite(value))
            return std::nullopt;
        return value;
    }

private:
    void skipSpace()
    {
        while (m_pos < m_text.size() && isSpace(m_text[m_pos]))
            ++m_pos;
    }

    double atom()
    {
        skipSpace();
        if (m_pos >= m_text.size()) {
            m_failed = true;
            return 0;
        }
        if (m_text[m_pos] == '+') {
            ++m_pos;
            return atom();
        }
        if (m_text[m_pos] == '-') {
            ++m_pos;
            return -atom();
        }
        if (m_text[m_pos] == '(') {
            ++m_pos;
            const double value = sum();
            skipSpace();
            if (m_pos >= m_text.size() || m_text[m_pos] != ')') {
                m_failed = true;
                return 0;
            }
            ++m_pos;
            return value;
        }
        const char *begin = m_text.c_str() + m_pos;
        char *end = nullptr;
        const double value = std::strtod(begin, &end);
        if (end == begin) {
            m_failed = true;
            return 0;
        }
        m_pos = std::size_t(end - m_text.c_str());
        return value;
    }

    double term()
    {
        double value = atom();
        for (;;) {
            skipSpace();
            if (m_pos >= m_text.size())
                break;
            const char op = m_text[m_pos];
            if (op != '*' && op != '/' && op != '%')
                break;
            ++m_pos;
            const double right = atom();
            if ((op == '/' || op == '%') && right == 0) {
                m_failed = true;
                return 0;
            }
            if (op == '*')
                value *= right;
            else if (op == '/')
                value /= right;
            else
                value = std::fmod(value, right);
        }
        return value;
    }

    double sum()
    {
        double value = term();
        for (;;) {
            skipSpace();
            if (m_pos >= m_text.size())
                break;
            const char op = m_text[m_pos];
            if (op != '+' && op != '-')
                break;
            ++m_pos;
            const double right = term();
            value = op == '+' ? value + right : value - right;
        }
        return value;
    }

    const std::string &m_text;
    std::size_t m_pos = 0;
    bool m_failed = false;
};

struct Unit
{
    const char *name;
    int family; // 0 length, 1 mass, 2 volume, 3 time, 4 temperature
    double factor;
};

constexpr Unit kUnits[] = {
        {"mm", 0, .001}, {"cm", 0, .01}, {"m", 0, 1}, {"km", 0, 1000},
        {"in", 0, .0254}, {"ft", 0, .3048}, {"mi", 0, 1609.344},
        {"g", 1, .001}, {"kg", 1, 1}, {"lb", 1, .45359237}, {"oz", 1, .0283495},
        {"ml", 2, .001}, {"l", 2, 1}, {"gal", 2, 3.78541},
        {"ms", 3, .001}, {"s", 3, 1}, {"min", 3, 60}, {"h", 3, 3600},
        {"c", 4, 1}, {"°c", 4, 1}, {"f", 4, 1}, {"°f", 4, 1},
};

const Unit *findUnit(const std::string &name)
{
    for (const Unit &unit : kUnits) {
        if (name == unit.name)
            return &unit;
    }
    return nullptr;
}

bool isUnitByte(unsigned char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 0x80;
}

// Reads one word made of letters/degree from `text` at `pos`, skipping spaces first.
std::string readUnit(const std::string &text, std::size_t *pos)
{
    std::size_t i = *pos;
    while (i < text.size() && isSpace(text[i]))
        ++i;
    const std::size_t start = i;
    while (i < text.size() && isUnitByte(static_cast<unsigned char>(text[i])))
        ++i;
    *pos = i;
    return text.substr(start, i - start);
}

bool matchFilePrefix(const std::string &query, std::string *term)
{
    std::string raw = query;
    while (!raw.empty() && isSpace(raw.front()))
        raw.erase(raw.begin());
    const std::string lower = spotlightLower(raw);
    if (lower.size() < 5)
        return false;
    if (lower.rfind("file ", 0) != 0 && lower.rfind("find ", 0) != 0)
        return false;
    if (term)
        *term = spotlightTrim(std::string_view(raw).substr(5));
    return true;
}

} // namespace

std::string spotlightTrim(std::string_view text)
{
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && isSpace(text[begin]))
        ++begin;
    while (end > begin && isSpace(text[end - 1]))
        --end;
    return std::string(text.substr(begin, end - begin));
}

std::string spotlightLower(std::string_view text)
{
    std::string result = std::string(text);
    for (char &c : result) {
        if (c >= 'A' && c <= 'Z')
            c = char(c - 'A' + 'a');
    }
    return result;
}

bool spotlightStartsWith(const std::string &text, std::string_view prefix)
{
    return text.size() >= prefix.size() && std::string_view(text).substr(0, prefix.size()) == prefix;
}

std::string spotlightTruncate(std::string text, std::size_t width)
{
    text = spotlightTrim(text);
    if (text.size() <= width)
        return text;
    // Do not cut a UTF-8 sequence in half.
    std::size_t cut = width;
    while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80)
        --cut;
    text.resize(cut);
    text += "…";
    return text;
}

std::string spotlightUrlEncode(const std::string &text)
{
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : text) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-'
            || c == '_' || c == '.' || c == '~') {
            out += char(c);
        } else {
            out += '%';
            out += kHex[c >> 4];
            out += kHex[c & 0x0f];
        }
    }
    return out;
}

std::string spotlightFileUrl(const std::string &path)
{
    std::string out = "file://";
    if (path.empty() || path.front() != '/')
        out += '/';
    static constexpr char kHex[] = "0123456789ABCDEF";
    for (unsigned char c : path) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-'
            || c == '_' || c == '.' || c == '~' || c == '/') {
            out += char(c);
        } else {
            out += '%';
            out += kHex[c >> 4];
            out += kHex[c & 0x0f];
        }
    }
    return out;
}

std::optional<double> spotlightCalculate(const std::string &expression)
{
    std::string source = expression;
    auto replaceAll = [](std::string &text, const char *from, const char *to) {
        const std::string needle(from);
        for (std::size_t pos = text.find(needle); pos != std::string::npos;
             pos = text.find(needle, pos + 1))
            text.replace(pos, needle.size(), to);
    };
    replaceAll(source, "×", "*");
    replaceAll(source, "÷", "/");
    std::string text;
    text.reserve(source.size());
    bool hasDigit = false;
    for (char c : source) {
        if (c == 'x' || c == 'X')
            c = '*';
        if (!((c >= '0' && c <= '9') || c == '+' || c == '-' || c == '*' || c == '/' || c == '%'
              || c == '.' || c == '(' || c == ')' || isSpace(c)))
            return std::nullopt;
        if (c >= '0' && c <= '9')
            hasDigit = true;
        text += c;
    }
    if (!hasDigit)
        return std::nullopt;
    return CalculatorParser(text).parse();
}

std::string spotlightFormatNumber(double value, int precision)
{
    if (!std::isfinite(value))
        return {};
    if (std::abs(value) < 1e-12)
        value = 0;
    char buffer[96];
    std::snprintf(buffer, sizeof(buffer), "%.*g", precision, value);
    return buffer;
}

std::optional<SpotlightConversion> spotlightConvertUnits(const std::string &query)
{
    const std::string text = spotlightTrim(query);
    if (text.empty())
        return std::nullopt;
    std::size_t pos = 0;
    const char *begin = text.c_str();
    char *end = nullptr;
    const double value = std::strtod(begin, &end);
    if (end == begin)
        return std::nullopt;
    pos = std::size_t(end - begin);
    const std::string from = readUnit(text, &pos);
    if (from.empty())
        return std::nullopt;
    std::string connector = readUnit(text, &pos);
    connector = spotlightLower(connector);
    if (connector != "to" && connector != "in")
        return std::nullopt;
    const std::string to = readUnit(text, &pos);
    if (to.empty())
        return std::nullopt;
    while (pos < text.size() && isSpace(text[pos]))
        ++pos;
    if (pos != text.size())
        return std::nullopt;

    const std::string fromLower = spotlightLower(from);
    const std::string toLower = spotlightLower(to);
    const Unit *a = findUnit(fromLower);
    const Unit *b = findUnit(toLower);
    if (!a || !b || a->family != b->family)
        return std::nullopt;

    double result = value;
    if (a->family == 4) {
        const bool fromFahrenheit = fromLower == "f" || fromLower == "°f";
        const bool toFahrenheit = toLower == "f" || toLower == "°f";
        if (fromFahrenheit)
            result = (value - 32) * 5 / 9;
        if (toFahrenheit)
            result = result * 9 / 5 + 32;
    } else {
        result = value * a->factor / b->factor;
    }
    if (!std::isfinite(result))
        return std::nullopt;
    return SpotlightConversion {result, toLower};
}

bool spotlightFileQuery(const std::string &query, std::string *term)
{
    return matchFilePrefix(query, term);
}

std::vector<SpotlightResult> spotlightInfoResult(std::string title, std::string subtitle)
{
    SpotlightResult result;
    result.kind = SpotlightResult::Kind::Info;
    result.title = std::move(title);
    result.subtitle = std::move(subtitle);
    result.glyph = "info";
    return {std::move(result)};
}

std::vector<SpotlightResult> spotlightApplicationList(const Applications &applications)
{
    std::vector<SpotlightResult> results;
    for (const DesktopEntryPtr &entry : applications.applications()) {
        if (!entry || entry->hidden || entry->noDisplay)
            continue;
        results.push_back(appResult(entry));
    }
    return results;
}

std::vector<SpotlightResult> spotlightSearchApps(const Applications &applications,
                                                 const std::string &query, std::size_t limit)
{
    const std::string q = spotlightLower(spotlightTrim(query));
    if (q.empty())
        return spotlightApplicationList(applications);

    struct Hit
    {
        int score;
        std::size_t order;
        SpotlightResult result;
    };
    std::vector<Hit> hits;
    std::size_t order = 0;
    for (const DesktopEntryPtr &entry : applications.applications()) {
        if (!entry || entry->hidden || entry->noDisplay)
            continue;
        const auto &e = *entry;
        const std::string name = spotlightLower(e.name);
        int score = 0;
        if (name == q) {
            score = 100;
        } else if (spotlightStartsWith(name, q)) {
            score = 80;
        } else if (name.find(" " + q) != std::string::npos) {
            score = 60;
        } else if (name.find(q) != std::string::npos) {
            score = 40;
        } else if (spotlightLower(e.genericName).find(q) != std::string::npos) {
            score = 25;
        } else if (spotlightLower(e.comment).find(q) != std::string::npos) {
            score = 10;
        } else {
            for (const std::string &keyword : e.keywords) {
                if (spotlightLower(keyword).find(q) != std::string::npos) {
                    score = 15;
                    break;
                }
            }
        }
        if (score > 0)
            hits.push_back({score, order, appResult(entry)});
        ++order;
    }
    std::stable_sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) {
        if (a.score != b.score)
            return a.score > b.score;
        return a.order < b.order;
    });
    std::vector<SpotlightResult> results;
    results.reserve(std::min(limit == 0 ? hits.size() : limit, hits.size()));
    for (const Hit &hit : hits) {
        if (limit != 0 && results.size() >= limit)
            break;
        results.push_back(hit.result);
    }
    return results;
}

std::vector<SpotlightResult> spotlightActionList(const std::string &query, bool caffeineEnabled)
{
    std::vector<SpotlightResult> all;
    auto add = [&all](std::string title, std::string subtitle, std::string icon, std::string glyph,
                      std::string payload, bool confirm) {
        SpotlightResult result;
        result.kind = SpotlightResult::Kind::Action;
        result.title = std::move(title);
        result.subtitle = std::move(subtitle);
        result.icon = std::move(icon);
        result.glyph = std::move(glyph);
        result.payload = std::move(payload);
        result.confirm = confirm;
        all.push_back(std::move(result));
    };
    add("Lock Screen", "Action", {}, "lock", "lock", false);
    add("Sleep", "Action", "weather-clear-night", {}, "suspend", false);
    add("System Settings…", "Action", "preferences-system", {}, "settings", false);
    add(caffeineEnabled ? "Turn Caffeine Off" : "Turn Caffeine On", "Action", "weather-clear", {},
        "caffeine", false);
    add("Take Screenshot", "Action", "camera-photo", {}, "screenshot", false);
    add("Launchpad", "Action", {}, "grid", "launchpad", false);
    add("Log Out", "Action", "system-log-out", {}, "logout", true);
    add("Restart", "Action", "system-reboot", {}, "reboot", true);
    add("Shut Down", "Action", "system-shutdown", {}, "shutdown", true);

    const std::string q = spotlightLower(spotlightTrim(query));
    if (q.empty())
        return all;
    std::vector<SpotlightResult> results;
    for (SpotlightResult &result : all) {
        if (spotlightLower(result.title).find(q) != std::string::npos)
            results.push_back(std::move(result));
    }
    return results;
}

std::vector<SpotlightResult> spotlightSearchWindows(Shell &shell, const std::string &query,
                                                    std::size_t limit)
{
    const std::string q = spotlightLower(spotlightTrim(query));
    std::vector<SpotlightResult> results;
    if (q.empty())
        return results;
    for (uint64_t id : shell.taskWindows().windows()) {
        if (results.size() >= limit)
            break;
        const TaskWindow *window = shell.taskWindows().window(id);
        if (!window)
            continue;
        const DesktopEntryPtr entry = shell.tasks().entryForWindow(id);
        std::string title = window->title;
        if (title.empty() && entry)
            title = entry->name;
        if (title.empty())
            title = window->appId;
        const std::string haystack = spotlightLower(title + " " + window->appId + " "
                                                    + (entry ? entry->name : std::string()));
        if (haystack.find(q) == std::string::npos)
            continue;
        SpotlightResult result;
        result.kind = SpotlightResult::Kind::Window;
        result.title = title;
        result.subtitle = "Open Window";
        if (entry && !entry->icon.empty())
            result.icon = entry->icon;
        else
            result.glyph = "window-add";
        result.payload = std::to_string(id);
        results.push_back(std::move(result));
    }
    return results;
}

std::vector<SpotlightResult> spotlightHomeResults(Shell &shell, const std::string &query)
{
    const std::string q = spotlightTrim(query);
    const std::string lower = spotlightLower(q);
    if (lower.empty())
        return {};

    std::vector<SpotlightResult> results = spotlightSearchApps(shell.applications(), q, 4);

    if (const auto conversion = spotlightConvertUnits(q)) {
        SpotlightResult result;
        result.kind = SpotlightResult::Kind::Conversion;
        result.title = spotlightFormatNumber(conversion->value, 7) + " " + conversion->unit;
        result.subtitle = "Unit conversion";
        result.icon = "accessories-calculator";
        result.payload = spotlightFormatNumber(conversion->value, 10);
        results.insert(results.begin(), std::move(result));
    } else {
        const bool prefixed = !q.empty() && q.front() == '=';
        const std::string expression = prefixed ? spotlightTrim(std::string_view(q).substr(1)) : q;
        const bool hasOperator = expression.find_first_of("+*/%xX×÷()") != std::string::npos;
        if (prefixed || hasOperator) {
            if (const auto value = spotlightCalculate(expression)) {
                SpotlightResult result;
                result.kind = SpotlightResult::Kind::Calculator;
                result.title = spotlightFormatNumber(*value, 10);
                result.subtitle = "Calculator · Return to copy";
                result.glyph = "search";
                result.payload = result.title;
                results.insert(results.begin(), std::move(result));
            }
        }
    }

    const std::vector<SpotlightResult> windows = spotlightSearchWindows(shell, q, 4);
    for (const SpotlightResult &window : windows) {
        if (results.size() >= 6)
            break;
        results.push_back(window);
    }

    const std::vector<SpotlightResult> actions = spotlightActionList({}, shell.caffeineEnabled());
    for (const SpotlightResult &action : actions) {
        if (results.size() >= 6)
            break;
        if (spotlightStartsWith(spotlightLower(action.title), lower))
            results.push_back(action);
    }

    if (!q.empty() && results.size() < 7) {
        SpotlightResult web;
        web.kind = SpotlightResult::Kind::Web;
        web.title = "Search the web for “" + q + "”";
        web.subtitle = "Web Search · Return to open";
        web.glyph = "search";
        web.payload = q;
        results.push_back(std::move(web));
    }
    if (results.size() > 8)
        results.resize(8);
    return results;
}

std::vector<SpotlightResult> spotlightParseCliphist(const std::string &output)
{
    std::vector<SpotlightResult> results;
    for (const std::string &line : splitLines(output)) {
        const std::size_t tab = line.find('\t');
        if (tab == std::string::npos || tab == 0)
            continue;
        const std::string id = spotlightTrim(std::string_view(line).substr(0, tab));
        if (!isDigits(id))
            continue;
        std::string preview = spotlightTrim(std::string_view(line).substr(tab + 1));
        if (preview.empty())
            continue;
        const std::string lower = spotlightLower(preview);
        std::string kind = "Text";
        std::string glyph = "list";
        std::string title = spotlightTruncate(preview, 120);
        if (lower.find("[[ binary data") != std::string::npos || lower.find("binary data") != std::string::npos) {
            kind = "Image";
            glyph = "image";
            title = "Image";
        } else if (lower.rfind("http://", 0) == 0 || lower.rfind("https://", 0) == 0
                   || lower.rfind("www.", 0) == 0) {
            kind = "URL";
        } else if (preview.size() >= 4 && preview.front() == '#'
                   && std::all_of(preview.begin() + 1, preview.end(), [](char c) {
                          return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
                      })) {
            kind = "Color";
        }
        SpotlightResult result;
        result.kind = SpotlightResult::Kind::Clipboard;
        result.title = std::move(title);
        result.subtitle = kind + " · Return to copy";
        result.glyph = std::move(glyph);
        result.payload = id;
        results.push_back(std::move(result));
    }
    return results;
}

std::vector<SpotlightResult> spotlightParseEmoji(const std::string &text)
{
    static const std::pair<const char *, int> kGroups[] = {
            {"Smileys & Emotion", 1}, {"People & Body", 2}, {"Animals & Nature", 3}, {"Food & Drink", 4},
            {"Travel & Places", 5},  {"Activities", 6},    {"Objects", 7},          {"Symbols", 8},
            {"Flags", 9},
    };
    auto groupFor = [](const std::string &name) {
        for (const auto &[group, index] : kGroups) {
            if (name == group)
                return index;
        }
        return -1;
    };

    std::vector<SpotlightResult> results;
    int group = -1;
    for (const std::string &raw : splitLines(text)) {
        const std::string line = spotlightTrim(raw);
        if (line.empty())
            continue;
        if (line.front() == '#') {
            const std::string marker = "# group:";
            if (spotlightStartsWith(line, marker))
                group = groupFor(spotlightTrim(std::string_view(line).substr(marker.size())));
            continue;
        }
        if (group < 0)
            continue;
        const std::size_t semicolon = line.find(';');
        if (semicolon == std::string::npos)
            continue;
        const std::string status = spotlightTrim(std::string_view(line).substr(semicolon + 1,
                                                                                line.find('#') == std::string::npos
                                                                                        ? std::string::npos
                                                                                        : line.find('#') - semicolon - 1));
        if (status != "fully-qualified")
            continue;
        const std::size_t hash = line.find('#');
        if (hash == std::string::npos)
            continue;
        std::size_t pos = hash + 1;
        while (pos < line.size() && isSpace(line[pos]))
            ++pos;
        const std::size_t emojiStart = pos;
        while (pos < line.size() && !isSpace(line[pos]))
            ++pos;
        if (pos == emojiStart)
            continue;
        const std::string emoji = line.substr(emojiStart, pos - emojiStart);
        while (pos < line.size() && isSpace(line[pos]))
            ++pos;
        // The version token, such as E1.0 or E0.6.
        if (pos < line.size() && (line[pos] == 'E' || line[pos] == 'e')) {
            while (pos < line.size() && !isSpace(line[pos]))
                ++pos;
        }
        const std::string name = spotlightTrim(std::string_view(line).substr(pos));
        if (name.empty() || name.find("skin tone") != std::string::npos)
            continue;
        SpotlightResult result;
        result.kind = SpotlightResult::Kind::Emoji;
        result.title = emoji;
        result.subtitle = name;
        result.payload = emoji;
        result.group = group;
        results.push_back(std::move(result));
    }
    return results;
}

std::vector<SpotlightResult> spotlightParseFiles(const std::string &output, const std::string &term)
{
    (void)term;
    std::vector<SpotlightResult> results;
    for (const std::string &line : splitLines(output)) {
        const std::string path = spotlightTrim(line);
        if (path.empty())
            continue;
        std::error_code error;
        const bool directory = std::filesystem::is_directory(path, error);
        std::string name = std::filesystem::path(path).filename().string();
        if (name.empty())
            name = path;
        std::string parent = std::filesystem::path(path).parent_path().string();
        const std::string home = std::getenv("HOME") ? std::getenv("HOME") : "";
        if (!home.empty() && spotlightStartsWith(parent, home)) {
            if (parent.size() == home.size())
                parent = "~";
            else if (parent[home.size()] == '/')
                parent = "~" + parent.substr(home.size());
        }
        SpotlightResult result;
        result.kind = SpotlightResult::Kind::File;
        result.title = name;
        result.subtitle = (directory ? "Folder · " : "File · ") + parent;
        result.icon = directory ? "folder" : "text-x-generic";
        result.payload = path;
        results.push_back(std::move(result));
    }
    return results;
}

} // namespace cutefish::shell
