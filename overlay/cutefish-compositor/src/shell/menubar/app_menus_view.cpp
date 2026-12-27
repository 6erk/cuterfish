// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/menubar/app_menus_view.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <optional>
#include <string>

#include <pwd.h>
#include <unistd.h>

#include "core/main_loop.h"
#include "cutefish/accounts/account_picture.h"
#include "cutefish/accounts/user_account.h"
#include "shell/shell.h"
#include "shell/shell_data.h"
#include "shell/menubar/bar_item.h"
#include "shell/menubar/menu_bar.h"
#include "ui/image_view.h"
#include "ui/menu.h"
#include "ui/painter.h"
#include "ui/window.h"

namespace cutefish::shell {

namespace {

// The distro's own mark for the menu bar profile spot; the id comes from the
// same file every distro writes.
std::string distroId()
{
    std::ifstream file("/etc/os-release");
    std::string id;
    std::string likes;
    std::string line;
    while (std::getline(file, line)) {
        const auto value = [&line](const std::string &key) -> std::string {
            if (!line.starts_with(key))
                return {};
            std::string text = line.substr(key.size());
            if (!text.empty() && text.front() == '=')
                text.erase(0, 1);
            if (!text.empty() && (text.front() == '"' || text.front() == '\''))
                text.erase(0, 1);
            if (!text.empty() && (text.back() == '"' || text.back() == '\''))
                text.pop_back();
            std::transform(text.begin(), text.end(), text.begin(),
                           [](unsigned char c) { return char(std::tolower(c)); });
            return text;
        };
        if (line.starts_with("ID="))
            id = value("ID");
        else if (line.starts_with("ID_LIKE="))
            likes = value("ID_LIKE");
    }
    return id + " " + likes;
}

std::string firstExistingFile(std::initializer_list<std::string> files)
{
    for (const std::string &file : files) {
        if (!file.empty() && std::filesystem::exists(file))
            return file;
    }
    return {};
}

// Empty for a distro without a mark here: the account picture then shows.
std::string distroLogoFile()
{
    const std::string id = distroId();
    if (id.find("cachy") != std::string::npos)
        return firstExistingFile({shellDataFile("menubar/avatar-cachyos.svg"), "/usr/share/icons/cachyos.svg",
                                  "/usr/share/icons/hicolor/scalable/apps/distributor-logo-cachyos.svg"});
    if (id.find("arch") != std::string::npos)
        return firstExistingFile({shellDataFile("menubar/avatar-arch.svg"), "/usr/share/pixmaps/archlinux-logo.svg",
                                  "/usr/share/icons/hicolor/scalable/apps/distributor-logo-archlinux.svg"});
    return {};
}

std::string cutefishLogoFile()
{
    return firstExistingFile({shellDataFile("menubar/avatar-cutefish.svg"),
                              "/usr/share/cutefish-settings/images/logo.svg"});
}

} // namespace

class AppMenusView::Entry final : public BarItem
{
public:
    Entry(BarContext *bar, const AppMenusModel::Row &row)
        : BarItem(bar)
        , m_row(row)
    {
        if (row.kind == AppMenusModel::Kind::User) {
            setInsets(BarContext::kEdgeMargin - (BarContext::kItemGap - BarContext::kHighlightGap) / 2,
                      BarContext::kHighlightGap / 2);
            setGlyphWidth(BarContext::kIconSize);
            m_shadowDisc = addChild<Disc>();
            m_shadowDisc->setColor(ui::Color {0, 0, 0, 64});
            m_disc = addChild<Disc>();
            m_avatar = addChild<ui::ImageView>();
            m_avatar->setFillMode(ui::ImageView::FillMode::Stretch);
            m_avatar->setMipmap(true);
            m_avatar->setCornerRadius(BarContext::kIconSize / 2);
            m_avatar->setRendering(ui::ImageView::Rendering::MaskedLayer);
            m_avatar->onStatusChanged = [this](ui::ImageView::Status status) {
                m_disc->setVisible(m_logo && m_logo->isVisible() ? false : status != ui::ImageView::Status::Ready);
            };
            m_logo = addChild<BarIcon>();
            m_logo->setVisible(false);
        } else {
            setInsets(BarContext::kHighlightGap / 2, BarContext::kHighlightGap / 2);
            m_label = addChild<BarLabel>();
            m_label->setText(row.title);
        }
        updateLook();
    }

    const AppMenusModel::Row &row() const { return m_row; }

    double preferredWidth() const
    {
        if (m_avatar) {
            const double avatar = m_logo && m_logo->isVisible() ? avatarWidth() : BarContext::kIconSize;
            return BarContext::kItemGap / 2 + BarContext::kEdgeMargin + avatar + BarContext::kSmallSpacing * 2;
        }
        return BarContext::kItemGap + m_label->sizeHint().width + BarContext::kSmallSpacing * 2;
    }

    void setAvatar(const std::string &file, ui::Color color)
    {
        if (!m_avatar)
            return;
        m_disc->setColor(color);
        m_avatar->setSource(file);
        applyAvatar();
    }

    // The profile picture, the distro's mark or the Cutefish mark.
    void setAvatarStyle(MenuBar::Avatar style)
    {
        if (!m_avatar)
            return;
        m_avatarStyle = style;
        applyAvatar();
    }

    void updateLook()
    {
        if (m_label) {
            if (m_row.kind == AppMenusModel::Kind::Application)
                m_label->setWeight(bar()->lightContents() ? 600 : 500);
            m_label->setTextColor(bar()->menuTextColor());
            m_label->setDropShadow(true);
        }
        if (m_logo) {
            m_logo->setColor(bar()->textColor());
            m_logo->setDropShadow(true);
        }
        barChanged();
    }

protected:
    void layout() override
    {
        if (m_avatar) {
            const ui::RectF disc = centred({BarContext::kIconSize, BarContext::kIconSize});
            const ui::RectF shadow = centred({BarContext::kIconSize + 2, BarContext::kIconSize + 2});
            m_shadowDisc->setGeometry({shadow.x, shadow.y + 1, shadow.width, shadow.height});
            m_disc->setGeometry(disc);
            m_avatar->setGeometry(disc);
            if (m_logo)
                m_logo->setGeometry(centred(avatarSize()));
        }
        if (m_label)
            m_label->setGeometry(centred(m_label->sizeHint()));
    }

private:
    ui::SizeF avatarSize() const
    {
        return m_avatarStyle == MenuBar::Avatar::Cutefish ? ui::SizeF {28, 13} : ui::SizeF {18, 18};
    }

    double avatarWidth() const { return avatarSize().width; }

    void applyAvatar()
    {
        if (!m_avatar || !m_logo)
            return;
        std::string logo;
        if (m_avatarStyle == MenuBar::Avatar::Distro)
            logo = distroLogoFile();
        else if (m_avatarStyle == MenuBar::Avatar::Cutefish)
            logo = cutefishLogoFile();
        const bool showLogo = !logo.empty();
        if (showLogo) {
            m_logo->setSource(logo, true);
            m_logo->setColor(bar()->textColor());
            m_logo->setDropShadow(true);
        }
        m_logo->setVisible(showLogo);
        m_avatar->setVisible(!showLogo);
        m_disc->setVisible(!showLogo && m_avatar->status() != ui::ImageView::Status::Ready);
        m_shadowDisc->setVisible(!showLogo);
        requestLayout();
    }
    class Disc final : public ui::View
    {
    public:
        void setColor(ui::Color color)
        {
            if (color == m_color)
                return;
            m_color = color;
            requestPaint();
        }

    protected:
        void paint(ui::Painter &painter) override { painter.fillEllipse(localRect(), m_color); }

    private:
        ui::Color m_color;
    };

    const AppMenusModel::Row m_row;
    BarLabel *m_label = nullptr;
    Disc *m_shadowDisc = nullptr;
    Disc *m_disc = nullptr;
    ui::ImageView *m_avatar = nullptr;
    BarIcon *m_logo = nullptr;
    MenuBar::Avatar m_avatarStyle = MenuBar::Avatar::Profile;
};

AppMenusView::AppMenusView(Shell *shell, MenuBarAppMenusHost host)
    : m_host(std::move(host))
{
    setName("app-menus-view");
    MenuBar *menuBar = m_host.menuBar;
    m_model = std::make_unique<AppMenusModel>(shell, menuBar ? &menuBar->appMenuRegistrar() : nullptr,
                                              menuBar ? &menuBar->powerActions() : nullptr);

    m_subscriptions.push_back(m_model->switched.connect([this] {
        endFlash();
        if (m_currentIndex > 0)
            close();
    }));
    m_subscriptions.push_back(m_model->rowsChanged.connect([this] { rebuildEntries(); }));
    m_subscriptions.push_back(
            m_model->activationRequested.connect([this](size_t row) { open(int(row), true); }));
    m_subscriptions.push_back(m_model->menuClosed.connect([this] { onMenuClosed(); }));
    m_subscriptions.push_back(m_model->keyActivated.connect([this](size_t row) { flash(row); }));
    m_subscriptions.push_back(m_model->keyReleased.connect([this] { endFlash(); }));
    if (menuBar) {
        m_subscriptions.push_back(menuBar->avatarChanged.connect([this] {
            updateAvatarStyle();
            requestLayout();
        }));
    }

    if (const passwd *entry = getpwuid(getuid()))
        m_userColor = ui::Color::rgb(accounts::pictureColor(entry->pw_name));
    setUserIcon({});
    if (shell->bus()) {
        if (base::dbus::Connection *system = base::dbus::Connection::system(core::mainLoop())) {
            m_account = std::make_unique<accounts::UserAccount>(system);
            m_subscriptions.push_back(m_account->changed.connect([this] { setUserIcon(m_account->iconFileName()); }));
            setUserIcon(m_account->iconFileName());
        }
    }
    rebuildEntries();
}

AppMenusView::~AppMenusView()
{
    m_subscriptions.clear();
    m_switching = true;
    if (m_openMenu)
        m_openMenu->close();
    m_openMenu = nullptr;
    m_model.reset();
}

BarItem *AppMenusView::entry(size_t index) const
{
    return index < m_entries.size() ? m_entries[index] : nullptr;
}

void AppMenusView::setUserIcon(const std::string &file)
{
    m_userIcon = file;
    if (!m_entries.empty()) {
        m_entries.front()->setAvatar(m_userIcon, m_userColor);
        updateAvatarStyle();
    }
}

void AppMenusView::updateAvatarStyle()
{
    if (m_entries.empty())
        return;
    m_entries.front()->setAvatarStyle(m_host.menuBar ? m_host.menuBar->avatar() : MenuBar::Avatar::Profile);
    requestLayout();
}

void AppMenusView::barChanged()
{
    for (Entry *entry : m_entries)
        entry->updateLook();
    requestLayout();
}

void AppMenusView::rebuildEntries()
{
    const std::vector<AppMenusModel::Row> &rows = m_model->rows();

    size_t keep = 0;
    while (keep < m_entries.size() && keep < rows.size() && m_entries[keep]->row() == rows[keep]
           && rows[keep].kind == AppMenusModel::Kind::User)
        ++keep;
    while (m_entries.size() > keep) {
        Entry *entry = m_entries.back();
        m_entries.pop_back();
        std::shared_ptr<ui::View> retired(takeChild(entry));
        // Its own pointer handling may be what is running.
        core::mainLoop()->post([retired] {});
    }
    for (size_t i = keep; i < rows.size(); ++i) {
        Entry *entry = addChild<Entry>(m_host.bar, rows[i]);
        entry->setName(rows[i].kind == AppMenusModel::Kind::User ? "user" : "entry-" + rows[i].title);
        const int index = int(i);
        entry->onClicked = [this, index](const ui::PointerEvent &event) {
            if (event.button != ui::MouseButton::Left)
                return;
            if (m_currentIndex == index) {
                close();
            } else if (m_model->hasMenu(size_t(index))) {
                open(index);
            } else {
                close();
                m_model->trigger(size_t(index));
            }
        };
        entry->onEntered = [this, index] {
            if (m_currentIndex != -1 && m_currentIndex != index)
                open(index);
        };
        m_entries.push_back(entry);
    }
    if (!m_entries.empty()) {
        m_entries.front()->setAvatar(m_userIcon, m_userColor);
        updateAvatarStyle();
    }

    if (m_currentIndex >= 0) {
        const std::optional<size_t> row =
                m_openMenu && m_openMenu->isOpen() ? m_model->rowOf(m_openMenu) : std::nullopt;
        if (row)
            m_currentIndex = int(*row);
        else
            close();
    }
    m_flashIndex = -1;
    for (size_t i = 0; i < m_entries.size(); ++i)
        m_entries[i]->setChecked(int(i) == m_currentIndex);
    requestLayout();
}

void AppMenusView::flash(size_t row)
{
    // A menu that is open holds the keyboard, so no key equivalent comes
    // from the application meanwhile.
    if (m_currentIndex != -1 || row >= m_entries.size())
        return;
    endFlash();
    m_flashIndex = int(row);
    m_entries[row]->setChecked(true);
}

void AppMenusView::endFlash()
{
    if (m_flashIndex >= 0 && size_t(m_flashIndex) < m_entries.size() && m_flashIndex != m_currentIndex)
        m_entries[size_t(m_flashIndex)]->setChecked(false);
    m_flashIndex = -1;
}

void AppMenusView::layout()
{
    const double height = geometry().height;
    const double available = geometry().width;
    std::vector<double> widths;
    std::vector<double> scales;
    widths.reserve(m_entries.size());
    scales.reserve(m_entries.size());
    double rest = 0;
    double cursor = 0;
    double scaled = 0;
    for (Entry *entry : m_entries) {
        const double width = entry->preferredWidth();
        const double center = cursor + width / 2;
        const double factor = m_host.bar
                ? m_host.bar->magnificationAt(mapToWindow({center, height / 2}).x)
                : 1.0;
        widths.push_back(width);
        scales.push_back(std::max(1.0, factor));
        rest += width;
        scaled += width * std::max(1.0, factor);
        cursor += width;
    }
    // When the entries would run into the status items, ease the lens back
    // so the row stays inside the space the menu slot gives it.
    if (scaled > rest && scaled > available && rest > 0) {
        const double room = std::max(0.0, available - rest);
        const double extra = scaled - rest;
        const double keep = extra > 0 ? std::clamp(room / extra, 0.0, 1.0) : 1.0;
        for (double &scale : scales)
            scale = 1.0 + (scale - 1.0) * keep;
    }
    double x = 0;
    for (size_t i = 0; i < m_entries.size(); ++i) {
        Entry *entry = m_entries[i];
        const double width = widths[i];
        const double scale = scales[i];
        entry->setMagnify(scale);
        if (std::abs(scale - 1.0) < 0.0001) {
            entry->setGeometry({x, 0, width, height});
            x += width;
        } else {
            const double slot = width * scale;
            entry->setGeometry({x + (slot - width) / 2, 0, width, height});
            x += slot;
        }
    }
}

void AppMenusView::open(int index, bool keyboard)
{
    if (index < 0 || size_t(index) >= m_entries.size())
        return;
    Entry *entry = m_entries[size_t(index)];
    ui::Window *window = this->window();
    if (!window)
        return;
    ui::Menu *menu = m_model->menuAt(size_t(index));
    if (!menu)
        return;

    if (m_host.closePanels)
        m_host.closePanels();
    if (m_host.closeTrayMenu)
        m_host.closeTrayMenu();

    m_switching = true;
    if (m_openMenu && m_openMenu != menu)
        m_openMenu->close();
    m_switching = false;

    endFlash();
    m_currentIndex = index;
    m_openMenu = menu;
    for (size_t i = 0; i < m_entries.size(); ++i)
        m_entries[i]->setChecked(int(i) == m_currentIndex);

    const ui::PointF side = entry->mapToWindow({entry->leftInset(), entry->geometry().height / 2});
    const ui::PointF at {side.x, side.y + entry->geometry().height / 2 + kPopupMargin};
    menu->setAvailableGeometry(m_host.availableGeometry ? std::optional<ui::RectF>(m_host.availableGeometry())
                                                        : std::nullopt);
    menu->onNavigateLeft = [this] { step(-1); };
    menu->onNavigateRight = [this] { step(1); };
    m_switching = true;
    menu->close();
    m_switching = false;
    // `keyboard` is ignored: no row is lit until a key or the pointer picks
    // one.
    (void)keyboard;
    menu->popupAt(window, at);
    if (!menu->isOpen())
        onMenuClosed();
}

void AppMenusView::close()
{
    ui::Menu *menu = m_openMenu;
    m_currentIndex = -1;
    m_openMenu = nullptr;
    for (Entry *entry : m_entries)
        entry->setChecked(false);
    if (menu) {
        m_switching = true;
        menu->close();
        m_switching = false;
    }
}

void AppMenusView::onMenuClosed()
{
    if (m_switching)
        return;
    if (m_openMenu && m_openMenu->isOpen())
        return;
    close();
}

void AppMenusView::step(int step)
{
    const int count = int(m_entries.size());
    for (int offset = 1; offset < count; ++offset) {
        const int index = ((m_currentIndex + step * offset) % count + count) % count;
        if (m_model->hasMenu(size_t(index))) {
            open(index, true);
            return;
        }
    }
}

} // namespace cutefish::shell
