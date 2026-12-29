// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_SPOTLIGHT_SPOTLIGHT_VIEW_H_
#define CUTEFISH_SHELL_SPOTLIGHT_SPOTLIGHT_VIEW_H_

#include <functional>
#include <memory>

#include "ui/view.h"

namespace cutefish::shell {

class ClipboardHistory;
class Shell;

// The Spotlight card: search field, provider tabs, result list/grids and
// clipboard/emoji panels. The window owns it and gives it keyboard focus.
class SpotlightView final : public ui::View
{
public:
    enum class Mode {
        Home,
        Apps,
        Actions,
        Clipboard,
        Emoji,
    };

    explicit SpotlightView(Shell &shell, ClipboardHistory *clipboard = nullptr);
    ~SpotlightView() override;

    // Back to the mode with an empty query; used when the window opens and
    // when a D-Bus/IPC request asks for a mode.
    void resetForOpen(Mode mode = Mode::Home);
    void setMode(Mode mode);
    Mode mode() const;

    // The height the card needs for its current mode and results.
    int desiredHeight() const;
    void focusSearch();

    std::function<void()> onCloseRequested;
    // Called after a change that may need the window resized.
    std::function<void()> onContentChanged;
    // Before each paint, so the window's glass follows the theme.
    std::function<void()> onPainted;

protected:
    bool acceptsPointer() const override;
    void layout() override;
    void paint(ui::Painter &painter) override;
    void pointerPress(const ui::PointerEvent &event) override;
    void hoverMove(const ui::PointerEvent &event) override;
    bool scroll(const ui::ScrollEvent &event) override;

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_SPOTLIGHT_SPOTLIGHT_VIEW_H_
