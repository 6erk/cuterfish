// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_SPOTLIGHT_SPOTLIGHT_WINDOW_H_
#define CUTEFISH_SHELL_SPOTLIGHT_SPOTLIGHT_WINDOW_H_

#include <memory>
#include <vector>

#include "base/signal.h"
#include "shell/shell.h"
#include "shell/spotlight/spotlight_view.h"

namespace cutefish::base::dbus {
class Connection;
class Object;
} // namespace cutefish::base::dbus

namespace cutefish::shell {

class ClipboardHistory;
class ShellWindow;

// The Spotlight overlay window and its org.cutefish.Spotlight service.
// It is a Picker window so it borrows the keyboard while open and closes when
// the keyboard moves back to an application.
class SpotlightWindow : public Component
{
public:
    explicit SpotlightWindow(Shell *shell, ClipboardHistory *clipboard = nullptr);
    ~SpotlightWindow() override;

    bool registerService();

    bool isOpen() const;
    void show(SpotlightView::Mode mode = SpotlightView::Mode::Home);
    void requestMode(SpotlightView::Mode mode);
    void close();
    void toggle();

    SpotlightView *view() const { return m_view; }
    ShellWindow *window() const { return m_window.get(); }

private:
    void ensureCreated();
    void updateGeometry();
    void applyGlass(bool force);

    Shell *m_shell;
    ClipboardHistory *m_clipboard = nullptr;
    SpotlightView *m_view = nullptr;
    std::unique_ptr<ShellWindow> m_window;
    std::unique_ptr<base::dbus::Object> m_object;
    base::dbus::Connection *m_bus = nullptr;
    bool m_hadKeyboard = false;
    int m_glassDark = -1;
    int m_width = 700;
    int m_height = 64;
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);
    std::vector<base::Subscription> m_subscriptions;
};

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_SPOTLIGHT_SPOTLIGHT_WINDOW_H_
