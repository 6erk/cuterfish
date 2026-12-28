// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "base/dbus.h"
#include "base/i18n.h"
#include "base/paths.h"
#include "base/settings.h"
#include "cutefish/appearance/appearance.h"
#include "ui/check_box.h"
#include "ui/layout.h"
#include "ui/segmented_control.h"
#include "ui/switch.h"
#include "widgets/card.h"
#include "widgets/listrow.h"
#include "widgets/metrics.h"
#include "widgets/rowcombobox.h"
#include "widgets/rowicon.h"
#include "widgets/sections.h"
#include "widgets/sliderrow.h"
#include "window/page.h"
#include "window/pagelist.h"
#include "window/settingswindow.h"

using namespace cutefish::base;
using namespace cutefish::ui;
using cutefish::appearance::Appearance;
using cutefish::i18n::tr;

namespace settings {

namespace {

// Which controls the menu bar shows, whether it has a background, its look
// (size, hover magnification, glass tint and floating or docked style) and
// its profile picture: read from the shell's file, changed through the menu
// bar, which owns that file.
class MenuBarSettings
{
public:
    // The names org.cutefish.MenuBar takes.
    static constexpr const char* kWiFi = "wifi";
    static constexpr const char* kBattery = "battery";
    static constexpr const char* kSound = "sound";
    static constexpr const char* kBluetooth = "bluetooth";
    static constexpr const char* kCaffeine = "caffeine";
    static constexpr const char* kScreenshot = "screenshot";
    static constexpr const char* kTiling = "tiling";

    static constexpr int kMinHeight = 24;
    static constexpr int kMaxHeight = 48;
    static constexpr int kDefaultHeight = 32;
    static constexpr int kLargestMagnified = 32;

    MenuBarSettings()
        : m_menuBar(dbus::Connection::session(), "org.cutefish.MenuBar", "/MenuBar", "org.cutefish.MenuBar")
    {
        const Settings shell(paths::cutefishConfig("shell"));
        m_wifi = shell.boolValue("MenuBar/ShowWiFi", true);
        m_battery = shell.boolValue("MenuBar/ShowBattery", true);
        m_sound = shell.boolValue("MenuBar/ShowSound", true);
        m_bluetooth = shell.boolValue("MenuBar/ShowBluetooth", false);
        m_background = shell.boolValue("MenuBar/ShowBackground", false);
        m_glassBackground = shell.boolValue("MenuBar/GlassBackground", true);
        m_height = int(std::clamp<int64_t>(shell.intValue("MenuBar/Height", kDefaultHeight), kMinHeight, kMaxHeight));
        m_magnifiedIconSize = int(
                std::clamp<int64_t>(shell.intValue("MenuBar/MagnifiedIconSize", 0), 0, kLargestMagnified));
        m_glassTint = std::clamp(shell.doubleValue("MenuBar/GlassTint", 0.5), 0.0, 1.0);
        m_style = shell.intValue("MenuBar/Style", 0) == 1 ? 1 : 0;
        m_caffeine = shell.boolValue("MenuBar/ShowCaffeine", true);
        m_screenshot = shell.boolValue("MenuBar/ShowScreenshot", true);
        m_tiling = shell.boolValue("MenuBar/ShowTiling", true);
        m_avatar = shell.stringValue("MenuBar/Avatar", "profile");
    }

    bool isControlShown(const std::string& control) const
    {
        if (control == kWiFi)
            return m_wifi;
        if (control == kBattery)
            return m_battery;
        if (control == kSound)
            return m_sound;
        if (control == kBluetooth)
            return m_bluetooth;
        if (control == kCaffeine)
            return m_caffeine;
        if (control == kScreenshot)
            return m_screenshot;
        if (control == kTiling)
            return m_tiling;
        return false;
    }

    void setControlShown(const std::string& control, bool shown)
    {
        bool* value = control == kWiFi         ? &m_wifi
                      : control == kBattery    ? &m_battery
                      : control == kSound      ? &m_sound
                      : control == kBluetooth  ? &m_bluetooth
                      : control == kCaffeine   ? &m_caffeine
                      : control == kScreenshot ? &m_screenshot
                      : control == kTiling     ? &m_tiling
                                               : nullptr;
        if (!value || *value == shown)
            return;
        m_menuBar.send("setControlShown", control, shown);
        *value = shown;
        // The menu bar has no Tiling switch over D-Bus yet: keep the key
        // here, merged into the file the shell owns, so the choice stays.
        if (control == kTiling) {
            Settings shell(paths::cutefishConfig("shell"));
            shell.setValue("MenuBar/ShowTiling", shown);
            shell.sync();
        }
    }

    bool isBackgroundShown() const { return m_background; }
    void setBackgroundShown(bool shown)
    {
        if (m_background == shown)
            return;
        m_menuBar.send("setBackgroundShown", shown);
        m_background = shown;
    }

    // MenuBar/GlassBackground: off is the classic solid bar, without glass.
    bool isGlassBackgroundShown() const { return m_glassBackground; }
    void setGlassBackgroundShown(bool shown)
    {
        if (m_glassBackground == shown)
            return;
        m_menuBar.send("setGlassBackgroundShown", shown);
        m_glassBackground = shown;
    }

    int height() const { return m_height; }
    void setHeight(int height)
    {
        height = std::clamp(height, kMinHeight, kMaxHeight);
        if (height == m_height)
            return;
        m_menuBar.send("setHeight", int32_t(height));
        m_height = height;
    }

    int magnifiedIconSize() const { return m_magnifiedIconSize; }
    void setMagnifiedIconSize(int size)
    {
        size = std::clamp(size, 0, kLargestMagnified);
        if (size == m_magnifiedIconSize)
            return;
        m_menuBar.send("setMagnifiedIconSize", int32_t(size));
        m_magnifiedIconSize = size;
    }

    double glassTint() const { return m_glassTint; }
    void setGlassTint(double tint)
    {
        tint = std::clamp(tint, 0.0, 1.0);
        if (tint == m_glassTint)
            return;
        m_menuBar.send("setGlassTint", tint);
        m_glassTint = tint;
    }

    // 0 floating, 1 docked.
    int style() const { return m_style; }
    void setStyle(int style)
    {
        style = style == 1 ? 1 : 0;
        if (style == m_style)
            return;
        m_menuBar.send("setStyle", int32_t(style));
        m_style = style;
    }

    // MenuBar/Avatar: what the menu bar's profile picture shows.
    int avatarIndex() const
    {
        if (m_avatar == "distro")
            return 1;
        if (m_avatar == "cutefish")
            return 2;
        return 0;
    }
    void setAvatar(int index)
    {
        static constexpr const char* names[] = {"profile", "distro", "cutefish"};
        const std::string name = names[index >= 0 && index < 3 ? index : 0];
        if (m_avatar == name)
            return;
        m_menuBar.send("setAvatar", name);
        m_avatar = name;
    }

private:
    dbus::Proxy m_menuBar;
    bool m_wifi = true;
    bool m_battery = true;
    bool m_sound = true;
    bool m_bluetooth = false;
    bool m_background = false;
    bool m_glassBackground = true;
    int m_height = kDefaultHeight;
    int m_magnifiedIconSize = 0;
    double m_glassTint = 0.5;
    int m_style = 0;
    bool m_caffeine = true;
    bool m_screenshot = true;
    bool m_tiling = true;
    std::string m_avatar = "profile";
};

// The magnification slider: off at its left end, then the magnified sizes;
// below kMagnificationOn a drag is off, from there up it is at least the
// smallest size. Same behaviour as the dock's slider.
constexpr int kMagnificationOff = 24;
constexpr int kMagnificationOn = 26;
constexpr int kSmallestMagnified = 28;
constexpr int kLargestMagnified = 32;

double magnificationValue(int size)
{
    return size <= 0 ? kMagnificationOff : size;
}

// Rows below the sliders, near their height so the card keeps one rhythm.
constexpr double kTallRowHeight = 64;
constexpr double kSegmentPadding = 8;

// A segmented control over the right half of the row, as the dock's page has.
class SegmentedRow : public ListRow
{
public:
    SegmentedRow(std::string text, std::vector<std::string> items)
        : ListRow(std::move(text))
    {
        setInteractive(false);
        setMinimumRowHeight(kTallRowHeight);
        m_control = addChild<SegmentedControl>(std::move(items));
        m_control->setContentHeight(32);
    }

    SegmentedControl* control() const { return m_control; }

    double heightForWidth(double width) const override
    {
        const double content = contentWidth(width);
        if (isStacked(content))
            return labelRowHeight(content, metrics::rowHeight) + m_control->sizeHint().height
                   + metrics::cardVerticalPadding;
        return labelRowHeight(content - inlineWidth(content) - metrics::rowSpacing, kTallRowHeight);
    }

protected:
    void layout() override
    {
        const double content = contentWidth(geometry().width);
        const bool stacked = isStacked(content);
        const double width = stacked ? content : inlineWidth(content);
        LayoutHints hints = label()->layoutHints();
        hints.margins.right = stacked ? 0 : width + metrics::rowSpacing;
        if (!(hints.margins == label()->layoutHints().margins))
            label()->setLayoutHints(hints);
        if (stacked != m_stacked) {
            m_stacked = stacked;
            setMinimumRowHeight(stacked ? metrics::rowHeight : kTallRowHeight);
        }
        ListRow::layout();

        const double height = m_control->sizeHint().height;
        const double row = rowHeight();
        const double x = metrics::cardHorizontalPadding + content - width;
        const double y = stacked ? row : std::round((row - height) / 2);
        m_control->setGeometry({x, y, width, height});
    }

private:
    static double contentWidth(double width) { return std::max(0.0, width - 2 * metrics::cardHorizontalPadding); }
    static double inlineWidth(double content) { return std::round(content / 2); }

    bool isStacked(double content) const
    {
        double widest = 0;
        for (size_t i = 0; i < m_control->count(); ++i)
            widest = std::max(widest, m_control->implicitItemWidth(i));
        return m_control->count() * (widest + 2 * kSegmentPadding) + 2 * m_control->padding() > inlineWidth(content);
    }

    double labelRowHeight(double labelWidth, double minimum) const
    {
        return std::max(minimum, label()->heightForWidth(std::max(0.0, labelWidth)) + metrics::cardVerticalPadding);
    }

    SegmentedControl* m_control;
    bool m_stacked = false;
};

// A check box, the control's tile and its name; a click anywhere on the row
// turns the control on or off.
class ControlRow : public ListRow
{
public:
    ControlRow(std::string text, std::string glyph, Color tint)
        : ListRow(std::move(text))
    {
        RowLayout* leading = setLeading<RowLayout>();
        leading->setSpacing(12);
        m_checkBox = leading->addChild<CheckBox>();
        m_checkBox->setName("menubar:check");
        m_checkBox->setPadding({});
        m_checkBox->onToggled = [this](bool checked) {
            if (onToggled)
                onToggled(checked);
        };
        m_icon = leading->addChild<RowIcon>(std::move(glyph), tint);
        onClicked = [this] {
            m_checkBox->setChecked(!m_checkBox->isChecked());
            if (onToggled)
                onToggled(m_checkBox->isChecked());
        };
    }

    void setChecked(bool checked) { m_checkBox->setChecked(checked); }

    std::function<void(bool checked)> onToggled;

protected:
    void enabledChanged() override
    {
        m_icon->setOpacity(isEnabled() ? 1 : 0.4);
        ListRow::enabledChanged();
    }

private:
    CheckBox* m_checkBox;
    RowIcon* m_icon;
};

class MenuBarPage : public Page
{
public:
    explicit MenuBarPage(SettingsWindow& window)
        : Page(window, tr("Menu Bar"))
    {
        // The same four look controls as the dock: Size, Magnification, Glass
        // effect and Style, applied to the bar itself.
        Section* look = content()->addChild<Section>(tr("Menu Bar"));
        Card* sliders = look->addChild<Card>(Card::Style::List);

        SliderRow* size = sliders->addChild<SliderRow>(tr("Size"));
        size->setName("menubar:size");
        size->setCaptions(tr("Small"), tr("Large"));
        size->setRange(MenuBarSettings::kMinHeight, MenuBarSettings::kMaxHeight);
        size->setStepSize(1);
        size->setValue(m_settings.height());
        size->onMoved = [this, size](double value) {
            m_settings.setHeight(int(std::round(value)));
            size->setValue(m_settings.height());
        };

        SliderRow* magnification = sliders->addChild<SliderRow>(tr("Magnification"));
        magnification->setName("menubar:magnification");
        magnification->setCaptions(tr("Off"), tr("Large"));
        magnification->setRange(kMagnificationOff, kLargestMagnified);
        magnification->setStepSize(1);
        magnification->setValue(magnificationValue(m_settings.magnifiedIconSize()));
        magnification->onMoved = [this, magnification](double value) {
            const int position = int(std::round(value));
            m_settings.setMagnifiedIconSize(position < kMagnificationOn ? 0 : std::max(kSmallestMagnified, position));
            magnification->setValue(magnificationValue(m_settings.magnifiedIconSize()));
        };

        SliderRow* glass = sliders->addChild<SliderRow>(tr("Glass effect"));
        glass->setName("menubar:glass");
        glass->setCaptions(tr("More clear"), tr("More tinted"));
        glass->setRange(0, 1);
        glass->setValue(m_settings.glassTint());
        glass->onMoved = [this, glass](double value) {
            m_settings.setGlassTint(value);
            glass->setValue(m_settings.glassTint());
        };
        m_glass = glass;
        m_subscription = m_appearance.changed.connect([this] { updateGlass(); });
        updateGlass();

        SegmentedRow* style = sliders->addChild<SegmentedRow>(
                tr("Style"), std::vector<std::string>{tr("Floating"), tr("Docked")});
        SegmentedControl* barStyle = style->control();
        barStyle->setName("menubar:style");
        barStyle->setCurrentIndex(m_settings.style());
        barStyle->onCurrentChanged = [this](int index) { m_settings.setStyle(index); };

        Card* appearance = content()->addChild<Card>(Card::Style::List);
        SwitchRow* glassBackground = appearance->addChild<SwitchRow>(tr("Glass background"));
        glassBackground->setName("menubar:glassBackground");
        glassBackground->control()->setName("menubar:glassBackgroundSwitch");
        glassBackground->setChecked(m_settings.isGlassBackgroundShown());
        glassBackground->onToggled = [this, glass](bool checked) {
            m_settings.setGlassBackgroundShown(checked);
            updateGlass();
            glass->setValue(m_settings.glassTint());
        };

        SwitchRow* background = appearance->addChild<SwitchRow>(tr("Show menu bar background"));
        background->setName("menubar:background");
        background->control()->setName("menubar:backgroundSwitch");
        background->setChecked(m_settings.isBackgroundShown());
        background->onToggled = [this](bool checked) { m_settings.setBackgroundShown(checked); };
        m_backgroundSwitch = background;
        m_styleControl = barStyle;
        // Now that all three controls exist, reflect a stored "Glass background
        // off" (or reduced transparency) in their enabled state at once.
        updateGlass();

        ComboRow* avatar = appearance->addChild<ComboRow>(tr("Profile picture"));
        avatar->setName("menubar:avatar");
        RowComboBox* avatarBox = avatar->control();
        avatarBox->setName("menubar:avatarBox");
        avatarBox->setItems(std::vector<std::string>{tr("Profile Picture"), tr("Distro Logo"), tr("Cutefish Logo")});
        avatarBox->setCurrentIndex(m_settings.avatarIndex());
        avatarBox->onActivated = [this](int index) { m_settings.setAvatar(index); };

        Section* controls = content()->addChild<Section>(tr("Menu Bar Controls"));
        Card* list = controls->addChild<Card>(Card::Style::List);
        addControl(window, list, MenuBarSettings::kWiFi, "wlan");
        addControl(window, list, MenuBarSettings::kBluetooth, "bluetooth");
        addControl(window, list, MenuBarSettings::kBattery, "battery");
        addControl(window, list, MenuBarSettings::kSound, "sound");
        addControl(list, MenuBarSettings::kCaffeine, tr("Caffeine"), "caffeine.svg", Color::rgb(0xFF9F0A));
        addControl(list, MenuBarSettings::kTiling, tr("Tiling"), "tiling.svg", Color::rgb(0x2EBC6B));
        addControl(list, MenuBarSettings::kScreenshot, tr("Screenshot"), "screenshot.svg", Color::rgb(0x5E5CE6));

    }

private:
    void updateGlass()
    {
        // With the glass background off the bar is the classic solid bar: the
        // glass tint, the blurred fill and the floating/docked style have no
        // effect, so they are greyed out.
        const bool glass = m_settings.isGlassBackgroundShown() && !m_appearance.reduceTransparency();
        m_glass->setEnabled(glass);
        if (m_backgroundSwitch)
            m_backgroundSwitch->setEnabled(m_settings.isGlassBackgroundShown());
        if (m_styleControl)
            m_styleControl->setEnabled(m_settings.isGlassBackgroundShown());
    }

    ControlRow* addControl(Card* list, const char* control, std::string text, std::string glyph, Color tint)
    {
        ControlRow* row = list->addChild<ControlRow>(std::move(text), std::move(glyph), tint);
        row->setName(std::string("menubar:") + control);
        row->setChecked(m_settings.isControlShown(control));
        row->onToggled = [this, control](bool checked) { m_settings.setControlShown(control, checked); };
        return row;
    }

    void addControl(SettingsWindow& window, Card* list, const char* control, const std::string& pageId)
    {
        const PageInfo* page = findPage(pageId);
        if (!page)
            return;
        ControlRow* row = addControl(list, control, tr(page->title.c_str()), page->icon, page->iconColor);
        if (!page->watchAvailability)
            return;
        row->setEnabled(page->initiallyAvailable);
        m_watches.push_back(page->watchAvailability(window, [row](bool available) { row->setEnabled(available); }));
    }

    MenuBarSettings m_settings;
    Appearance m_appearance;
    cutefish::base::Subscription m_subscription;
    SliderRow* m_glass = nullptr;
    SwitchRow* m_backgroundSwitch = nullptr;
    SegmentedControl* m_styleControl = nullptr;
    std::vector<std::unique_ptr<AvailabilityWatch>> m_watches;
};

} // namespace

static const PageRegistration registration("menubar", [](SettingsWindow& window) -> std::unique_ptr<Page> {
    return std::make_unique<MenuBarPage>(window);
});

} // namespace settings
