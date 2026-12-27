// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_DECORATION_CAPTION_OVERLAY_H_
#define CUTEFISH_DECORATION_CAPTION_OVERLAY_H_

#include <memory>
#include <optional>
#include <vector>

#include "base/geometry.h"
#include "decoration/caption_button.h"
#include "decoration/decoration_theme.h"
#include "wm/window_frame.h"
#include "wm/window_observer.h"

namespace cutefish::wm {
class Window;
}

namespace cutefish::decoration {

class CaptionOverlayNode;

// The shell's round window buttons over an app that draws its own title bar
// and buttons: the app keeps its own top row and border, the overlay paints
// the Cutefish plates over the app's buttons and takes their clicks.
// Its extents are empty, so the app's geometry does not change.
class CaptionOverlay : public wm::WindowFrame, public wm::WindowObserver, public ThemeObserver
{
public:
    CaptionOverlay(wm::Window* window, Theme* theme);
    CaptionOverlay(const CaptionOverlay&) = delete;
    CaptionOverlay& operator=(const CaptionOverlay&) = delete;
    ~CaptionOverlay() override;

    wm::Window* window() const { return m_window; }

    bool isActive() const;
    bool isRestoreButton() const;
    // In frame coordinates; the painted plates, left to right.
    const std::vector<CaptionButton>& buttons() const { return m_buttons; }

    wm::Insets extents() const override;
    base::Rect inputBounds() const override;
    wm::FrameArea areaAt(const base::PointF& location) const override;
    input::CursorShape cursorShapeAt(const base::PointF& location) const override;
    bool onPointerMotion(input::Timestamp timestamp, const base::PointF& location) override;
    bool onPointerButton(input::Timestamp timestamp, const base::PointF& location,
                         bool pressed) override;
    void onPointerLeave() override;
    bool isTrackingPress() const override { return m_pressedButton >= 0 && !m_pressTouch; }
    void cancelPress() override;
    std::vector<base::Rect> captionButtonBounds() const override;
    bool onTouchDown(input::Timestamp timestamp, int32_t id, const base::PointF& location) override;
    bool onTouchMotion(input::Timestamp timestamp, int32_t id, const base::PointF& location) override;
    bool onTouchUp(input::Timestamp timestamp, int32_t id) override;
    void onTouchCancel() override;

    void onWindowBoundsChanged(wm::Window* window, const base::Rect& oldBounds) override;
    void onWindowContentChanged(wm::Window* window) override
    { onWindowBoundsChanged(window, base::Rect()); }
    void onWindowFrameChanged(wm::Window* window) override
    { onWindowBoundsChanged(window, base::Rect()); }
    void onWindowStateTypeChanged(wm::Window* window, wm::WindowStateType oldType) override;
    void onWindowActivationChanged(wm::Window* window, bool active) override;
    void onWindowDestroying(wm::Window* window) override;

    void onThemeChanged() override;

private:
    // In output coordinates.
    base::Point origin() const;
    // Frame coordinates: the window's presented bounds with their origin at (0, 0).
    base::Point toFrame(const base::PointF& location) const;
    base::Rect frameRect() const;
    // Returns true when a plate or a hit area changed.
    bool layout();
    // Returns true when the node moved or changed visibility.
    bool updateNode();
    void refresh();
    void scheduleRepaint();
    // -1 when the point is not on a button.
    int buttonIndexAt(const base::Point& framePoint) const;
    bool press(input::Timestamp timestamp, const base::PointF& location,
               std::optional<int32_t> touchId);
    void releaseButton(const base::Point& framePoint);
    void runButtonAction(CaptionButtonType type);
    bool setHoveredButton(int index);
    void toggleMaximize();

    wm::Window* m_window = nullptr;
    Theme* m_theme = nullptr;
    CaptionOverlayNode* m_node = nullptr;

    std::vector<CaptionButton> m_buttons;
    // One per button, in frame coordinates.
    std::vector<base::Rect> m_hitRects;
    bool m_fitted = false;
    int m_hoveredButton = -1;
    int m_pressedButton = -1;
    // Empty while the pointer holds it.
    std::optional<int32_t> m_pressTouch;
    base::Point m_pressTouchPoint;
};

} // namespace cutefish::decoration

#endif // CUTEFISH_DECORATION_CAPTION_OVERLAY_H_
