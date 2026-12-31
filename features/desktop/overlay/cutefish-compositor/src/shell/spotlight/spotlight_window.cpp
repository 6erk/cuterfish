// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/spotlight/spotlight_window.h"

#include <algorithm>
#include <cmath>

#include "base/dbus.h"
#include "base/event_loop.h"
#include "base/logging.h"
#include "core/main_loop.h"
#include "shell/shell_data.h"
#include "shell/shell_window.h"
#include "ui/theme.h"

namespace cutefish::shell {

namespace {
constexpr int kCardRadius = 28;
const base::LogCategory cfSpotlight("cutefish.shell.spotlight");
} // namespace

SpotlightWindow::SpotlightWindow(Shell *shell, ClipboardHistory *clipboard)
    : m_shell(shell)
    , m_clipboard(clipboard)
{
}

void SpotlightWindow::ensureCreated()
{
    if (m_window)
        return;
    m_window = std::make_unique<ShellWindow>(m_shell, wm::WindowRole::Picker);
    auto view = std::make_unique<SpotlightView>(*m_shell, m_clipboard);
    m_view = view.get();
    m_view->onCloseRequested = [this] { close(); };
    m_view->onContentChanged = [this] { updateGeometry(); };
    m_view->onPainted = [this] { applyGlass(false); };
    m_window->setContentView(std::move(view));
    m_window->onKeyboardFocusChanged = [this](bool focused) {
        if (focused) {
            m_hadKeyboard = true;
        } else if (m_hadKeyboard && isOpen()) {
            m_hadKeyboard = false;
            close();
        }
    };
    m_window->onCloseRequested = [this] { close(); };
    m_subscriptions.push_back(m_shell->outputsChanged.connect([this] {
        if (isOpen())
            updateGeometry();
    }));
}

SpotlightWindow::~SpotlightWindow()
{
    *m_alive = false;
    m_subscriptions.clear();
    if (m_object && m_bus)
        m_bus->releaseName("org.cutefish.Spotlight");
    m_object.reset();
    m_window.reset();
}

bool SpotlightWindow::registerService()
{
    if (m_object)
        return true;
    m_bus = m_shell ? m_shell->bus() : nullptr;
    if (!m_bus)
        return false;
    auto object = std::make_unique<base::dbus::Object>(m_bus, "/Spotlight", "org.cutefish.Spotlight");
    object->addMethod("show", [this] { show(SpotlightView::Mode::Home); });
    object->addMethod("close", [this] { close(); });
    object->addMethod("toggle", [this] { toggle(); });
    object->addMethod("apps", [this] { requestMode(SpotlightView::Mode::Apps); });
    object->addMethod("actions", [this] { requestMode(SpotlightView::Mode::Actions); });
    object->addMethod("clipboard", [this] { requestMode(SpotlightView::Mode::Clipboard); });
    object->addMethod("emoji", [this] { requestMode(SpotlightView::Mode::Emoji); });
    if (!object->publish()
        || !m_bus->requestName("org.cutefish.Spotlight", base::dbus::Connection::DoNotQueue)) {
        CF_WARNING(cfSpotlight) << "Cannot own org.cutefish.Spotlight";
        return false;
    }
    m_object = std::move(object);
    return true;
}

bool SpotlightWindow::isOpen() const
{
    return m_window && m_window->isShown();
}

void SpotlightWindow::show(SpotlightView::Mode mode)
{
    if (!m_shell)
        return;
    ensureCreated();
    if (!m_window)
        return;
    if (isOpen()) {
        m_view->setMode(mode);
        updateGeometry();
        return;
    }
    m_hadKeyboard = false;
    m_view->resetForOpen(mode);
    updateGeometry();
    applyGlass(true);
    m_window->show();
    m_window->activate();
    m_view->focusSearch();
    std::shared_ptr<bool> alive = m_alive;
    core::mainLoop()->post([this, alive] {
        if (*alive && isOpen()) {
            m_view->focusSearch();
            m_window->activate();
        }
    });
}

void SpotlightWindow::requestMode(SpotlightView::Mode mode)
{
    if (!isOpen()) {
        show(mode);
        return;
    }
    if (mode == SpotlightView::Mode::Home || m_view->mode() == mode) {
        close();
        return;
    }
    m_view->setMode(mode);
    updateGeometry();
}

void SpotlightWindow::close()
{
    m_hadKeyboard = false;
    if (m_window)
        m_window->hide();
}

void SpotlightWindow::toggle()
{
    if (isOpen())
        close();
    else
        show(SpotlightView::Mode::Home);
}

void SpotlightWindow::updateGeometry()
{
    if (!m_shell || !m_window || !m_view)
        return;
    const Shell::Output *output = m_shell->output({});
    if (!output)
        return;
    const base::Rect area = m_shell->workArea(*output);
    const int width = std::max(360, std::min(700, area.width() - 32));
    const int desired = std::max(48, m_view->desiredHeight());
    const int height = std::max(48, std::min(desired, area.height() - 32));
    const int x = area.x() + (area.width() - width) / 2;
    int y = area.y() + std::max(24, int(std::lround(area.height() * 0.18)));
    y = std::max(area.y() + 8, std::min(y, area.y() + area.height() - height - 16));
    m_width = width;
    m_height = height;
    m_window->setGeometry(base::Rect(x, y, width, height));
    applyGlass(true);
}

void SpotlightWindow::applyGlass(bool force)
{
    if (!m_window)
        return;
    const bool dark = ui::Theme::current().darkMode;
    if (!force && int(dark) == m_glassDark)
        return;
    m_glassDark = int(dark);
    const render::GlassParams glass = dark ? popupGlass(0.10, 0.10, 0.11, 0.78)
                                           : popupGlass(0.92, 0.92, 0.94, 0.74);
    m_window->setBackgroundBlur(base::Rect(0, 0, m_width, m_height), kCardRadius, glass);
}

} // namespace cutefish::shell
