// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/spotlight/spotlight_view.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/dbus.h"
#include "base/desktop_entry.h"
#include "base/process.h"
#include "base/signal.h"
#include "base/thread_pool.h"
#include "base/timer.h"
#include "core/main_loop.h"
#include "shell/common/app_launcher.h"
#include "shell/common/applications.h"
#include "shell/common/file_theme_icon.h"
#include "shell/common/task_manager.h"
#include "shell/common/task_windows.h"
#include "shell/clipboard/clipboard_history.h"
#include "shell/clipboard/clipboard_store.h"
#include "shell/shell.h"
#include "shell/spotlight/spotlight_search.h"
#include "ui/bitmap.h"
#include "ui/clipboard.h"
#include "ui/color_mixer.h"
#include "ui/event.h"
#include "ui/icon.h"
#include "ui/image_view.h"
#include "ui/keys.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/text_field.h"
#include "ui/theme.h"

namespace cutefish::shell {

namespace {

constexpr int kHeaderHeight = 64;
constexpr double kPad = 12;
constexpr double kCardRadius = 28;
constexpr double kRowHeight = 52;
constexpr double kFooterHeight = 28;
constexpr double kNavButton = 34;
constexpr double kNavGap = 6;
constexpr int kNavCount = 5;
constexpr double kNavWidth = kNavCount * kNavButton + (kNavCount - 1) * kNavGap;
constexpr int kListRows = 8;
constexpr int kFileRows = 5;
constexpr int kClipRows = 6;
constexpr int kAppCols = 5;
constexpr int kAppRows = 4;
constexpr double kAppCellHeight = 86;
constexpr int kEmojiCols = 12;
constexpr int kEmojiRows = 4;
constexpr double kEmojiCell = 52;

class SpotlightField final : public ui::TextField
{
public:
    std::function<bool(const ui::KeyEvent &)> onKey;

protected:
    bool keyPress(const ui::KeyEvent &event) override
    {
        if (onKey && onKey(event))
            return true;
        return ui::TextField::keyPress(event);
    }
};

const char *categoryLabel(int category)
{
    switch (category) {
    case 0:
        return "Recent";
    case 1:
        return "Smileys & Emotion";
    case 2:
        return "People & Body";
    case 3:
        return "Animals & Nature";
    case 4:
        return "Food & Drink";
    case 5:
        return "Travel & Places";
    case 6:
        return "Activities";
    case 7:
        return "Objects";
    case 8:
        return "Symbols";
    case 9:
        return "Flags";
    default:
        return "";
    }
}

std::string defaultIconFor(const SpotlightResult &result)
{
    switch (result.kind) {
    case SpotlightResult::Kind::Application:
        return "application-x-executable";
    case SpotlightResult::Kind::Window:
        return "window-add";
    case SpotlightResult::Kind::File:
        return "text-x-generic";
    case SpotlightResult::Kind::Clipboard:
        return "edit-paste";
    default:
        return "system-search";
    }
}

static constexpr int kPreviewPixels = 96;

// On a worker: the clipboard entry's image, decoded small for a result row.
static ui::Bitmap decodeClipboardPreview(const std::string &bodyPath)
{
    for (const auto &[type, data] : ClipboardStore::readBody(bodyPath)) {
        if (type.rfind("image/", 0) == 0 && !data.empty()) {
            ui::Bitmap bitmap = ui::Bitmap::decode(data, base::Size(kPreviewPixels, kPreviewPixels),
                                                   ui::Bitmap::Scaling::Fit);
            if (!bitmap.isNull())
                return bitmap;
        }
    }
    return {};
}

static void showPreviewBitmap(ui::ImageView *view, const ui::Bitmap &bitmap)
{
    if (!bitmap.isNull())
        view->setPixels(bitmap.width(), bitmap.height(),
                        reinterpret_cast<const uint32_t *>(bitmap.constBits()), bitmap.stride(), true);
}

template<typename... Args>
void callService(const char *service, const char *path, const char *interface, const char *method,
                 const Args &...arguments)
{
    if (base::dbus::Connection *bus = base::dbus::Connection::session())
        base::dbus::Proxy(bus, service, path, interface).send(method, arguments...);
}

} // namespace

struct SpotlightView::Private
{
    Private(SpotlightView &owner, Shell &shellRef, ClipboardHistory *clipboardHistory);

    SpotlightView &view;
    Shell &shell;

    Mode mode = Mode::Home;
    std::string query;
    std::string armed;
    std::vector<SpotlightResult> results;
    int selected = 0;
    int topRow = 0;

    // Clipboard history: the shell's own store (org.cutefish.ClipboardHistory).
    ClipboardHistory *clipboard = nullptr;
    base::Subscription clipChanged;

    // Emoji (system emoji-test.txt, loaded once on first use).
    bool emojiLoaded = false;
    bool emojiLoading = false;
    int emojiCategory = 1;
    std::vector<std::string> emojiRecent;
    std::vector<SpotlightResult> emojiAll;
    std::unique_ptr<base::Process> emojiProcess;
    std::string emojiOutput;

    // Asynchronous file search.
    bool fileSearching = false;
    std::string fileTerm;
    std::string fileResultsTerm;
    uint64_t fileSerial = 0;
    std::unique_ptr<base::Process> fileProcess;
    std::string fileOutput;
    base::Timer fileDebounce;

    SpotlightField *search = nullptr;
    ui::Icon *searchIcon = nullptr;

    struct NavIcon
    {
        ui::Icon *glyph = nullptr;
        ui::ThemeIcon *theme = nullptr;
    };
    std::array<NavIcon, kNavCount> nav {};

    struct RowWidgets
    {
        FileThemeIcon *icon = nullptr;
        ui::Icon *glyph = nullptr;
        ui::ImageView *preview = nullptr;
        ui::Label *title = nullptr;
        ui::Label *subtitle = nullptr;
    };
    std::array<RowWidgets, kListRows> rows {};

    // Clipboard image previews, decoded on a worker and kept by body path.
    std::map<std::string, ui::Bitmap> previewBitmaps;
    std::map<std::string, base::Job> previewJobs;
    std::set<std::string> previewFailed;

    struct AppCell
    {
        FileThemeIcon *icon = nullptr;
        ui::Label *label = nullptr;
    };
    std::array<AppCell, kAppCols * kAppRows> appCells {};

    std::array<ui::Label *, kEmojiCols * kEmojiRows> emojiCells {};

    ui::Label *emptyLabel = nullptr;
    ui::Label *footerLabel = nullptr;

    ui::Color textColor;
    ui::Color mutedColor;
    ui::Color selectedTextColor;
    ui::Color highlightColor;
    ui::Color borderColor;
    ui::Color searchFill;
    ui::Color navFill;
    ui::Color navActiveFill;

    base::Subscription themeChanged;
    base::Subscription appsChanged;

    // ── construction and theme ──
    void applyTheme();
    void updateNavColors();
    bool navActive(int index) const;
    void styleLabel(ui::Label *label, int weight);

    // ── geometry ──
    double width() const { return view.geometry().width; }
    ui::RectF searchPillRect(double width) const;
    ui::RectF navRect(int index, double width) const;
    int maxListRows() const;
    int gridCols() const;
    int gridRows() const;
    bool footerVisible() const;
    int selectedSlot() const;
    std::string footerText() const;
    bool fileQueryActive() const;

    // ── content ──
    void rebuild();
    void renderContent(bool notify);
    void hideContentWidgets();
    const ui::Bitmap *previewBitmap(const std::string &path);
    void bindRow(int slot, const SpotlightResult &result, bool selected);
    void bindAppCell(int slot, const SpotlightResult &result, bool selected);
    void bindEmojiCell(int slot, const SpotlightResult &result, bool selected);
    std::string placeholderText() const;

    // ── query, modes, clipboard, emoji, files ──
    void queryChanged();
    void activateMode(Mode newMode, bool freshOpen);
    void loadEmoji();
    std::vector<SpotlightResult> clipboardResults() const;
    std::vector<SpotlightResult> filterClipboard();
    void filterEmoji();
    void scheduleFileSearch(const std::string &term);
    void runFileSearch();
    void onApplicationsChanged();
    void deleteClipboardEntry(const std::string &id);

    // ── input and activation ──
    bool handleKey(const ui::KeyEvent &event);
    bool handlePointerPress(const ui::PointerEvent &event);
    bool handleHoverMove(const ui::PointerEvent &event);
    bool handleScroll(const ui::ScrollEvent &event);
    void activateNav(int index);
    void moveSelection(int delta);
    void moveGrid(int dx, int dy);
    int indexAtPoint(ui::PointF point) const;
    void activateSelected();
    void runResult(const SpotlightResult &result);
    void runAction(const std::string &action);
    void launchApplication(const std::string &id);
    void openPath(const std::string &path);
    void copyText(const std::string &text);
    void copyClipboardEntry(const std::string &id);
    void pickEmoji(const std::string &emoji);
};

SpotlightView::Private::Private(SpotlightView &owner, Shell &shellRef, ClipboardHistory *clipboardHistory)
    : view(owner)
    , shell(shellRef)
    , clipboard(clipboardHistory)
{
    search = view.addChild<SpotlightField>();
    search->setName("spotlight-search");
    search->setFrameVisible(false);
    search->setTextMargins(4, 8);
    search->setSelectByMouse(true);
    search->setPlaceholderColor(ui::Color {255, 255, 255, 150});
    search->onKey = [this](const ui::KeyEvent &event) { return handleKey(event); };
    search->onTextChanged = [this] { queryChanged(); };

    searchIcon = view.addChild<ui::Icon>("search", 18);

    nav[0].glyph = view.addChild<ui::Icon>("grid", 18);
    nav[1].glyph = view.addChild<ui::Icon>("list", 18);
    nav[2].glyph = view.addChild<ui::Icon>("folder", 18);
    // nav[3] is the clipboard: drawn in paint(), as a board with a clip.
    nav[4].theme = view.addChild<ui::ThemeIcon>("face-smile", 18);

    for (RowWidgets &row : rows) {
        row.icon = view.addChild<FileThemeIcon>(std::string(), 30);
        row.glyph = view.addChild<ui::Icon>(std::string(), 22);
        row.preview = view.addChild<ui::ImageView>();
        row.preview->setFillMode(ui::ImageView::FillMode::PreserveAspectCrop);
        row.preview->setCornerRadius(7);
        row.preview->setRendering(ui::ImageView::Rendering::MaskedLayer);
        row.preview->setVisible(false);
        row.title = view.addChild<ui::Label>();
        row.subtitle = view.addChild<ui::Label>();
        styleLabel(row.title, 500);
        styleLabel(row.subtitle, 400);
    }
    for (AppCell &cell : appCells) {
        cell.icon = view.addChild<FileThemeIcon>(std::string(), 44);
        cell.label = view.addChild<ui::Label>();
        cell.label->setTextAlignment(ui::Label::TextAlignment::Center);
        cell.label->setElide(ui::Label::Elide::Right);
        cell.label->setFadesWhenDisabled(false);
    }
    for (ui::Label *&cell : emojiCells) {
        cell = view.addChild<ui::Label>();
        cell->setTextAlignment(ui::Label::TextAlignment::Center);
        cell->setVerticallyCentered(true);
        cell->setFadesWhenDisabled(false);
    }

    emptyLabel = view.addChild<ui::Label>();
    emptyLabel->setTextAlignment(ui::Label::TextAlignment::Center);
    emptyLabel->setVerticallyCentered(true);
    emptyLabel->setWrap(true);
    emptyLabel->setFadesWhenDisabled(false);

    footerLabel = view.addChild<ui::Label>();
    footerLabel->setVerticallyCentered(true);
    footerLabel->setElide(ui::Label::Elide::Right);
    footerLabel->setFadesWhenDisabled(false);

    view.setTracksHover(true);
    view.setClipsChildren(false);

    fileDebounce.setSingleShot(true);
    fileDebounce.setInterval(std::chrono::milliseconds(260));
    fileDebounce.onTimeout = [this] { runFileSearch(); };

    themeChanged = ui::Theme::changed().connect([this] { applyTheme(); });
    appsChanged = shell.applications().changed.connect([this] { onApplicationsChanged(); });
    if (clipboard)
        clipChanged = clipboard->store().changed.connect([this] {
            if (mode == Mode::Clipboard)
                rebuild();
        });

    applyTheme();
    rebuild();
}

void SpotlightView::Private::styleLabel(ui::Label *label, int weight)
{
    label->setWeight(weight);
    label->setElide(ui::Label::Elide::Right);
    label->setFadesWhenDisabled(false);
}

void SpotlightView::Private::applyTheme()
{
    const ui::Theme &theme = ui::Theme::current();
    textColor = theme.text;
    mutedColor = theme.text.withAlpha(0.62);
    selectedTextColor = theme.highlightedText;
    highlightColor = theme.highlight;
    borderColor = theme.darkMode ? ui::Color {255, 255, 255, 42} : ui::Color {0, 0, 0, 32};
    searchFill = theme.darkMode ? ui::Color {255, 255, 255, 20} : ui::Color {0, 0, 0, 14};
    navFill = theme.darkMode ? ui::Color {255, 255, 255, 20} : ui::Color {0, 0, 0, 14};
    navActiveFill = theme.highlight;

    search->setFontFamily(theme.fontFamily);
    search->setFontSize(theme.fontSize() + 2.0);
    search->setTextColor(textColor);
    search->setPlaceholderColor(mutedColor.withAlpha(0.85));
    search->setSelectionColors(theme.highlight, theme.highlightedText);
    searchIcon->setColor(mutedColor);

    const double titleSize = theme.fontSize() + 1.0;
    const double smallSize = std::max(10.0, theme.smallFontSize());
    for (RowWidgets &row : rows) {
        row.title->setFontFamily(theme.fontFamily);
        row.title->setFontSize(titleSize);
        row.subtitle->setFontFamily(theme.fontFamily);
        row.subtitle->setFontSize(smallSize);
    }
    for (AppCell &cell : appCells) {
        cell.label->setFontFamily(theme.fontFamily);
        cell.label->setFontSize(smallSize);
    }
    for (ui::Label *cell : emojiCells) {
        cell->setFontFamily(theme.fontFamily);
        cell->setFontSize(28);
    }
    emptyLabel->setFontFamily(theme.fontFamily);
    emptyLabel->setFontSize(theme.fontSize());
    footerLabel->setFontFamily(theme.fontFamily);
    footerLabel->setFontSize(smallSize);

    updateNavColors();
    renderContent(false);
}

void SpotlightView::Private::updateNavColors()
{
    for (int i = 0; i < kNavCount; ++i) {
        if (nav[i].glyph)
            nav[i].glyph->setColor(navActive(i) ? selectedTextColor : textColor.withAlpha(0.82));
    }
}

bool SpotlightView::Private::navActive(int index) const
{
    switch (index) {
    case 0:
        return mode == Mode::Apps;
    case 1:
        return mode == Mode::Actions;
    case 2:
        return mode == Mode::Home && fileQueryActive();
    case 3:
        return mode == Mode::Clipboard;
    case 4:
        return mode == Mode::Emoji;
    default:
        return false;
    }
}

ui::RectF SpotlightView::Private::searchPillRect(double w) const
{
    // Inset by the same kPad on every side as the card's border, so the pill's
    // corners share the card's centre (radius 28 - 12 = 16): concentric sides.
    return {kPad, kPad, std::max(100.0, w - 2 * kPad - kNavWidth - kPad), 40};
}

ui::RectF SpotlightView::Private::navRect(int index, double w) const
{
    const double start = w - kPad - kNavWidth;
    const double x = start + index * (kNavButton + kNavGap);
    return {x, (kHeaderHeight - kNavButton) / 2, kNavButton, kNavButton};
}

int SpotlightView::Private::maxListRows() const
{
    if (mode == Mode::Clipboard)
        return kClipRows;
    if (mode == Mode::Home && fileQueryActive())
        return kFileRows;
    return kListRows;
}

int SpotlightView::Private::gridCols() const
{
    if (mode == Mode::Apps)
        return kAppCols;
    if (mode == Mode::Emoji)
        return kEmojiCols;
    return 1;
}

int SpotlightView::Private::gridRows() const
{
    if (mode == Mode::Apps)
        return kAppRows;
    if (mode == Mode::Emoji)
        return kEmojiRows;
    return 0;
}

bool SpotlightView::Private::fileQueryActive() const
{
    return mode == Mode::Home && spotlightFileQuery(query, nullptr);
}

bool SpotlightView::Private::footerVisible() const
{
    if (mode == Mode::Apps || mode == Mode::Emoji || mode == Mode::Clipboard)
        return true;
    return !results.empty() && !(mode == Mode::Home && spotlightTrim(query).empty());
}

int SpotlightView::Private::selectedSlot() const
{
    const int count = int(results.size());
    if (selected < 0 || selected >= count)
        return -1;
    if (mode == Mode::Apps || mode == Mode::Emoji) {
        const int cols = gridCols();
        const int slot = selected - topRow * cols;
        if (slot < 0 || slot >= cols * gridRows())
            return -1;
        return slot;
    }
    if (mode == Mode::Home || mode == Mode::Actions || mode == Mode::Clipboard) {
        const int slot = selected - topRow;
        const int visible = std::min(count, maxListRows());
        if (slot < 0 || slot >= visible)
            return -1;
        return slot;
    }
    return -1;
}

std::string SpotlightView::Private::footerText() const
{
    if (mode == Mode::Apps) {
        std::string text;
        if (selected >= 0 && selected < int(results.size()))
            text = results[selected].title + "   ";
        return text + "↑↓←→ Move   ↵ Open   esc Back";
    }
    if (mode == Mode::Emoji) {
        const bool searching = !spotlightTrim(query).empty();
        std::string text = searching ? "Search" : categoryLabel(emojiCategory);
        if (selected >= 0 && selected < int(results.size())) {
            const SpotlightResult &entry = results[selected];
            text = entry.title + "  " + entry.subtitle + "   " + text;
        }
        return text + "   Tab: Categories   ↵ Copy";
    }
    if (!armed.empty())
        return "Press Return again to confirm";
    if (mode == Mode::Clipboard)
        return "↑↓ Move   ↵ / Click: Copy   Del Delete   esc Close";
    return "↑↓ Move   ↵ Open   esc Close";
}

std::string SpotlightView::Private::placeholderText() const
{
    switch (mode) {
    case Mode::Apps:
        return "Search Applications";
    case Mode::Actions:
        return "Search Actions";
    case Mode::Clipboard:
        return "Search Clipboard";
    case Mode::Emoji:
        return "Search Emoji";
    case Mode::Home:
    default:
        return "Spotlight Search";
    }
}

void SpotlightView::Private::hideContentWidgets()
{
    for (RowWidgets &row : rows) {
        row.icon->setVisible(false);
        row.glyph->setVisible(false);
        row.preview->setVisible(false);
        row.title->setVisible(false);
        row.subtitle->setVisible(false);
    }
    for (AppCell &cell : appCells) {
        cell.icon->setVisible(false);
        cell.label->setVisible(false);
    }
    for (ui::Label *cell : emojiCells)
        cell->setVisible(false);
    emptyLabel->setVisible(false);
    footerLabel->setVisible(false);
}

const ui::Bitmap *SpotlightView::Private::previewBitmap(const std::string &path)
{
    if (path.empty() || previewFailed.count(path))
        return nullptr;
    if (const auto it = previewBitmaps.find(path); it != previewBitmaps.end())
        return it->second.isNull() ? nullptr : &it->second;
    if (previewJobs.count(path))
        return nullptr;
    previewJobs[path] = base::runInThread(
            [path] { return decodeClipboardPreview(path); },
            [this, path](ui::Bitmap bitmap) {
                previewJobs.erase(path);
                if (bitmap.isNull()) {
                    previewFailed.insert(path);
                } else {
                    previewBitmaps[path] = std::move(bitmap);
                }
                if (mode == Mode::Clipboard)
                    renderContent(false);
            });
    return nullptr;
}

void SpotlightView::Private::bindRow(int slot, const SpotlightResult &result, bool selected)
{
    if (slot < 0 || slot >= kListRows)
        return;
    RowWidgets &row = rows[slot];
    const bool glyph = !result.glyph.empty();
    const ui::Bitmap *preview = result.previewPath.empty() ? nullptr : previewBitmap(result.previewPath);
    const bool shown = preview != nullptr;
    row.preview->setVisible(shown);
    if (shown)
        showPreviewBitmap(row.preview, *preview);
    row.glyph->setVisible(!shown && glyph);
    row.icon->setVisible(!shown && !glyph);
    if (glyph) {
        row.glyph->setIconName(result.glyph);
        row.glyph->setColor(selected ? selectedTextColor : textColor.withAlpha(0.85));
    } else {
        row.icon->setIconName(result.icon.empty() ? defaultIconFor(result) : result.icon);
    }
    row.title->setText(result.title);
    row.title->setColor(selected ? selectedTextColor : textColor);
    row.subtitle->setText(result.subtitle);
    row.subtitle->setColor(selected ? selectedTextColor.withAlpha(0.82) : mutedColor);
    row.title->setVisible(true);
    row.subtitle->setVisible(true);
}

void SpotlightView::Private::bindAppCell(int slot, const SpotlightResult &result, bool selected)
{
    if (slot < 0 || slot >= int(appCells.size()))
        return;
    AppCell &cell = appCells[size_t(slot)];
    cell.icon->setIconName(result.icon.empty() ? defaultIconFor(result) : result.icon);
    cell.icon->setVisible(true);
    cell.label->setText(result.title);
    cell.label->setColor(selected ? selectedTextColor : textColor);
    cell.label->setVisible(true);
}

void SpotlightView::Private::bindEmojiCell(int slot, const SpotlightResult &result, bool selected)
{
    if (slot < 0 || slot >= int(emojiCells.size()))
        return;
    ui::Label *cell = emojiCells[size_t(slot)];
    cell->setText(result.title);
    cell->setColor(selected ? selectedTextColor : textColor);
    cell->setVisible(true);
}

void SpotlightView::Private::renderContent(bool notify)
{
    const int count = int(results.size());
    const bool grid = mode == Mode::Apps || mode == Mode::Emoji;
    const int cols = grid ? gridCols() : 1;
    const int visibleRows = mode == Mode::Apps ? kAppRows
                           : mode == Mode::Emoji ? kEmojiRows
                                                  : std::min(count, maxListRows());
    if (count == 0) {
        selected = 0;
        topRow = 0;
    } else {
        selected = std::clamp(selected, 0, count - 1);
        const int totalRows = (count + cols - 1) / cols;
        const int visible = std::max(1, visibleRows);
        const int selRow = selected / cols;
        if (selRow < topRow)
            topRow = selRow;
        if (selRow >= topRow + visible)
            topRow = selRow - visible + 1;
        topRow = std::clamp(topRow, 0, std::max(0, totalRows - visible));
    }

    hideContentWidgets();

    if (mode == Mode::Home || mode == Mode::Actions || mode == Mode::Clipboard) {
        const int visible = std::min(count, maxListRows());
        for (int slot = 0; slot < visible; ++slot) {
            const int index = topRow + slot;
            if (index >= count)
                break;
            bindRow(slot, results[size_t(index)], index == selected);
        }
    } else if (mode == Mode::Apps) {
        const int baseRow = topRow;
        for (int slot = 0; slot < kAppCols * kAppRows; ++slot) {
            const int index = baseRow * kAppCols + slot;
            if (index >= count)
                break;
            bindAppCell(slot, results[size_t(index)], index == selected);
        }
    } else if (mode == Mode::Emoji) {
        const int baseRow = topRow;
        for (int slot = 0; slot < kEmojiCols * kEmojiRows; ++slot) {
            const int index = baseRow * kEmojiCols + slot;
            if (index >= count)
                break;
            bindEmojiCell(slot, results[size_t(index)], index == selected);
        }
    }

    if (mode == Mode::Apps || mode == Mode::Emoji) {
        const bool empty = count == 0;
        emptyLabel->setVisible(empty);
        if (empty) {
            std::string message;
            if (mode == Mode::Apps) {
                message = spotlightTrim(query).empty() ? "Loading Applications…" : "No Results";
            } else if (emojiLoading) {
                message = "Loading Emoji…";
            } else if (!spotlightTrim(query).empty()) {
                message = "No Results";
            } else if (emojiCategory == 0) {
                message = "No recently used emoji";
            } else if (!emojiLoaded || emojiAll.empty()) {
                message = "Emoji data unavailable";
            } else {
                message = "No Results";
            }
            emptyLabel->setText(message);
            emptyLabel->setColor(mutedColor);
        }
    }

    const bool showFooter = footerVisible();
    footerLabel->setVisible(showFooter);
    if (showFooter) {
        footerLabel->setText(footerText());
        footerLabel->setColor(mutedColor);
    }
    updateNavColors();

    view.requestLayout();
    view.requestPaint();
    if (notify && view.onContentChanged)
        view.onContentChanged();
}

void SpotlightView::Private::rebuild()
{
    if (mode == Mode::Home) {
        std::string term;
        if (spotlightFileQuery(query, &term)) {
            if (term.empty()) {
                ++fileSerial;
                fileSearching = false;
                results = spotlightInfoResult("Type a file name to search", "Files");
                renderContent(true);
                return;
            }
            scheduleFileSearch(term);
            return;
        }
        ++fileSerial;
        fileSearching = false;
        fileTerm.clear();
        results = spotlightHomeResults(shell, query);
    } else if (mode == Mode::Actions) {
        results = spotlightActionList(query, shell.caffeineEnabled());
        if (results.empty())
            results = spotlightInfoResult("No matching actions", "Actions");
    } else if (mode == Mode::Clipboard) {
        results = filterClipboard();
    } else if (mode == Mode::Apps) {
        if (spotlightTrim(query).empty())
            results = spotlightApplicationList(shell.applications());
        else
            results = spotlightSearchApps(shell.applications(), query, 500);
    } else if (mode == Mode::Emoji) {
        filterEmoji();
    }
    if (selected >= int(results.size()))
        selected = 0;
    renderContent(true);
}

void SpotlightView::Private::queryChanged()
{
    query = search->text();
    selected = 0;
    topRow = 0;
    armed.clear();
    if (mode == Mode::Home) {
        std::string term;
        if (spotlightFileQuery(query, &term)) {
            if (term.empty()) {
                ++fileSerial;
                fileSearching = false;
                results = spotlightInfoResult("Type a file name to search", "Files");
                renderContent(true);
            } else {
                scheduleFileSearch(term);
            }
            return;
        }
        ++fileSerial;
        fileSearching = false;
        fileTerm.clear();
        results = spotlightHomeResults(shell, query);
        renderContent(true);
        return;
    }
    rebuild();
}

void SpotlightView::Private::activateMode(Mode newMode, bool freshOpen)
{
    mode = newMode;
    query.clear();
    selected = 0;
    topRow = 0;
    armed.clear();
    if (freshOpen)
        emojiCategory = emojiRecent.empty() ? 1 : 0;
    search->setPlaceholder(placeholderText());
    if (!search->text().empty())
        search->setText({});
    else
        rebuild();
    if (mode == Mode::Emoji) {
        if (!emojiLoaded && !emojiLoading)
            loadEmoji();
        else
            rebuild();
    }
}

void SpotlightView::Private::onApplicationsChanged()
{
    if (mode == Mode::Apps)
        rebuild();
    else if (mode == Mode::Home && !spotlightFileQuery(query, nullptr))
        rebuild();
}

std::vector<SpotlightResult> SpotlightView::Private::clipboardResults() const
{
    std::vector<SpotlightResult> out;
    if (!clipboard)
        return out;
    const std::vector<ClipboardEntry> &entries = clipboard->store().entries();
    out.reserve(entries.size());
    for (const ClipboardEntry &entry : entries) {
        SpotlightResult result;
        result.kind = SpotlightResult::Kind::Clipboard;
        result.payload = entry.key;
        switch (entry.kind) {
        case ClipboardEntry::Kind::Text: {
            // One line: the text's start, with its white space folded.
            std::string preview;
            preview.reserve(entry.text.size());
            bool spaced = false;
            for (char c : entry.text) {
                if (c == '\n' || c == '\r' || c == '\t' || c == ' ') {
                    spaced = true;
                    continue;
                }
                if (spaced && !preview.empty())
                    preview += ' ';
                spaced = false;
                preview += c;
            }
            preview = spotlightTrim(preview);
            if (preview.empty())
                continue;
            const std::string lower = spotlightLower(preview);
            std::string kind = "Text";
            std::string glyph = "list";
            if (lower.rfind("http://", 0) == 0 || lower.rfind("https://", 0) == 0
                || lower.rfind("www.", 0) == 0) {
                kind = "URL";
            } else if (preview.size() >= 4 && preview.front() == '#'
                       && std::all_of(preview.begin() + 1, preview.end(), [](char c) {
                              return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')
                                      || (c >= 'A' && c <= 'F');
                          })) {
                kind = "Color";
            }
            result.title = spotlightTruncate(preview, 120);
            result.subtitle = kind + " · Return to copy";
            result.glyph = std::move(glyph);
            break;
        }
        case ClipboardEntry::Kind::Image:
            result.title = "Image";
            result.subtitle = "Image · Return to copy";
            result.glyph = "image";
            result.previewPath = clipboard->store().bodyPath(entry.key);
            break;
        case ClipboardEntry::Kind::Files: {
            std::string title = "Files";
            if (entry.files.size() == 1)
                title = std::filesystem::path(entry.files.front()).filename().string();
            else if (!entry.files.empty())
                title = std::to_string(entry.files.size()) + " Files";
            result.title = spotlightTruncate(title, 120);
            result.subtitle = entry.files.size() == 1 ? "File · Return to copy" : "Files · Return to copy";
            result.glyph = "folder";
            break;
        }
        }
        out.push_back(std::move(result));
    }
    return out;
}

std::vector<SpotlightResult> SpotlightView::Private::filterClipboard()
{
    if (!clipboard)
        return spotlightInfoResult("Clipboard history unavailable", "Clipboard");
    if (!clipboard->store().isLoaded())
        return spotlightInfoResult("Loading Clipboard…", "Clipboard");
    const std::vector<SpotlightResult> all = clipboardResults();
    if (all.empty())
        return spotlightInfoResult("Clipboard history is empty", "Clipboard");
    const std::string q = spotlightLower(spotlightTrim(query));
    std::vector<SpotlightResult> out;
    for (const SpotlightResult &entry : all) {
        if (!q.empty()
            && spotlightLower(entry.title + " " + entry.subtitle).find(q) == std::string::npos)
            continue;
        out.push_back(entry);
        if (out.size() >= 150)
            break;
    }
    if (out.empty())
        return spotlightInfoResult("No matching clipboard items", "Clipboard");
    return out;
}

void SpotlightView::Private::deleteClipboardEntry(const std::string &id)
{
    if (id.empty() || !clipboard)
        return;
    // The store's changed signal rebuilds the list.
    clipboard->store().remove(id);
}

void SpotlightView::Private::loadEmoji()
{
    emojiLoading = true;
    emojiOutput.clear();
    auto process = std::make_unique<base::Process>(core::mainLoop());
    process->onStandardOutput = [this](std::string_view chunk) { emojiOutput.append(chunk); };
    process->onFinished = [this](int, bool) {
        emojiLoading = false;
        emojiLoaded = true;
        emojiAll = spotlightParseEmoji(emojiOutput);
        if (mode == Mode::Emoji)
            rebuild();
    };
    const char *script =
            "for f in /usr/share/unicode/emoji/emoji-test.txt "
            "/usr/share/unicode/ucd/emoji/emoji-test.txt "
            "/usr/share/unicode-emoji/emoji-test.txt "
            "/usr/local/share/unicode/emoji/emoji-test.txt "
            "\"$HOME/.local/share/unicode/emoji-test.txt\"; do "
            "[ -r \"$f\" ] && { cat \"$f\"; exit 0; }; done; exit 1";
    const bool started = process->start("sh", {"-c", script});
    emojiProcess = std::move(process);
    if (!started) {
        emojiLoading = false;
        emojiLoaded = true;
    }
    if (mode == Mode::Emoji)
        rebuild();
}

void SpotlightView::Private::filterEmoji()
{
    const std::string q = spotlightLower(spotlightTrim(query));
    std::vector<SpotlightResult> out;
    if (!q.empty()) {
        struct Hit
        {
            int score;
            std::size_t order;
            std::size_t index;
        };
        std::vector<Hit> hits;
        for (std::size_t i = 0; i < emojiAll.size(); ++i) {
            const std::string name = spotlightLower(emojiAll[i].subtitle);
            const std::size_t pos = name.find(q);
            if (pos == std::string::npos)
                continue;
            int score = 2;
            if (name == q)
                score = 0;
            else if (pos == 0)
                score = 1;
            else if (name.find(" " + q) != std::string::npos)
                score = 1;
            hits.push_back({score, i, i});
        }
        std::stable_sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) {
            if (a.score != b.score)
                return a.score < b.score;
            return a.order < b.order;
        });
        for (const Hit &hit : hits) {
            out.push_back(emojiAll[hit.index]);
            if (out.size() >= 240)
                break;
        }
    } else if (emojiCategory == 0) {
        for (const std::string &emoji : emojiRecent) {
            const auto it = std::find_if(emojiAll.begin(), emojiAll.end(),
                                         [&emoji](const SpotlightResult &entry) { return entry.title == emoji; });
            if (it != emojiAll.end())
                out.push_back(*it);
        }
    } else {
        for (const SpotlightResult &entry : emojiAll) {
            if (entry.group == emojiCategory)
                out.push_back(entry);
        }
    }
    results = std::move(out);
}

void SpotlightView::Private::scheduleFileSearch(const std::string &term)
{
    ++fileSerial;
    fileSearching = true;
    fileTerm = term;
    fileResultsTerm.clear();
    results = spotlightInfoResult("Searching files…", "Files");
    renderContent(true);
    fileDebounce.start();
}

void SpotlightView::Private::runFileSearch()
{
    if (!fileSearching || mode != Mode::Home)
        return;
    std::string term;
    if (!spotlightFileQuery(query, &term) || term != fileTerm)
        return;
    const uint64_t serial = fileSerial;
    fileOutput.clear();
    auto process = std::make_unique<base::Process>(core::mainLoop());
    process->onStandardOutput = [this](std::string_view chunk) { fileOutput.append(chunk); };
    process->onFinished = [this, serial](int, bool) {
        if (serial != fileSerial || mode != Mode::Home)
            return;
        fileSearching = false;
        fileResultsTerm = fileTerm;
        std::vector<SpotlightResult> hits = spotlightParseFiles(fileOutput, fileTerm);
        if (hits.empty())
            results = spotlightInfoResult("No matching files", "Files");
        else
            results = std::move(hits);
        selected = 0;
        topRow = 0;
        renderContent(true);
    };
    const char *script =
            "find \"$HOME\" \\( -type f -o -type d \\) -iname \"*$1*\" "
            "-not -path '*/.cache/*' -not -path '*/.local/share/Trash/*' "
            "-not -path '*/.git/*' -not -path '*/node_modules/*' 2>/dev/null | head -n 60";
    const bool started = process->start("sh", {"-c", script, "sh", term});
    fileProcess = std::move(process);
    if (!started) {
        fileSearching = false;
        results = spotlightInfoResult("No matching files", "Files");
        renderContent(true);
    }
}

bool SpotlightView::Private::handleKey(const ui::KeyEvent &event)
{
    const int count = int(results.size());
    switch (event.key) {
    case ui::key::Escape:
        if (!armed.empty()) {
            armed.clear();
            renderContent(false);
            return true;
        }
        if (!search->text().empty()) {
            search->setText({});
            return true;
        }
        if (mode != Mode::Home) {
            activateMode(Mode::Home, false);
            return true;
        }
        if (view.onCloseRequested)
            view.onCloseRequested();
        return true;
    case ui::key::Up:
        if (count > 0) {
            if (mode == Mode::Apps || mode == Mode::Emoji)
                moveGrid(0, -1);
            else
                moveSelection(-1);
        }
        return true;
    case ui::key::Down:
        if (count > 0) {
            if (mode == Mode::Apps || mode == Mode::Emoji)
                moveGrid(0, 1);
            else
                moveSelection(1);
        }
        return true;
    case ui::key::Left:
        if (mode == Mode::Apps || mode == Mode::Emoji) {
            if (count > 0)
                moveGrid(-1, 0);
            return true;
        }
        return false;
    case ui::key::Right:
        if (mode == Mode::Apps || mode == Mode::Emoji) {
            if (count > 0)
                moveGrid(1, 0);
            return true;
        }
        return false;
    case ui::key::Tab:
        if (mode == Mode::Emoji && spotlightTrim(query).empty()) {
            const bool backwards = (event.modifiers & ui::ShiftModifier) != 0;
            emojiCategory = (emojiCategory + (backwards ? 9 : 1)) % 10;
            selected = 0;
            topRow = 0;
            armed.clear();
            rebuild();
            return true;
        }
        return false;
    case ui::key::PageUp:
        if (count > 0) {
            if (mode == Mode::Apps)
                moveSelection(-kAppCols * kAppRows);
            else if (mode == Mode::Emoji)
                moveSelection(-kEmojiCols * kEmojiRows);
            else
                moveSelection(-maxListRows());
        }
        return true;
    case ui::key::PageDown:
        if (count > 0) {
            if (mode == Mode::Apps)
                moveSelection(kAppCols * kAppRows);
            else if (mode == Mode::Emoji)
                moveSelection(kEmojiCols * kEmojiRows);
            else
                moveSelection(maxListRows());
        }
        return true;
    case ui::key::Return:
    case ui::key::KeypadEnter:
        activateSelected();
        return true;
    case ui::key::Delete:
        if (mode == Mode::Clipboard && selected >= 0 && selected < count) {
            deleteClipboardEntry(results[size_t(selected)].payload);
            return true;
        }
        return false;
    default:
        return false;
    }
}

void SpotlightView::Private::moveSelection(int delta)
{
    const int count = int(results.size());
    if (count == 0)
        return;
    const int next = std::clamp(selected + delta, 0, count - 1);
    if (next == selected)
        return;
    selected = next;
    armed.clear();
    renderContent(false);
}

void SpotlightView::Private::moveGrid(int dx, int dy)
{
    const int count = int(results.size());
    if (count == 0)
        return;
    const int cols = gridCols();
    const int delta = dx + dy * cols;
    int next = selected + delta;
    if (next < 0)
        next = 0;
    if (next >= count)
        next = count - 1;
    if (next == selected)
        return;
    selected = next;
    armed.clear();
    renderContent(false);
}

int SpotlightView::Private::indexAtPoint(ui::PointF point) const
{
    const double w = width();
    const double contentY = kHeaderHeight + 4;
    const int count = int(results.size());
    if (count == 0)
        return -1;
    if (point.y < contentY)
        return -1;
    if (mode == Mode::Home || mode == Mode::Actions || mode == Mode::Clipboard) {
        const int visible = std::min(count, maxListRows());
        const double bottom = contentY + visible * kRowHeight;
        if (point.y >= bottom)
            return -1;
        const int slot = int((point.y - contentY) / kRowHeight);
        const int index = topRow + slot;
        return index < count ? index : -1;
    }
    if (mode == Mode::Apps) {
        const double cellW = (w - 2 * kPad) / kAppCols;
        const double bottom = contentY + kAppRows * kAppCellHeight;
        if (point.x < kPad || point.x >= w - kPad || point.y >= bottom)
            return -1;
        const int col = int((point.x - kPad) / cellW);
        const int row = int((point.y - contentY) / kAppCellHeight);
        if (col < 0 || col >= kAppCols || row < 0 || row >= kAppRows)
            return -1;
        const int index = (topRow + row) * kAppCols + col;
        return index < count ? index : -1;
    }
    if (mode == Mode::Emoji) {
        const double gridLeft = (w - kEmojiCols * kEmojiCell) / 2;
        const double gridY = contentY + 4;
        const double bottom = gridY + kEmojiRows * kEmojiCell;
        if (point.x < gridLeft || point.x >= gridLeft + kEmojiCols * kEmojiCell || point.y >= bottom)
            return -1;
        const int col = int((point.x - gridLeft) / kEmojiCell);
        const int row = int((point.y - gridY) / kEmojiCell);
        if (col < 0 || col >= kEmojiCols || row < 0 || row >= kEmojiRows)
            return -1;
        const int index = (topRow + row) * kEmojiCols + col;
        return index < count ? index : -1;
    }
    return -1;
}

bool SpotlightView::Private::handlePointerPress(const ui::PointerEvent &event)
{
    search->setFocus();
    if (event.button != ui::MouseButton::Left)
        return true;
    const double w = width();
    for (int i = 0; i < kNavCount; ++i) {
        if (navRect(i, w).contains(event.position)) {
            activateNav(i);
            search->setFocus();
            return true;
        }
    }
    const int index = indexAtPoint(event.position);
    if (index >= 0) {
        selected = index;
        armed.clear();
        activateSelected();
    }
    return true;
}

bool SpotlightView::Private::handleHoverMove(const ui::PointerEvent &event)
{
    const int index = indexAtPoint(event.position);
    if (index < 0 || index == selected)
        return false;
    selected = index;
    armed.clear();
    renderContent(false);
    return true;
}

bool SpotlightView::Private::handleScroll(const ui::ScrollEvent &event)
{
    const int count = int(results.size());
    if (count == 0)
        return true;
    const int step = event.deltaY > 0 ? 1 : (event.deltaY < 0 ? -1 : 0);
    if (step == 0)
        return true;
    if (mode == Mode::Apps || mode == Mode::Emoji)
        moveGrid(0, step);
    else
        moveSelection(step);
    return true;
}

void SpotlightView::Private::activateNav(int index)
{
    switch (index) {
    case 0:
        activateMode(mode == Mode::Apps ? Mode::Home : Mode::Apps, false);
        break;
    case 1:
        activateMode(mode == Mode::Actions ? Mode::Home : Mode::Actions, false);
        break;
    case 2: {
        if (mode != Mode::Home)
            activateMode(Mode::Home, false);
        if (spotlightFileQuery(search->text(), nullptr)) {
            search->setText({});
        } else {
            search->setText("file ");
            search->setCursorPosition(search->text().size());
        }
        break;
    }
    case 3:
        activateMode(mode == Mode::Clipboard ? Mode::Home : Mode::Clipboard, false);
        break;
    case 4:
        activateMode(mode == Mode::Emoji ? Mode::Home : Mode::Emoji, false);
        break;
    default:
        break;
    }
}

void SpotlightView::Private::activateSelected()
{
    const int count = int(results.size());
    if (selected < 0 || selected >= count)
        return;
    const SpotlightResult result = results[size_t(selected)];
    if (result.kind == SpotlightResult::Kind::Info)
        return;
    if (result.confirm && armed != result.payload) {
        armed = result.payload;
        renderContent(false);
        return;
    }
    armed.clear();
    if (view.onCloseRequested)
        view.onCloseRequested();
    runResult(result);
}

void SpotlightView::Private::runResult(const SpotlightResult &result)
{
    switch (result.kind) {
    case SpotlightResult::Kind::Application:
        launchApplication(result.payload);
        break;
    case SpotlightResult::Kind::Window: {
        try {
            const uint64_t id = std::stoull(result.payload);
            shell.taskWindows().activate(id);
        } catch (...) {
        }
        break;
    }
    case SpotlightResult::Kind::File:
        openPath(result.payload);
        break;
    case SpotlightResult::Kind::Calculator:
    case SpotlightResult::Kind::Conversion:
        copyText(result.payload);
        break;
    case SpotlightResult::Kind::Action:
        runAction(result.payload);
        break;
    case SpotlightResult::Kind::Web:
        shell.launcher().openUri("https://search.brave.com/search?q=" + spotlightUrlEncode(result.payload));
        break;
    case SpotlightResult::Kind::Clipboard:
        copyClipboardEntry(result.payload);
        break;
    case SpotlightResult::Kind::Emoji:
        pickEmoji(result.payload);
        break;
    case SpotlightResult::Kind::Info:
        break;
    }
}

void SpotlightView::Private::runAction(const std::string &action)
{
    if (action == "settings")
        shell.openSettings();
    else if (action == "caffeine") {
        shell.setCaffeine(!shell.caffeineEnabled());
        callService("org.cutefish.MenuBar", "/MenuBar", "org.cutefish.MenuBar", "refreshCaffeine");
    } else if (action == "screenshot")
        callService("org.cutefish.Screenshot", "/Screenshot", "org.cutefish.Screenshot", "startCaptureMode");
    else if (action == "launchpad")
        callService("org.cutefish.Launchpad", "/Launchpad", "org.cutefish.Launchpad", "toggle");
    else if (action == "lock")
        callService("org.freedesktop.ScreenSaver", "/ScreenSaver", "org.freedesktop.ScreenSaver", "Lock");
    else if (action == "suspend")
        callService("org.cutefish.Session", "/Session", "org.cutefish.Session", "suspend");
    else if (action == "logout")
        callService("org.cutefish.Session", "/Session", "org.cutefish.Session", "logout");
    else if (action == "reboot")
        callService("org.cutefish.Session", "/Session", "org.cutefish.Session", "reboot");
    else if (action == "shutdown")
        callService("org.cutefish.Session", "/Session", "org.cutefish.Session", "powerOff");
}

void SpotlightView::Private::launchApplication(const std::string &id)
{
    const DesktopEntryPtr entry = shell.applications().byId(id);
    if (!entry)
        return;
    if (entry->bundle && entry->exec.empty()) {
        ApplicationLauncher::openInFileManager(entry->path);
        return;
    }
    const std::vector<std::string> command = entry->command();
    if (command.empty())
        return;
    if (entry->terminal) {
        const char *script =
                "if command -v cutefish-terminal >/dev/null 2>&1; then exec cutefish-terminal -e \"$@\"; fi; "
                "for t in kitty alacritty foot wezterm ghostty konsole xterm; do "
                "command -v \"$t\" >/dev/null 2>&1 && exec \"$t\" -e \"$@\"; done; exit 127";
        std::vector<std::string> argv {"/bin/sh", "-c", script, "sh"};
        argv.insert(argv.end(), command.begin(), command.end());
        shell.launcher().launchCommand(argv, entry->workingDirectory, entry->id);
        return;
    }
    shell.launcher().launch(*entry);
}

void SpotlightView::Private::openPath(const std::string &path)
{
    if (path.empty())
        return;
    std::error_code error;
    if (std::filesystem::is_directory(path, error))
        ApplicationLauncher::openInFileManager(path);
    else
        shell.launcher().openUri(spotlightFileUrl(path));
}

void SpotlightView::Private::copyText(const std::string &text)
{
    if (text.empty())
        return;
    // Through the shell's clipboard history: it owns the seat's selection and
    // records the copied text, while the embedded toolkit cannot set one.
    if (clipboard)
        clipboard->copyText(text);
    else
        ui::Clipboard::setText(text);
}

void SpotlightView::Private::copyClipboardEntry(const std::string &id)
{
    if (id.empty() || !clipboard)
        return;
    // By key: the picker's search can leave another filter on its model, so a
    // row would point at a different entry (or none).
    clipboard->copyKey(id);
}

void SpotlightView::Private::pickEmoji(const std::string &emoji)
{
    if (emoji.empty())
        return;
    emojiRecent.erase(std::remove(emojiRecent.begin(), emojiRecent.end(), emoji), emojiRecent.end());
    emojiRecent.insert(emojiRecent.begin(), emoji);
    if (emojiRecent.size() > 24)
        emojiRecent.resize(24);
    copyText(emoji);
}

SpotlightView::SpotlightView(Shell &shell, ClipboardHistory *clipboard)
    : d(std::make_unique<Private>(*this, shell, clipboard))
{
}

SpotlightView::~SpotlightView() = default;

void SpotlightView::resetForOpen(Mode mode)
{
    d->activateMode(mode, true);
    focusSearch();
}

void SpotlightView::setMode(Mode mode)
{
    d->activateMode(mode, false);
    focusSearch();
}

SpotlightView::Mode SpotlightView::mode() const
{
    return d->mode;
}

int SpotlightView::desiredHeight() const
{
    if (d->mode == Mode::Apps)
        return int(kHeaderHeight + kAppRows * kAppCellHeight + (d->footerVisible() ? kFooterHeight : 0) + 8);
    if (d->mode == Mode::Emoji)
        return int(kHeaderHeight + kEmojiRows * kEmojiCell + kFooterHeight + 8);
    const int count = int(d->results.size());
    if (count == 0) {
        if (d->mode == Mode::Home)
            return kHeaderHeight;
        return int(kHeaderHeight + kRowHeight + kFooterHeight + 8);
    }
    return int(kHeaderHeight + std::min(count, d->maxListRows()) * kRowHeight + kFooterHeight + 8);
}

void SpotlightView::focusSearch()
{
    if (d->search)
        d->search->setFocus();
}

bool SpotlightView::acceptsPointer() const
{
    return true;
}

void SpotlightView::layout()
{
    const double w = geometry().width;
    const double h = geometry().height;
    if (w <= 0 || h <= 0)
        return;

    const ui::RectF pill = d->searchPillRect(w);
    d->search->setGeometry({pill.x + 38, pill.y + 2, std::max(40.0, pill.width - 48), pill.height - 4});
    d->searchIcon->setGeometry({pill.x + 14, pill.y + (pill.height - 18) / 2, 18, 18});

    for (int i = 0; i < kNavCount; ++i) {
        const ui::RectF button = d->navRect(i, w);
        const ui::RectF iconRect {button.x + (kNavButton - 18) / 2, button.y + (kNavButton - 18) / 2, 18, 18};
        if (d->nav[i].glyph)
            d->nav[i].glyph->setGeometry(iconRect);
        if (d->nav[i].theme)
            d->nav[i].theme->setGeometry(iconRect);
    }

    const double contentY = kHeaderHeight + 4;
    const double footerHeight = d->footerVisible() ? kFooterHeight : 0;
    const double contentBottom = h - footerHeight - 8;

    // Result rows.
    for (int slot = 0; slot < kListRows; ++slot) {
        auto &row = d->rows[size_t(slot)];
        const double rowY = contentY + slot * kRowHeight;
        row.icon->setGeometry({20 + (32 - 30) / 2, rowY + (kRowHeight - 30) / 2, 30, 30});
        row.glyph->setGeometry({20 + (32 - 22) / 2, rowY + (kRowHeight - 22) / 2, 22, 22});
        row.preview->setGeometry({20 + (32 - 30) / 2, rowY + (kRowHeight - 30) / 2, 30, 30});
        const double textLeft = kPad + 8 + 32 + 12;
        const double textWidth = std::max(40.0, w - textLeft - 16);
        row.title->setGeometry({textLeft, rowY + 6, textWidth, 22});
        row.subtitle->setGeometry({textLeft, rowY + 27, textWidth, 18});
    }

    // Applications grid.
    const double appCellW = (w - 2 * kPad) / kAppCols;
    for (int slot = 0; slot < kAppCols * kAppRows; ++slot) {
        auto &cell = d->appCells[size_t(slot)];
        const int col = slot % kAppCols;
        const int row = slot / kAppCols;
        const double x = kPad + col * appCellW;
        const double y = contentY + row * kAppCellHeight;
        cell.icon->setGeometry({x + (appCellW - 44) / 2, y + 8, 44, 44});
        cell.label->setGeometry({x + 4, y + 56, std::max(20.0, appCellW - 8), 22});
    }

    // Emoji grid.
    const double emojiGridLeft = (w - kEmojiCols * kEmojiCell) / 2;
    const double emojiGridY = contentY + 4;
    for (int slot = 0; slot < kEmojiCols * kEmojiRows; ++slot) {
        ui::Label *cell = d->emojiCells[size_t(slot)];
        const int col = slot % kEmojiCols;
        const int row = slot / kEmojiCols;
        cell->setGeometry({emojiGridLeft + col * kEmojiCell, emojiGridY + row * kEmojiCell, kEmojiCell,
                           kEmojiCell});
    }

    d->emptyLabel->setGeometry({kPad, contentY, std::max(20.0, w - 2 * kPad),
                                std::max(20.0, contentBottom - contentY)});
    d->footerLabel->setGeometry({kPad + 8, h - footerHeight - 4, std::max(20.0, w - 2 * kPad - 16), 24});
}

void SpotlightView::paint(ui::Painter &painter)
{
    if (onPainted)
        onPainted();
    const double w = geometry().width;
    const double h = geometry().height;
    if (w <= 0 || h <= 0)
        return;

    painter.drawRoundedRect(ui::RectF {0, 0, w, h}, {kCardRadius, 0, ui::themeCorners()},
                            ui::Color {0, 0, 0, 0}, 1, d->borderColor);

    const ui::RectF pill = d->searchPillRect(w);
    painter.drawRoundedRect(pill, {16, 0, ui::themeCorners()}, d->searchFill);
    if (d->search->hasFocus())
        painter.strokeRoundedRect(pill, 16, d->highlightColor.withAlpha(0.75), 1, ui::themeCorners());

    for (int i = 0; i < kNavCount; ++i) {
        const ui::RectF button = d->navRect(i, w);
        painter.fillEllipse(button, d->navActive(i) ? d->navActiveFill : d->navFill);
        if (i == 3) {
            // Clipboard: a board with its clip and two text lines.
            const ui::Color ink = d->navActive(3) ? d->selectedTextColor : d->textColor.withAlpha(0.82);
            const double x = button.x + (kNavButton - 18) / 2;
            const double y = button.y + (kNavButton - 18) / 2;
            painter.drawRoundedRect({x + 3, y + 4, 12, 12.5}, {2.4, 0, ui::Corners::Circular},
                                    ui::Color {0, 0, 0, 0}, 1.5, ink);
            painter.fillRoundedRect({x + 5.6, y + 1.8, 6.8, 4.2}, 1.8, ink);
            painter.fillRoundedRect({x + 5.6, y + 9, 6.8, 1.4}, 0.7, ink);
            painter.fillRoundedRect({x + 5.6, y + 12, 4.4, 1.4}, 0.7, ink);
        }
    }

    const int slot = d->selectedSlot();
    if (slot >= 0 && d->selected >= 0 && d->selected < int(d->results.size())) {
        const SpotlightResult &selectedResult = d->results[size_t(d->selected)];
        const bool armedNow = selectedResult.confirm && !d->armed.empty() && d->armed == selectedResult.payload;
        const ui::Color fill = armedNow ? ui::Color::rgb(0xFF453A) : d->highlightColor;
        if (d->mode == Mode::Home || d->mode == Mode::Actions || d->mode == Mode::Clipboard) {
            const double y = kHeaderHeight + 4 + slot * kRowHeight;
            painter.drawRoundedRect({8, y + 1, w - 16, kRowHeight - 2}, {14, 0, ui::themeCorners()}, fill);
        } else if (d->mode == Mode::Apps) {
            const double cellW = (w - 2 * kPad) / kAppCols;
            const int col = slot % kAppCols;
            const int row = slot / kAppCols;
            const double x = kPad + col * cellW;
            const double y = kHeaderHeight + 4 + row * kAppCellHeight;
            painter.drawRoundedRect({x + 4, y + 4, cellW - 8, kAppCellHeight - 8},
                                    {14, 0, ui::themeCorners()}, fill);
        } else if (d->mode == Mode::Emoji) {
            const double gridLeft = (w - kEmojiCols * kEmojiCell) / 2;
            const double gridY = kHeaderHeight + 8;
            const int col = slot % kEmojiCols;
            const int row = slot / kEmojiCols;
            painter.drawRoundedRect({gridLeft + col * kEmojiCell + 3, gridY + row * kEmojiCell + 3,
                                     kEmojiCell - 6, kEmojiCell - 6},
                                    {14, 0, ui::themeCorners()}, fill);
        }
    }
}

void SpotlightView::pointerPress(const ui::PointerEvent &event)
{
    d->handlePointerPress(event);
}

void SpotlightView::hoverMove(const ui::PointerEvent &event)
{
    d->handleHoverMove(event);
}

bool SpotlightView::scroll(const ui::ScrollEvent &event)
{
    return d->handleScroll(event);
}

} // namespace cutefish::shell
