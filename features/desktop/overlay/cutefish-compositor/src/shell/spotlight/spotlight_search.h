// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_SPOTLIGHT_SPOTLIGHT_SEARCH_H_
#define CUTEFISH_SHELL_SPOTLIGHT_SPOTLIGHT_SEARCH_H_

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace cutefish::shell {

class Applications;
class Shell;

// One row, cell or action Spotlight can show.
struct SpotlightResult
{
    enum class Kind {
        Application,
        Window,
        File,
        Calculator,
        Conversion,
        Action,
        Web,
        Clipboard,
        Emoji,
        Info,
    };

    Kind kind = Kind::Info;
    std::string title;
    std::string subtitle;
    // A freedesktop icon name or an absolute file path; empty for none.
    std::string icon;
    // A built-in single-colour glyph, such as "lock" or "folder"; empty for none.
    std::string glyph;
    // An image file shown as a live thumbnail in place of the glyph, e.g. a
    // clipboard image; empty for none.
    std::string previewPath;
    // What the action needs: a desktop id, window id, path, number, query,
    // clipboard id, emoji or action name.
    std::string payload;
    // Asks for a second Return before running, as MacShell's power actions do.
    bool confirm = false;
    // Emoji group: 1 Smileys, 2 People, ... 9 Flags; 0 elsewhere.
    int group = 0;
};

struct SpotlightConversion
{
    double value = 0;
    std::string unit;
};

// Text helpers shared with the view.
std::string spotlightTrim(std::string_view text);
std::string spotlightLower(std::string_view text);
bool spotlightStartsWith(const std::string &text, std::string_view prefix);
std::string spotlightTruncate(std::string text, std::size_t width);

std::string spotlightUrlEncode(const std::string &text);
std::string spotlightFileUrl(const std::string &path);

// Calculator and unit conversion, matching MacShell's Spotlight.
std::optional<double> spotlightCalculate(const std::string &expression);
std::string spotlightFormatNumber(double value, int precision = 10);
std::optional<SpotlightConversion> spotlightConvertUnits(const std::string &query);

// True for "file <term>" / "find <term>"; `term` may be empty.
bool spotlightFileQuery(const std::string &query, std::string *term);

// Search providers.
std::vector<SpotlightResult> spotlightApplicationList(const Applications &applications);
std::vector<SpotlightResult> spotlightSearchApps(const Applications &applications,
                                                 const std::string &query, std::size_t limit);
std::vector<SpotlightResult> spotlightActionList(const std::string &query, bool caffeineEnabled);
std::vector<SpotlightResult> spotlightSearchWindows(Shell &shell, const std::string &query,
                                                    std::size_t limit);
std::vector<SpotlightResult> spotlightHomeResults(Shell &shell, const std::string &query);
std::vector<SpotlightResult> spotlightInfoResult(std::string title, std::string subtitle = {});

// Async input parsers.
std::vector<SpotlightResult> spotlightParseEmoji(const std::string &text);
std::vector<SpotlightResult> spotlightParseFiles(const std::string &output, const std::string &term);

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_SPOTLIGHT_SPOTLIGHT_SEARCH_H_
