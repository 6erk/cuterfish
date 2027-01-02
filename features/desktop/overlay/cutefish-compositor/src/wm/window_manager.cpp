// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "wm/window_manager.h"
#include "scene/window_visual_node.h"
#include "wm/window_visual_controller.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <optional>
#include <utility>

#include <linux/input-event-codes.h>
#include <unistd.h>
#include <xkbcommon/xkbcommon-keysyms.h>

#include "base/event_loop.h"
#include "base/strings.h"
#include "compositor/compositor.h"
#include "compositor/output.h"
#include "compositor/surface.h"
#include "core/logging.h"
#include "core/main_loop.h"
#include "display/display_manager.h"
#include "input/hit_test.h"
#include "input/key_translator.h"
#include "input/seat.h"
#include "input/session_gate.h"
#include "scene/node.h"
#include "scene/surface_node.h"
#include "scene/window_animation.h"
#include "wm/anchored_placement.h"
#include "wm/desks/desks_controller.h"
#include "wm/mru_window_tracker.h"
#include "wm/overview/overview_controller.h"
#include "wm/resize_cursor.h"
#include "wm/resize_handles.h"
#include "wm/shell_surface.h"
#include "wm/show_desktop_controller.h"
#include "wm/stacking.h"
#include "wm/status_items.h"
#include "wm/toplevel_event_handler.h"
#include "wm/transient_manager.h"
#include "wm/window.h"
#include "wm/window_positioner.h"
#include "wm/window_state.h"
#include "wm/wm_event.h"

namespace cutefish::wm {

namespace {

// How close the pointer must come to a side edge before a dragged tiled window
// pins itself there, how far a drag must travel before an edge counts, and the
// margin used when the work area already reaches the top or bottom output edge.
constexpr int kTilingDragSideBand = 16;
constexpr double kTilingDragDeadband = 8;
constexpr int kTilingDragAlignedBand = 8;

std::optional<TilingLayout::Side> tilingDragEdgeAt(const base::Rect &output,
                                                   const base::Rect &workArea,
                                                   const base::PointF &location)
{
    // The top band covers the menu bar, like the normal window top snap; the
    // bottom band covers the dock when one reserves space there.
    const int topEdge = workArea.top()
            + (workArea.top() == output.top() ? kTilingDragAlignedBand : 0);
    const int bottomEdge = workArea.bottom()
            - (workArea.bottom() == output.bottom() ? kTilingDragAlignedBand : 0);
    const bool left = location.x() <= output.left() + kTilingDragSideBand;
    const bool right = location.x() >= output.right() - kTilingDragSideBand;
    const bool top = location.y() <= topEdge;
    const bool bottom = location.y() >= bottomEdge;
    std::optional<TilingLayout::Side> edge;
    double nearest = 1e30;
    const auto consider = [&](bool active, double distance, TilingLayout::Side side) {
        if (active && distance < nearest) {
            nearest = distance;
            edge = side;
        }
    };
    consider(left, location.x() - output.left(), TilingLayout::Side::Left);
    consider(right, output.right() - location.x(), TilingLayout::Side::Right);
    consider(top, location.y() - output.top(), TilingLayout::Side::Top);
    consider(bottom, output.bottom() - location.y(), TilingLayout::Side::Bottom);
    return edge;
}

// Wayland strings carry no NUL, so it cannot occur in either part.
std::string placementKey(const std::string &applicationId, const std::string &restoreId)
{
    return applicationId + '\0' + restoreId;
}

// Browsers open sign-in and other popup windows as normal xdg_toplevels with
// no parent or dialog hint. They are recognised by their small requested size
// next to another window of the same browser; normal windows stay tiled.
bool isBrowserApplication(const std::string &applicationId)
{
    std::string id = applicationId;
    std::transform(id.begin(), id.end(), id.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    static constexpr const char *kNames[] = {
            "firefox", "librewolf", "waterfox", "zen-browser", "zen_browser",
            "chromium", "chrome", "brave", "vivaldi", "opera", "microsoft-edge",
            "org.mozilla.firefox", "app.zen-browser.zen",
    };
    return std::any_of(std::begin(kNames), std::end(kNames), [&id](const char *name) {
        return id == name || id.find(name) != std::string::npos;
    });
}

const display::LogicalDisplay *displayAround(const std::vector<display::LogicalDisplay> &displays,
                                             const base::Rect &rect)
{
    const display::LogicalDisplay *selected = nullptr;
    int64_t best = 0;
    for (const auto &logical : displays) {
        const int64_t area = logical.bounds.intersected(rect).area();
        if (area > best || (area == best && selected && logical.primary && !selected->primary)) {
            selected = &logical;
            best = area;
        }
    }
    if (selected)
        return selected;

    const base::Point center = centerPixel(rect);
    int64_t nearest = 0;
    for (const auto &logical : displays) {
        const int64_t dx = std::clamp(center.x(), logical.bounds.left(), logical.bounds.right() - 1)
                - center.x();
        const int64_t dy = std::clamp(center.y(), logical.bounds.top(), logical.bounds.bottom() - 1)
                - center.y();
        if (!selected || dx * dx + dy * dy < nearest) {
            selected = &logical;
            nearest = dx * dx + dy * dy;
        }
    }
    return selected;
}

const display::LogicalDisplay *successorOf(const std::vector<display::LogicalDisplay> &displays,
                                           const display::LogicalDisplay &previous)
{
    for (const auto &logical : displays) {
        if (logical.id == previous.id)
            return &logical;
    }
    for (const auto &logical : displays) {
        for (const auto &destination : previous.destinations) {
            if (logical.hasDestination(destination))
                return &logical;
        }
    }
    return nullptr;
}

base::Rect fitInside(const base::Rect &rect, const base::Rect &area, const Window &window)
{
    const auto minimum = window.isResizable() ? window.minimumOuterSize() : rect.size();
    const int width = std::min(rect.width(), std::max(minimum.width(), area.width()));
    const int height = std::min(rect.height(), std::max(minimum.height(), area.height()));
    return {std::max(area.x(), std::min(rect.x(), area.right() - width)),
            std::max(area.y(), std::min(rect.y(), area.bottom() - height)), width, height};
}

bool takesInputAt(const Window &window, const base::PointF &location)
{
    compositor::Surface *surface = window.rootSurface();
    if (!surface)
        return true;
    base::PointF surfaceLocation;
    return input::findTargetSurface(surface, input::locationInSurface(surface, location),
                                    &surfaceLocation);
}

} // namespace

void WindowManager::setVisualStyle(const decoration::WindowVisualStyle &style)
{
    m_visualStyle = style;
    for (Window *window : windows()) {
        if (auto *node = dynamic_cast<scene::WindowVisualNode *>(window->visualNode()))
            node->setState(WindowVisualController::evaluate(*window, style));
    }
}

WindowManager::WindowManager(compositor::Compositor *compositor, input::Seat *seat)
    : m_compositor(compositor)
    , m_seat(seat)
    , m_activation(this)
    , m_transientManager(std::make_unique<TransientManager>())
    , m_eventHandler(std::make_unique<ToplevelEventHandler>(this))
    , m_modality(this)
{
    m_activation.addObserver(this);
    m_mruTracker = std::make_unique<MruWindowTracker>(this);
    m_desks = std::make_unique<DesksController>(this);
    m_overview = std::make_unique<OverviewController>(this);
    m_showDesktop = std::make_unique<ShowDesktopController>(this);
    m_statusItems = std::make_unique<StatusItems>(this);
}

WindowManager::~WindowManager()
{
    m_activation.removeObserver(this);
    m_statusItems.reset();
    m_showDesktop.reset();
    m_overview.reset();
    // Tear down through destroyWindow so activation and drags unwind cleanly.
    while (!m_stackingOrder.empty())
        destroyWindow(m_stackingOrder.back());
    m_desks.reset();
    m_mruTracker.reset();
}

void WindowManager::setOutputBounds(const base::Rect &bounds)
{
    if (bounds == m_outputBounds)
        return;
    m_outputBounds = bounds;
    followDisplays();
    setWorkArea(zonedWorkArea(m_outputBounds, m_outputBounds, {}, true));
    // With a display manager, its displaysChanged follows once windows are on the new outputs.
    if (!m_displayManager)
        notifyOutputsChanged();
}

void WindowManager::setDisplayManager(display::DisplayManager *manager)
{
    if (m_displayManager == manager)
        return;
    m_displaysChanged.reset();
    m_displayManager = manager;
    m_previousDisplays.clear();
    notifyOutputsChanged();
    if (!m_displayManager)
        return;
    if (m_displayManager->applied())
        m_previousDisplays = m_displayManager->applied()->logicalDisplays;
    m_displaysChanged = m_displayManager->displaysChanged.connect(
            [this](uint64_t, uint64_t) {
                if (!m_displayManager->applied()
                    || m_displayManager->applied()->logicalDisplays.empty())
                    return;
                followDisplays();
                const WMEvent event(WMEventType::WorkAreaChanged);
                for (Window *window : std::vector<Window *>(m_stackingOrder)) {
                    if (!hasWindow(window))
                        continue;
                    bool reachable = false;
                    if (m_displayManager->applied()) {
                        for (const auto &output : m_displayManager->applied()->logicalDisplays)
                            reachable |= window->bounds().intersects(output.bounds);
                    }
                    if (!reachable && m_displayManager->applied()
                        && !m_displayManager->applied()->logicalDisplays.empty()
                        && window->stateType() == WindowStateType::Normal
                        && !window->isShellWindow()) {
                        const auto *output =
                                m_displayManager->nearestDisplay(centerPixel(window->bounds()));
                        base::Rect target = window->bounds();
                        if (output) {
                            const base::Rect area =
                                    zonedWorkArea(output->workArea, output->bounds,
                                                  output->waylandName, output->primary);
                            const int visibleWidth = std::min(64, target.width());
                            const int visibleHeight = std::min(32, target.height());
                            target.moveLeft(std::clamp(target.x(),
                                                       area.left() - target.width() + visibleWidth,
                                                       area.right() - visibleWidth));
                            target.moveTop(std::clamp(target.y(), area.top(),
                                                      area.bottom() - visibleHeight));
                            window->setBounds(target);
                        }
                    }
                    window->state()->onEvent(event);
                }
                notifyOutputsChanged();
            });
}

void WindowManager::followDisplays()
{
    if (!m_displayManager || !m_displayManager->applied()
        || m_displayManager->applied()->logicalDisplays.empty())
        return;
    const auto &displays = m_displayManager->applied()->logicalDisplays;
    const std::vector<display::LogicalDisplay> previous =
            std::exchange(m_previousDisplays, displays);
    if (previous.empty())
        return;
    const auto primary = std::find_if(displays.begin(), displays.end(),
                                      [](const auto &logical) { return logical.primary; });
    const display::LogicalDisplay &fallback =
            primary != displays.end() ? *primary : displays.front();
    const auto follow = [&](const base::Rect &rect, const Window &window) {
        const auto *from = displayAround(previous, rect);
        if (!from || from->bounds.isEmpty())
            return rect;
        const auto *to = successorOf(displays, *from);
        auto offset = rect.topLeft() - from->bounds.topLeft();
        if (to && to->bounds.size() == from->bounds.size())
            return rect.translated(to->bounds.topLeft() - from->bounds.topLeft());
        if (!to) {
            to = &fallback;
            offset = {int(float(offset.x()) / from->bounds.width() * to->bounds.width()),
                      int(float(offset.y()) / from->bounds.height() * to->bounds.height())};
        }
        const auto area = zonedWorkArea(to->workArea, to->bounds, to->waylandName, to->primary);
        return fitInside(base::Rect(to->bounds.topLeft() + offset, rect.size()), area, window);
    };
    for (Window *window : std::vector<Window *>(m_stackingOrder)) {
        if (!hasWindow(window) || window->isShellWindow() || window->isPopup()
            || !window->state())
            continue;
        window->setBounds(follow(window->bounds(), *window));
        if (window->state()->hasRestoreBounds())
            window->state()->setRestoreBounds(follow(window->state()->restoreBounds(), *window));
    }
}

void WindowManager::notifyOutputsChanged()
{
    std::vector<OutputArea> areas = outputAreas();
    if (areas == m_outputAreas)
        return;
    m_outputAreas = std::move(areas);
    outputsChanged();
}

base::Rect WindowManager::outputBounds() const
{
    if (m_displayManager && !m_displayManager->desktopBounds().isEmpty())
        return m_displayManager->desktopBounds();
    return m_outputBounds;
}

base::Rect WindowManager::outputBoundsFor(const Window *window) const
{
    if (m_displayManager) {
        const display::LogicalDisplay *logical = nullptr;
        if (window) {
            const auto target = m_windowOutputs.find(window);
            if (target != m_windowOutputs.end() && m_displayManager->applied()) {
                for (const auto &candidate : m_displayManager->applied()->logicalDisplays) {
                    if (candidate.waylandName == target->second) {
                        logical = &candidate;
                        break;
                    }
                }
            }
        }
        if (window && window->rootSurface() && m_displayManager->applied()) {
            const auto metadata = m_shellMetadata.find(window->rootSurface());
            if (metadata != m_shellMetadata.end() && !metadata->second.outputName.empty()) {
                for (const auto &candidate : m_displayManager->applied()->logicalDisplays) {
                    if (candidate.waylandName == metadata->second.outputName) {
                        logical = &candidate;
                        break;
                    }
                }
            }
        }
        if (!logical)
            logical = window ? m_displayManager->displayForRect(window->bounds())
                             : m_displayManager->primaryDisplay();
        if (logical)
            return logical->bounds;
    }
    return m_outputBounds;
}

void WindowManager::setWindowOutput(Window *window, const std::string &waylandName)
{
    if (window)
        m_windowOutputs[window] = waylandName;
}

void WindowManager::clearWindowOutput(Window *window)
{
    m_windowOutputs.erase(window);
}

base::Rect WindowManager::workAreaFor(const Window *window) const
{
    return workAreaFor(window, window ? window->bounds() : base::Rect());
}

base::Rect WindowManager::workAreaFor(const Window *window, const base::Rect &bounds) const
{
    if (m_displayManager) {
        const display::LogicalDisplay *logical = window
                ? m_displayManager->displayForRect(bounds)
                : m_displayManager->primaryDisplay();
        if (logical)
            return window && (window->isShellWindow() || window->isAboveDock())
                    ? logical->bounds
                    : zonedWorkArea(logical->workArea, logical->bounds, logical->waylandName,
                                    logical->primary);
    }
    // A shell window covers the area it reserved; confining it would move the dock.
    if (window && (window->isShellWindow() || window->isAboveDock()))
        return m_outputBounds;
    return m_workArea;
}

base::Rect WindowManager::visibleAreaFor(const Window *window) const
{
    return visibleAreaFor(window, window ? window->bounds() : base::Rect());
}

base::Rect WindowManager::visibleAreaFor(const Window *window, const base::Rect &bounds) const
{
    base::Rect area = workAreaFor(window, bounds);
    base::Rect output = m_outputBounds;
    if (m_displayManager) {
        if (const auto *logical = window ? m_displayManager->displayForRect(bounds)
                                         : m_displayManager->primaryDisplay())
            output = logical->bounds;
    }
    if (!area.isEmpty() && output.bottom() > area.bottom())
        area.setBottom(output.bottom());
    return area;
}

base::Rect WindowManager::outputForNewWindow() const
{
    if (Window *active = m_activation.activeWindow();
        active && !active->isShellWindow() && !active->isPopup()) {
        return outputBoundsFor(active);
    }
    if (m_displayManager) {
        if (m_seat) {
            if (const auto *logical =
                        m_displayManager->displayAt(m_seat->pointerLocation()))
                return logical->bounds;
        }
        if (const auto *logical = m_displayManager->primaryDisplay())
            return logical->bounds;
    }
    return m_outputBounds;
}

base::Rect WindowManager::workAreaForOutput(const base::Rect &outputBounds) const
{
    if (m_displayManager && m_displayManager->applied()) {
        for (const auto &logical : m_displayManager->applied()->logicalDisplays) {
            if (logical.bounds == outputBounds) {
                return zonedWorkArea(logical.workArea, logical.bounds, logical.waylandName,
                                     logical.primary);
            }
        }
    }
    return outputBounds == m_outputBounds ? m_workArea : base::Rect();
}

base::Rect WindowManager::restingWorkAreaForOutput(const base::Rect &outputBounds) const
{
    if (m_displayManager && m_displayManager->applied()) {
        for (const auto &logical : m_displayManager->applied()->logicalDisplays) {
            if (logical.bounds == outputBounds) {
                return m_exclusiveZones.apply(logical.workArea, logical.waylandName,
                                              logical.primary);
            }
        }
    }
    if (outputBounds != m_outputBounds)
        return base::Rect();
    return m_exclusiveZones.apply(m_outputBounds).intersected(m_outputBounds);
}

base::Rect WindowManager::placementWorkAreaForOutput(const base::Rect &outputBounds) const
{
    const bool dockHidden =
            std::any_of(m_hiddenDocks.begin(), m_hiddenDocks.end(), [&](const Window *dock) {
                return outputBoundsFor(dock) == outputBounds;
            });
    if (m_displayManager && m_displayManager->applied()) {
        for (const auto &logical : m_displayManager->applied()->logicalDisplays) {
            if (logical.bounds == outputBounds) {
                return m_exclusiveZones.apply(logical.workArea, logical.waylandName,
                                              logical.primary, dockHidden);
            }
        }
    }
    if (outputBounds != m_outputBounds)
        return base::Rect();
    return m_exclusiveZones.apply(m_outputBounds, std::string(), true, dockHidden)
            .intersected(m_outputBounds);
}

void WindowManager::setDockHidden(const Window *dock, bool hidden)
{
    if (hidden)
        m_hiddenDocks.insert(dock);
    else
        m_hiddenDocks.erase(dock);
}

void WindowManager::setDockVisibilityPolicy(DockVisibilityPolicy policy)
{
    if (policy == m_dockVisibilityPolicy)
        return;
    m_dockVisibilityPolicy = policy;
    dockVisibilityPolicyChanged();
}

std::vector<WindowManager::OutputArea> WindowManager::outputAreas() const
{
    std::vector<OutputArea> areas;
    if (m_displayManager && m_displayManager->applied()) {
        for (const auto &logical : m_displayManager->applied()->logicalDisplays) {
            if (!logical.bounds.isEmpty())
                areas.push_back({logical.bounds, restingWorkAreaForOutput(logical.bounds),
                                 logical.scale.value(), logical.waylandName, logical.primary});
        }
    }
    if (areas.empty() && !m_outputBounds.isEmpty()) {
        const double scale = m_compositor ? m_compositor->outputScale().value() : 1;
        const base::Rect workArea = restingWorkAreaForOutput(m_outputBounds);
        areas.push_back({m_outputBounds, workArea.isEmpty() ? m_outputBounds : workArea, scale,
                         compositor::Output().name, true});
    }
    return areas;
}

void WindowManager::setWorkArea(const base::Rect &bounds)
{
    const base::Rect area = bounds.intersected(m_outputBounds);
    if (area.isEmpty() || area == m_workArea)
        return;
    m_workArea = area;
    CF_DEBUG(cfCompositor) << "work area" << m_workArea << "of output"
                          << m_outputBounds;
    const WMEvent event(WMEventType::WorkAreaChanged);
    for (Window *window : std::vector<Window *>(m_stackingOrder)) {
        if (hasWindow(window))
            window->state()->onEvent(event);
    }
}

void WindowManager::applyExclusiveZones()
{
    setWorkArea(zonedWorkArea(m_outputBounds, m_outputBounds, {}, true));
}

base::Rect WindowManager::zonedWorkArea(const base::Rect &workArea, const base::Rect &outputBounds,
                                        const std::string &outputName, bool primary) const
{
    const bool maximized =
            m_exclusiveZones.hasYieldingZone() && hasMaximizedWindow(outputBounds);
    return m_exclusiveZones.apply(workArea, outputName, primary, maximized);
}

bool WindowManager::hasMaximizedWindow(const base::Rect &outputBounds) const
{
    // Tiled and snapped windows cover the whole work area just like a maximized
    // one, so the dock's yielding strut drops for them too and the dock hides.
    return std::any_of(m_stackingOrder.begin(), m_stackingOrder.end(), [&](const Window *window) {
        if (window->role() != WindowRole::Normal || window->isPopup() || !window->isVisible()
            || outputBoundsFor(window) != outputBounds)
            return false;
        const WindowStateType type = window->stateType();
        return type == WindowStateType::Maximized || type == WindowStateType::PrimarySnapped
                || type == WindowStateType::SecondarySnapped || m_tiledWindows.contains(window);
    });
}

void WindowManager::updateWorkAreas()
{
    std::vector<base::Rect> maximized;
    if (m_exclusiveZones.hasYieldingZone()) {
        for (const OutputArea &area : outputAreas()) {
            if (hasMaximizedWindow(area.bounds))
                maximized.push_back(area.bounds);
        }
    }
    if (maximized == m_maximizedOutputs)
        return;
    m_maximizedOutputs = std::move(maximized);
    applyExclusiveZones();
    if (m_displayManager)
        notifyWorkAreaChanged();
    exclusiveZonesChanged();
}

void WindowManager::setTilingEnabled(bool enabled)
{
    if (enabled == m_tilingEnabled)
        return;
    if (!enabled) {
        if (m_tilingDrag.active && hasWindow(m_tilingDrag.window))
            m_tilingDrag.window->setOpacity(m_tilingDrag.opacity);
        m_tilingDrag = {};
        // Leave the tiling grid: windows that tiling maximized or snapped go
        // back to floating at the size they had before.
        for (Window *window : m_stackingOrder) {
            if (!m_tiledWindows.contains(window))
                continue;
            const WindowStateType type = window->stateType();
            if (type == WindowStateType::Maximized || type == WindowStateType::PrimarySnapped
                || type == WindowStateType::SecondarySnapped)
                window->state()->onEvent(WMEvent(WMEventType::Normal));
        }
        // The next grid starts over: its order is taken from the windows there are then.
        m_tilingOrder.clear();
        m_tilingLayouts.clear();
        m_tilingCells.clear();
        m_tilingDividers.clear();
        m_tilingResize = {};
        // A window the tiler had resized returns to its own size.
        for (Window *window : m_stackingOrder) {
            if (ShellSurface *shell = window->shellSurface();
                shell && !shell->tilingContentSize().isEmpty())
                shell->setTilingContentSize(base::Size());
        }
        m_tilingContentSizes.clear();
        m_tilingRequestedSizes.clear();
        m_tilingRetries.clear();
    }
    m_tilingEnabled = enabled;
    tilingEnabledChanged();
    scheduleTiling();
}

void WindowManager::setTilingMode(TilingMode mode)
{
    if (mode == m_tilingMode)
        return;
    if (m_tilingDrag.active) {
        if (hasWindow(m_tilingDrag.window))
            m_tilingDrag.window->setOpacity(m_tilingDrag.opacity);
        m_tilingLayouts = std::move(m_tilingDrag.original);
        m_tilingDrag = {};
    }
    m_tilingResize = {};
    m_tilingMode = mode;
    for (OutputTiling &tiling : m_tilingLayouts)
        tiling.custom = false;
    tilingModeChanged();
    scheduleTiling();
}

void WindowManager::cycleTilingMode()
{
    const int next = (int(m_tilingMode) + 1) % int(kTilingModeCount);
    setTilingMode(TilingMode(next));
}

void WindowManager::scheduleTiling()
{
    if (m_tilingScheduled)
        return;
    m_tilingScheduled = true;
    base::WeakPtr<WindowManager> self = weakPtr();
    runLater(std::chrono::milliseconds(0), [self] {
        if (!self)
            return;
        self->m_tilingScheduled = false;
        self->updateTiling();
    });
}

base::Rect WindowManager::tilingWorkAreaFor(const base::Rect &outputBounds) const
{
    if (m_displayManager && m_displayManager->applied()) {
        for (const auto &logical : m_displayManager->applied()->logicalDisplays) {
            if (logical.bounds == outputBounds)
                return m_exclusiveZones.apply(logical.workArea, logical.waylandName, logical.primary, true);
        }
    }
    if (outputBounds != m_outputBounds)
        return base::Rect();
    return m_exclusiveZones.apply(m_outputBounds, std::string(), true, true).intersected(m_outputBounds);
}

void WindowManager::updateTiling()
{
    const auto gridMember = [](const Window *window) {
        if (window->role() != WindowRole::Normal || window->isPopup() || window->isShellWindow()
            || window->transientParent() || !window->isResizable()
            || window->isTilingFloating() || window->isModal()
            || (window->shellSurface() && window->shellSurface()->hasDialogObject()))
            return false;
        const WindowStateType type = window->stateType();
        return type == WindowStateType::Normal || type == WindowStateType::Maximized
                || type == WindowStateType::PrimarySnapped || type == WindowStateType::SecondarySnapped
                || type == WindowStateType::Minimized || type == WindowStateType::Fullscreen;
    };
    // A window keeps its place in the grid order while it is minimized, hidden,
    // fullscreen or on another desk, so it comes back to the same cell. Only the
    // windows on screen right now are laid out.
    const auto shown = [this](const Window *window) {
        return tilingShown(window);
    };

    // The grid order is the order in which the windows entered the grid, never
    // the stacking order: a press raises its window and the popup menu it opens
    // is another window that comes and goes, and neither may swap two tiled
    // windows from one cell to another.
    std::set<uint64_t> gridIds;
    std::set<const Window *> next;
    if (m_tilingEnabled) {
        for (Window *window : m_stackingOrder) {
            if (!gridMember(window))
                continue;
            gridIds.insert(window->id());
            if (shown(window))
                next.insert(window);
        }
        std::erase_if(m_tilingOrder, [&gridIds](uint64_t id) { return !gridIds.contains(id); });
        for (Window *window : m_stackingOrder) {
            if (gridIds.contains(window->id())
                && std::find(m_tilingOrder.begin(), m_tilingOrder.end(), window->id())
                        == m_tilingOrder.end())
                m_tilingOrder.push_back(window->id());
        }
    }

    // Windows of one output share a layout; outputs are kept in the order met.
    // Every member keeps its leaf while it is minimized, hidden or fullscreen:
    // the layout gives its cell to its sibling until it comes back.
    std::vector<std::pair<base::Rect, std::vector<uint64_t>>> groups;
    if (m_tilingEnabled) {
        for (uint64_t id : m_tilingOrder) {
            const auto it = std::find_if(m_stackingOrder.begin(), m_stackingOrder.end(),
                                         [id](const Window *window) { return window->id() == id; });
            if (it == m_stackingOrder.end() || !gridMember(*it))
                continue;
            Window *window = *it;
            const base::Rect output = outputBoundsFor(window);
            if (output.isEmpty())
                continue;
            const auto group = std::find_if(groups.begin(), groups.end(),
                                            [&output](const auto &entry) { return entry.first == output; });
            if (group == groups.end())
                groups.push_back({output, {window->id()}});
            else
                group->second.push_back(window->id());
        }
    }

    const bool changed = next != m_tiledWindows;
    m_tiledWindows = std::move(next);
    // Marking the windows first drops the dock's yielding strut, so the work
    // area below the menu bar is the whole usable space before the grid is laid.
    if (changed || !m_tiledWindows.empty())
        updateWorkAreas();

    m_tilingCells.clear();
    m_tilingDividers.clear();
    if (!m_tilingEnabled) {
        for (Window *window : m_stackingOrder) {
            if (ShellSurface *shell = window->shellSurface();
                shell && !shell->tilingContentSize().isEmpty())
                shell->setTilingContentSize(base::Size());
        }
        m_tilingContentSizes.clear();
        m_tilingRequestedSizes.clear();
        m_tilingRetries.clear();
        m_tilingLayouts.clear();
        return;
    }

    std::vector<OutputTiling> layouts;
    for (auto &[output, members] : groups) {
        OutputTiling tiling;
        tiling.output = output;
        for (OutputTiling &previous : m_tilingLayouts) {
            if (previous.output == output) {
                tiling = std::move(previous);
                break;
            }
        }
        if (!tiling.custom) {
            tiling.layout = TilingLayout::forMode(m_tilingMode, members);
        } else {
            // A custom layout keeps its shape: closed windows leave their leaf,
            // new windows join beside the largest tile.
            const std::set<uint64_t> wanted(members.begin(), members.end());
            for (uint64_t id : tiling.layout.ids()) {
                if (!wanted.contains(id))
                    tiling.layout.remove(id);
            }
            for (uint64_t id : members) {
                if (!tiling.layout.contains(id))
                    tiling.layout.insert(id);
            }
            if (tiling.layout.empty()) {
                tiling.custom = false;
                tiling.layout = TilingLayout::forMode(m_tilingMode, members);
            }
        }
        if (tiling.layout.empty())
            continue;

        const auto visible = [this, &shown](uint64_t id) {
            const Window *window = windowById(id);
            return window && shown(window);
        };
        const base::Rect workArea = tilingWorkAreaFor(output);
        if (!workArea.isEmpty()) {
            // The same gap on every outer side; the top one is below the menu
            // bar, whose exclusive zone is already taken out of the work area.
            const base::Rect area = workArea.adjusted(kTilingGap, kTilingGap, -kTilingGap, -kTilingGap);
            if (area.width() > 0 && area.height() > 0) {
                std::vector<TilingDivider> dividers;
                const std::vector<TilingCell> cells = tiling.layout.cells(area, kTilingGap, visible, &dividers);
                for (const TilingCell &cell : cells) {
                    Window *window = windowById(cell.windowId);
                    if (!window)
                        continue;
                    // Recorded first: a synchronous X11 configure answer fits
                    // the window right inside applyTilingCell().
                    m_tilingCells[window] = cell.rect;
                    // While a tiled window is dragged, its leaf is the landing
                    // slot; the window follows the pointer instead of its cell.
                    if (m_tilingDrag.active && m_tilingDrag.window == window) {
                        if (m_tilingDrag.applied)
                            m_tilingDrag.preview = cell.rect;
                        continue;
                    }
                    applyTilingCell(window, cell.rect);
                }
                for (TilingDivider &divider : dividers) {
                    divider.output = output;
                    m_tilingDividers.push_back(divider);
                }
            }
        }
        layouts.push_back(std::move(tiling));
    }
    m_tilingLayouts = std::move(layouts);
    // Windows that left the grid or were hidden take their own size again and
    // go back to their own configure size.
    std::erase_if(m_tilingContentSizes,
                  [this](const auto &entry) { return !m_tilingCells.contains(entry.first); });
    std::erase_if(m_tilingRequestedSizes,
                  [this](const auto &entry) { return !m_tilingCells.contains(entry.first); });
    std::erase_if(m_tilingRetries,
                  [this](const auto &entry) { return !m_tilingCells.contains(entry.first); });
    for (Window *window : m_stackingOrder) {
        if (m_tilingCells.contains(window))
            continue;
        if (ShellSurface *shell = window->shellSurface();
            shell && !shell->tilingContentSize().isEmpty())
            shell->setTilingContentSize(base::Size());
    }
}

bool WindowManager::tilingShown(const Window *window) const
{
    if (!window || window->role() != WindowRole::Normal || window->isPopup()
        || window->isShellWindow() || window->transientParent() || !window->isResizable()
        || window->isTilingFloating() || window->isModal()
        || (window->shellSurface() && window->shellSurface()->hasDialogObject()))
        return false;
    if (!window->isVisible() || window->state()->isMinimized()
        || window->stateType() == WindowStateType::Fullscreen)
        return false;
    return window->stateType() == WindowStateType::Normal
            || window->stateType() == WindowStateType::Maximized
            || window->stateType() == WindowStateType::PrimarySnapped
            || window->stateType() == WindowStateType::SecondarySnapped;
}

static bool tilingSizeAllowed(const Window &window, const base::Size &size)
{
    const base::Size minimum = window.minimumSize();
    if (size.width() < minimum.width() || size.height() < minimum.height())
        return false;
    const base::Size maximum = window.maximumSize();
    if (maximum.width() > 0 && size.width() > maximum.width())
        return false;
    if (maximum.height() > 0 && size.height() > maximum.height())
        return false;
    return true;
}

// A tiled window is always its cell at scale 1: the client is asked for the
// cell's content size and resizes itself. Nothing is stretched, shrunk or
// centered; a client that has not resized yet is clipped to the cell by the
// window visual controller, as a tiling compositor does on Wayland.
bool WindowManager::onTiledWindowContentResized(Window *window, const base::Size &contentSize)
{
    if (!window || contentSize.isEmpty())
        return false;
    const auto cell = m_tilingCells.find(window);
    if (cell == m_tilingCells.end())
        return false;
    const base::Rect &target = cell->second;
    m_tilingContentSizes[window] = contentSize;
    if (window->bounds() != target)
        window->setBounds(target);

    // Ask the client for the cell size again while its size limits allow it
    // and it has not committed that size yet. Toolkits commonly answer with
    // their old size on the first commit after a configure and resize on the
    // next one; a client that cannot shrink (a minimum larger than the cell)
    // is left clipped to its cell.
    ShellSurface *shell = window->shellSurface();
    if (!shell)
        return true;
    // A tiled window is not limited by its floating minimum size: the
    // configure carries the xdg-shell tiled states, so the client can accept
    // a cell smaller than its usual minimum. The retry count bounds a client
    // that keeps refusing.
    const base::Size desired = window->frameInsets().inset(target.size());
    if (desired.isEmpty() || contentSize == desired)
        return true;
    int &retries = m_tilingRetries[window];
    if (retries >= kMaxTilingRefits)
        return true;
    ++retries;
    m_tilingRequestedSizes[window] = desired;
    shell->refreshTilingConfigure();
    return true;
}

void WindowManager::applyTilingCell(Window *window, const base::Rect &cell)
{
    if (window->stateType() != WindowStateType::Normal)
        window->state()->onEvent(WMEvent(WMEventType::Normal));

    const base::Size desired = window->frameInsets().inset(cell.size());
    ShellSurface *shell = window->shellSurface();
    const bool canAsk = desired.width() > 0 && desired.height() > 0;

    // Ask the client for the cell's content size. The request changes only
    // when the cell changes, which starts a new retry budget.
    if (canAsk) {
        const auto asked = m_tilingRequestedSizes.find(window);
        if (asked == m_tilingRequestedSizes.end() || asked->second != desired) {
            m_tilingRequestedSizes[window] = desired;
            m_tilingRetries[window] = 0;
        }
        if (shell && shell->tilingContentSize() != desired)
            shell->setTilingContentSize(desired);
    }

    // The window is its cell, unscaled, at all times. A client that accepts
    // the configure resizes natively to the cell; a client that does not is
    // clipped to the cell. No surface scaling and no centering bands.
    if (window->bounds() != cell)
        window->setBounds(cell);
}

base::Size WindowManager::tilingRequestedContentSize(const Window *window) const
{
    const auto asked = m_tilingRequestedSizes.find(window);
    return asked != m_tilingRequestedSizes.end() ? asked->second : base::Size();
}

WindowManager::TilingDropTarget WindowManager::tilingDropTargetAt(const base::PointF &location,
                                                                  uint64_t draggedId) const
{
    TilingDropTarget result;
    if (!m_tilingEnabled)
        return result;
    for (const auto &[window, cell] : m_tilingCells) {
        if (!window || window->id() == draggedId || !window->isVisible() || cell.isEmpty())
            continue;
        if (location.x() < cell.x() || location.x() >= cell.right() || location.y() < cell.y()
            || location.y() >= cell.bottom())
            continue;
        const double left = (location.x() - cell.x()) / cell.width();
        const double right = 1.0 - left;
        const double top = (location.y() - cell.y()) / cell.height();
        const double bottom = 1.0 - top;
        constexpr double kEdge = 0.25;
        double nearest = kEdge;
        result.windowId = window->id();
        result.zone = TilingDropTarget::Zone::Center;
        if (left < nearest) {
            nearest = left;
            result.zone = TilingDropTarget::Zone::Left;
        }
        if (right < nearest) {
            nearest = right;
            result.zone = TilingDropTarget::Zone::Right;
        }
        if (top < nearest) {
            nearest = top;
            result.zone = TilingDropTarget::Zone::Top;
        }
        if (bottom < nearest) {
            nearest = bottom;
            result.zone = TilingDropTarget::Zone::Bottom;
        }
        return result;
    }
    return result;
}

bool WindowManager::dropTiledWindow(Window *dragged, const TilingDropTarget &target)
{
    if (!m_tilingEnabled || !dragged || target.zone == TilingDropTarget::Zone::None
        || target.windowId == dragged->id())
        return false;
    for (OutputTiling &tiling : m_tilingLayouts) {
        if (!tiling.layout.contains(dragged->id()) || !tiling.layout.contains(target.windowId))
            continue;
        bool ok = false;
        switch (target.zone) {
        case TilingDropTarget::Zone::Center:
            ok = tiling.layout.swap(dragged->id(), target.windowId);
            break;
        case TilingDropTarget::Zone::Left:
            ok = tiling.layout.moveBeside(dragged->id(), target.windowId, TilingLayout::Side::Left);
            break;
        case TilingDropTarget::Zone::Right:
            ok = tiling.layout.moveBeside(dragged->id(), target.windowId, TilingLayout::Side::Right);
            break;
        case TilingDropTarget::Zone::Top:
            ok = tiling.layout.moveBeside(dragged->id(), target.windowId, TilingLayout::Side::Top);
            break;
        case TilingDropTarget::Zone::Bottom:
            ok = tiling.layout.moveBeside(dragged->id(), target.windowId, TilingLayout::Side::Bottom);
            break;
        case TilingDropTarget::Zone::None:
            break;
        }
        if (!ok)
            return false;
        tiling.custom = true;
        scheduleTiling();
        return true;
    }
    return false;
}

bool WindowManager::beginTilingDrag(Window *window, const base::PointF &start)
{
    if (!m_tilingEnabled || !window || !isTiledWindow(window) || m_tilingDrag.active)
        return false;
    m_tilingDrag = {};
    m_tilingDrag.active = true;
    m_tilingDrag.window = window;
    m_tilingDrag.start = start;
    m_tilingDrag.original = m_tilingLayouts;
    m_tilingDrag.opacity = window->opacity();
    // A light fade lets the landing preview and the reflowing tiles show
    // through the window that follows the pointer.
    window->setOpacity(m_tilingDrag.opacity * 0.8f);
    return true;
}

base::Rect WindowManager::updateTilingDragPreview(Window *window, const base::PointF &location)
{
    if (!m_tilingDrag.active || m_tilingDrag.window != window || !window)
        return {};
    const base::Rect output = outputBoundsFor(window);
    const auto restoreOriginal = [this] {
        if (m_tilingDrag.applied) {
            m_tilingLayouts = m_tilingDrag.original;
            m_tilingDrag.applied = false;
            m_tilingDrag.edge.reset();
            m_tilingDrag.preview = base::Rect();
            updateTiling();
        }
    };
    if (output.isEmpty() || !output.contains(location.toPoint())) {
        restoreOriginal();
        return {};
    }
    const base::Rect workArea = tilingWorkAreaFor(output);
    base::Rect area = workArea.adjusted(kTilingGap, kTilingGap, -kTilingGap, -kTilingGap);
    if (area.isEmpty()) {
        restoreOriginal();
        return {};
    }

    // Reaching an edge of the screen reshapes the whole layout: the dragged
    // window pins to that edge and the other tiles fill the rest. The layout
    // comes from the drag-start tree, so moving from edge to edge always
    // rebuilds a clean shape with the other windows in their old order. A
    // small deadband keeps a click near a window border from reshaping at once.
    const std::optional<TilingLayout::Side> edge = tilingDragEdgeAt(output, workArea, location);
    if (edge && (location - m_tilingDrag.start).length() >= kTilingDragDeadband) {
        if (m_tilingDrag.applied && m_tilingDrag.edge == edge && !m_tilingDrag.preview.isEmpty())
            return m_tilingDrag.preview;
        const auto original = std::find_if(m_tilingDrag.original.begin(), m_tilingDrag.original.end(),
                                           [&output](const OutputTiling &tiling) {
                                               return tiling.output == output;
                                           });
        const auto current = std::find_if(m_tilingLayouts.begin(), m_tilingLayouts.end(),
                                          [&output](const OutputTiling &tiling) {
                                              return tiling.output == output;
                                          });
        if (original != m_tilingDrag.original.end() && current != m_tilingLayouts.end()) {
            std::vector<uint64_t> others;
            for (uint64_t id : original->layout.ids()) {
                if (id != window->id())
                    others.push_back(id);
            }
            current->layout = TilingLayout::pinnedTo(*edge, window->id(), others);
            current->custom = true;
            m_tilingDrag.applied = true;
            m_tilingDrag.edge = edge;
            m_tilingDrag.preview = base::Rect();
            updateTiling();
            return m_tilingDrag.preview;
        }
    }
    m_tilingDrag.edge.reset();

    // The outer gap, the menu bar and the dock count as the corner tile.
    const base::Point point(std::clamp(int(std::floor(location.x())), area.x(), area.right() - 1),
                            std::clamp(int(std::floor(location.y())), area.y(), area.bottom() - 1));
    if (m_tilingDrag.applied && !m_tilingDrag.preview.isEmpty()
        && m_tilingDrag.preview.adjusted(-kTilingGap, -kTilingGap, kTilingGap, kTilingGap).contains(point))
        return m_tilingDrag.preview;
    if (!m_tilingDrag.applied) {
        const auto own = m_tilingCells.find(window);
        if (own != m_tilingCells.end() && own->second.contains(point))
            return {};
    }

    const Window *target = nullptr;
    double best = 1e30;
    for (const auto &[other, cell] : m_tilingCells) {
        if (!other || other == window || !other->isVisible() || cell.isEmpty())
            continue;
        const double dx = point.x() < cell.x() ? cell.x() - point.x()
                : (point.x() >= cell.right() ? point.x() - cell.right() + 1 : 0);
        const double dy = point.y() < cell.y() ? cell.y() - point.y()
                : (point.y() >= cell.bottom() ? point.y() - cell.bottom() + 1 : 0);
        const double distance = dx * dx + dy * dy;
        if (distance < best) {
            best = distance;
            target = other;
        }
    }
    if (!target) {
        restoreOriginal();
        return {};
    }

    // Reorder the layout that is on screen now: the dragged window takes the
    // target's leaf and the windows between them move one slot along, exactly
    // like dragging a tile in the Control Center. Going back reorders again,
    // so the preview always matches the pointer.
    for (OutputTiling &tiling : m_tilingLayouts) {
        if (tiling.output != output)
            continue;
        const std::vector<uint64_t> order = tiling.layout.ids();
        const auto from = std::find(order.begin(), order.end(), window->id());
        if (from == order.end() || !tiling.layout.contains(target->id()))
            break;
        const size_t fromIndex = size_t(from - order.begin());
        const size_t targetIndex = size_t(std::find(order.begin(), order.end(), target->id()) - order.begin());
        std::vector<uint64_t> next = order;
        next.erase(next.begin() + fromIndex);
        const size_t targetAfter = size_t(std::find(next.begin(), next.end(), target->id()) - next.begin());
        const size_t insertAt = fromIndex < targetIndex ? targetAfter + 1 : targetAfter;
        next.insert(next.begin() + insertAt, window->id());
        if (next == order)
            break;
        if (!tiling.layout.reorder(next))
            break;
        tiling.custom = true;
        m_tilingDrag.applied = true;
        m_tilingDrag.preview = base::Rect();
        updateTiling();
        return m_tilingDrag.preview;
    }
    restoreOriginal();
    return {};
}

bool WindowManager::tilingDragHasPreview(const Window *window) const
{
    return m_tilingDrag.active && m_tilingDrag.window == window && m_tilingDrag.applied
            && !m_tilingDrag.preview.isEmpty();
}

bool WindowManager::isTilingDragging(const Window *window) const
{
    return m_tilingDrag.active && m_tilingDrag.window == window;
}

void WindowManager::finishTilingDrag(Window *window, bool commit)
{
    if (!m_tilingDrag.active || m_tilingDrag.window != window)
        return;
    const float opacity = m_tilingDrag.opacity;
    const bool applied = m_tilingDrag.applied;
    std::vector<OutputTiling> original = std::move(m_tilingDrag.original);
    m_tilingDrag = {};
    if (hasWindow(window))
        window->setOpacity(opacity);
    if (!commit || !applied)
        m_tilingLayouts = std::move(original);
    updateTiling();
}

bool WindowManager::tilingDividerCursorAt(const base::PointF &location, input::CursorShape *shape) const
{
    if (!m_tilingEnabled || m_tilingResize.active)
        return false;
    for (const TilingDivider &divider : m_tilingDividers) {
        if (!divider.rect.contains(location.toPoint()))
            continue;
        if (shape)
            *shape = divider.horizontal ? input::CursorShape::EwResize : input::CursorShape::NsResize;
        return true;
    }
    return false;
}

bool WindowManager::beginTilingResize(const base::PointF &location)
{
    if (!m_tilingEnabled || m_tilingResize.active)
        return false;
    for (const TilingDivider &divider : m_tilingDividers) {
        if (!divider.rect.contains(location.toPoint()))
            continue;
        m_tilingResize = {true, divider.splitId, divider.horizontal, divider.parent, divider.output};
        return true;
    }
    return false;
}

bool WindowManager::updateTilingResize(const base::PointF &location)
{
    if (!m_tilingEnabled || !m_tilingResize.active)
        return false;
    const base::Rect &parent = m_tilingResize.parent;
    const int usable = m_tilingResize.horizontal ? parent.width() - kTilingGap
                                                 : parent.height() - kTilingGap;
    if (usable <= 0)
        return false;
    const double offset = m_tilingResize.horizontal ? location.x() - parent.x()
                                                    : location.y() - parent.y();
    const double ratio = std::clamp(offset / double(usable), TilingLayout::kMinRatio,
                                    TilingLayout::kMaxRatio);
    for (OutputTiling &tiling : m_tilingLayouts) {
        if (tiling.output != m_tilingResize.output)
            continue;
        if (!tiling.layout.setRatio(m_tilingResize.splitId, ratio))
            return false;
        tiling.custom = true;
        updateTiling();
        return true;
    }
    return false;
}

void WindowManager::endTilingResize()
{
    m_tilingResize = {};
}

bool WindowManager::snapTiledWindow(Window *window, SnapType type)
{
    if (!m_tilingEnabled || !window || !isTiledWindow(window))
        return false;
    if (type != SnapType::Primary && type != SnapType::Secondary && type != SnapType::Maximize)
        return false;
    if (type == SnapType::Maximize && !window->isResizable())
        return false;
    const base::Rect output = outputBoundsFor(window);
    auto target = std::find_if(m_tilingLayouts.begin(), m_tilingLayouts.end(),
                               [&output](const OutputTiling &tiling) {
                                   return tiling.output == output;
                               });
    if (target == m_tilingLayouts.end())
        return false;

    // The other visible tiles keep their order and share the other half.
    std::vector<uint64_t> others;
    for (uint64_t id : target->layout.ids()) {
        if (id == window->id())
            continue;
        const Window *other = windowById(id);
        if (other && tilingShown(other))
            others.push_back(id);
    }
    TilingLayout next = type == SnapType::Maximize
            ? TilingLayout::topRow(window->id(), others)
            : TilingLayout::sideBySide(window->id(), others, type == SnapType::Primary);
    target->layout = std::move(next);
    target->custom = true;
    if (window->stateType() != WindowStateType::Normal)
        window->state()->onEvent(WMEvent(WMEventType::Normal));
    updateTiling();
    return true;
}

base::Rect WindowManager::tilingSnapPreview(const Window *window, SnapType type) const
{
    if (!window || !isTiledWindow(window))
        return base::Rect();
    if (type != SnapType::Primary && type != SnapType::Secondary && type != SnapType::Maximize)
        return base::Rect();
    const base::Rect workArea = tilingWorkAreaFor(outputBoundsFor(window));
    if (workArea.isEmpty())
        return base::Rect();
    const base::Rect area = workArea.adjusted(kTilingGap, kTilingGap, -kTilingGap, -kTilingGap);
    if (area.width() <= 0 || area.height() <= 0)
        return base::Rect();
    const int halfWidth = (area.width() - kTilingGap) / 2;
    const int halfHeight = (area.height() - kTilingGap) / 2;
    switch (type) {
    case SnapType::Primary:
        return base::Rect(area.x(), area.y(), halfWidth, area.height());
    case SnapType::Secondary:
        return base::Rect(area.x() + halfWidth + kTilingGap, area.y(),
                          area.width() - halfWidth - kTilingGap, area.height());
    case SnapType::Maximize:
        return base::Rect(area.x(), area.y(), area.width(), halfHeight);
    case SnapType::None:
        break;
    }
    return base::Rect();
}

void WindowManager::notifyWorkAreaChanged()
{
    const WMEvent event(WMEventType::WorkAreaChanged);
    for (Window *window : std::vector<Window *>(m_stackingOrder)) {
        if (hasWindow(window))
            window->state()->onEvent(event);
    }
}

void WindowManager::setExclusiveZone(const void *token, ScreenEdge edge, int thickness,
                                     const std::string &outputName, bool yieldsToMaximized)
{
    if (m_exclusiveZones.set(token, edge, thickness, outputName, yieldsToMaximized)) {
        applyExclusiveZones();
        if (!outputName.empty()) {
            const WMEvent event(WMEventType::WorkAreaChanged);
            for (Window *window : std::vector<Window *>(m_stackingOrder)) {
                if (hasWindow(window))
                    window->state()->onEvent(event);
            }
        }
        exclusiveZonesChanged();
    }
}

void WindowManager::clearExclusiveZone(const void *token)
{
    if (m_exclusiveZones.clear(token)) {
        applyExclusiveZones();
        if (m_displayManager) {
            const WMEvent event(WMEventType::WorkAreaChanged);
            for (Window *window : std::vector<Window *>(m_stackingOrder)) {
                if (hasWindow(window))
                    window->state()->onEvent(event);
            }
        }
        exclusiveZonesChanged();
    }
}

void WindowManager::setShellMetadata(compositor::Surface *surface,
                                     const ShellWindowMetadata &metadata)
{
    if (!surface)
        return;
    m_shellMetadata[surface] = metadata;

    if (Window *window = windowForSurface(surface)) {
        if (window->rootSurface() == surface) {
            window->setRole(metadata.role);
            window->setFocusPolicy(metadata.focusPolicy);
            window->setPanelBehavior(metadata.panelBehavior);
            window->setProtectedFromControl(metadata.protectedFromControl);
            window->setEdgeReach(metadata.edgeReach);
            if (metadata.role == WindowRole::Sheet)
                attachSheet(window, metadata.parentWindow);
            else if (metadata.hasPosition)
                window->setClientPosition(metadata.position);
        }
    }
}

void WindowManager::clearShellMetadata(compositor::Surface *surface)
{
    m_shellMetadata.erase(surface);
}

const ShellWindowMetadata *WindowManager::shellMetadata(compositor::Surface *surface) const
{
    const auto it = m_shellMetadata.find(surface);
    return it == m_shellMetadata.end() ? nullptr : &it->second;
}

Window *WindowManager::createWindow(compositor::Surface *rootSurface, const WindowInit &init)
{
    auto owned = std::make_unique<Window>(this, rootSurface, init.title, init.type);
    Window *window = owned.get();
    m_windows.push_back(std::move(owned));

    window->setApplicationId(init.applicationId);
    window->setProcessId(init.processId);
    window->setMinimumSize(init.minimumSize);
    window->setMaximumSize(init.maximumSize);
    window->setFocusPolicy(window->isPopup() ? FocusPolicy::NoFocus : init.focusPolicy);
    window->setResizable(!window->isPopup());
    window->setCloseCallback(init.closeCallback);
    window->setTransientParent(init.transientParent);
    window->setModal(init.modal);
    if (window->isPopup()) {
        Window *root = window;
        while (hasWindow(root->transientParent()))
            root = root->transientParent();
        if (root->role() == WindowRole::Dock) {
            if (auto *animation = dynamic_cast<scene::WindowAnimation *>(window->node()))
                animation->setStyle(scene::WindowAnimation::Style::None);
        }
    }

    // Applied before anything else looks at the window, and never deferred past windowAdded.
    if (const ShellWindowMetadata *metadata = shellMetadata(rootSurface)) {
        window->setRole(metadata->role);
        window->setFocusPolicy(metadata->focusPolicy);
        window->setPanelBehavior(metadata->panelBehavior);
        window->setProtectedFromControl(metadata->protectedFromControl);
        window->setEdgeReach(metadata->edgeReach);
        if (metadata->role == WindowRole::Sheet)
            attachSheet(window, metadata->parentWindow);
    }

    // Popups and dialogs stay floating instead of entering the tiling grid.
    bool floating = init.dialog || init.modal || window->isModal() || window->skipTaskbar();
    if (!floating && window->role() == WindowRole::Normal && !window->isPopup()
        && isBrowserApplication(init.applicationId)) {
        bool sibling = false;
        for (const auto &owned : m_windows) {
            const Window *other = owned.get();
            if (other == window || other->applicationId() != init.applicationId
                || other->role() != WindowRole::Normal || other->isPopup()
                || other->isTilingFloating())
                continue;
            sibling = true;
            break;
        }
        if (sibling) {
            base::Rect area = placementWorkAreaForOutput(init.output);
            if (area.isEmpty())
                area = placementWorkAreaForOutput(outputForNewWindow());
            const base::Size size = init.requestedSize;
            if (!area.isEmpty() && !size.isEmpty()) {
                const double areaRatio = double(size.width()) * double(size.height())
                        / (double(area.width()) * double(area.height()));
                floating = areaRatio <= 0.45 && size.width() <= area.width() * 0.62
                        && size.height() <= area.height();
            }
        }
    }
    window->setTilingFloating(floating);

    m_stackingOrder.push_back(window);
    insertIntoStackingOrder(window);

    // Before the first placement, so the frame is part of what gets placed.
    window->setDecorated(init.decorated && !window->isShellWindow() && !window->isPopup());

    base::Size size = init.requestedSize;
    if (size.isEmpty() && rootSurface)
        size = rootSurface->contentSize();
    if (size.isEmpty())
        size = base::Size(1, 1);

    const ShellWindowMetadata *metadata = shellMetadata(rootSurface);
    if (window->isPopup()) {
        window->setBounds(base::Rect(init.origin, size));
    } else if (window->role() == WindowRole::Sheet && window->transientParent()) {
        window->setBounds(base::Rect(base::Point(), size));
        placeSheet(window);
    } else if (metadata && metadata->hasPosition) {
        window->setBounds(base::Rect(metadata->position, size));
        window->setClientPosition(metadata->position);
    } else if (window->isShellWindow()) {
        window->setBounds(base::Rect(outputBoundsFor(window).topLeft(), size));
    } else if (Window *parent = window->transientParent()) {
        base::Rect bounds = m_placement.placeTransient(window->frameInsets().outset(size),
                                                       parent->bounds(), parent->frameInsets().top,
                                                       workAreaFor(parent));
        requestedPlacement(window, &bounds);
        window->setBounds(bounds);
    } else {
        base::Rect workArea = placementWorkAreaForOutput(init.output);
        if (workArea.isEmpty())
            workArea = placementWorkAreaForOutput(outputForNewWindow());
        if (workArea.isEmpty())
            workArea = workAreaFor(window);
        window->setBounds(m_placement.place(window->frameInsets().outset(size), workArea));
        if (init.positionManaged)
            window->setBounds(boundsForNewWindow(window, window->bounds()));
    }

    // Before anything is drawn or announced.
    m_desks->onWindowAdded(window);

    restackScene();

    CF_DEBUG(cfCompositor) << "Window created;" << toString(window->role()) << "total"
                          << m_stackingOrder.size();
    windowAdded(window);
    scheduleTiling();
    return window;
}

base::Rect WindowManager::boundsForNewWindow(const Window *window, base::Rect bounds) const
{
    const compositor::Surface *surface = window->rootSurface();
    if (surface && surface->placementAnchor()) {
        const compositor::PlacementAnchor &anchor = *surface->placementAnchor();
        const base::Rect workArea =
                workAreaFor(window, base::Rect(anchor.rect.center(), base::Size(1, 1)));
        if (!workArea.isEmpty())
            return placeAtAnchor(bounds.size(), anchor, workArea);
    }
    if (!requestedPlacement(window, &bounds) && !restorePlacement(window, &bounds))
        bounds = window_positioner::boundsForNewWindow(window, bounds);
    return bounds;
}

bool WindowManager::requestedPlacement(const Window *window, base::Rect *bounds) const
{
    const compositor::Surface *surface = window->rootSurface();
    if (!surface || !surface->requestedPosition())
        return false;
    const Insets insets = window->frameInsets();
    bounds->moveTopLeft(*surface->requestedPosition() - base::Point(insets.left, insets.top));
    adjustBoundsToEnsureMinimumVisibility(visibleAreaFor(window, *bounds), bounds,
                                          workAreaFor(window, *bounds), window->isResizable());
    return true;
}

void WindowManager::moveWindowTo(Window *window, const base::Point &position)
{
    if (!hasWindow(window) || window->role() != WindowRole::Normal || window->isPopup()
        || window->isDragged())
        return;
    const Insets insets = window->frameInsets();
    base::Rect bounds = window->bounds();
    bounds.moveTopLeft(position - base::Point(insets.left, insets.top));
    window->requestBounds(bounds);
}

void WindowManager::rememberPlacement(const Window *window)
{
    const compositor::Surface *surface = window->rootSurface();
    if (!surface || surface->restoreId().empty() || window->applicationId().empty()
        || window->isPopup() || window->isShellWindow() || window->transientParent()) {
        return;
    }
    const WindowState *state = window->state();
    base::Rect bounds = window->bounds();
    if (!state->isNormal()) {
        if (!(state->isMaximized() || state->isFullscreen()) || !state->hasRestoreBounds())
            return;
        bounds = state->restoreBounds();
    }
    m_rememberedPlacements.insert(placementKey(window->applicationId(), surface->restoreId()),
                                  std::make_unique<RememberedPlacement>(
                                          RememberedPlacement {bounds, outputBoundsFor(window)}));
}

bool WindowManager::restorePlacement(const Window *window, base::Rect *bounds) const
{
    const compositor::Surface *surface = window->rootSurface();
    if (!surface || surface->restoreId().empty())
        return false;
    const RememberedPlacement *remembered =
            m_rememberedPlacements.find(placementKey(window->applicationId(), surface->restoreId()));
    if (!remembered)
        return false;
    const base::Rect workArea = placementWorkAreaForOutput(remembered->output);
    if (workArea.isEmpty())
        return false;
    const base::Rect &previous = remembered->bounds;
    bounds->moveTopLeft(previous.topLeft());
    if (surface->resizeAnchor() == compositor::ResizeAnchor::Center) {
        bounds->translate((previous.width() - bounds->width()) / 2,
                          (previous.height() - bounds->height()) / 2);
    }
    adjustBoundsToFit(workArea, bounds);
    return true;
}

void WindowManager::destroyWindow(Window *window)
{
    auto it = std::find_if(m_windows.begin(), m_windows.end(),
                           [window](const std::unique_ptr<Window> &candidate) {
                               return candidate.get() == window;
                           });
    if (it == m_windows.end())
        return;

    // Out of both lists before anyone is notified: the notifications below re-enter this class.
    std::unique_ptr<Window> owned = std::move(*it);
    // While the window still knows its output.
    rememberPlacement(window);
    m_windows.erase(it);
    m_windowOutputs.erase(window);
    m_tilingContentSizes.erase(window);
    m_tilingRequestedSizes.erase(window);
    m_tilingRetries.erase(window);
    m_stackingOrder.erase(std::remove(m_stackingOrder.begin(), m_stackingOrder.end(), window),
                          m_stackingOrder.end());

    // Drop auxiliary surface ownership before observers can look it up again.
    for (auto owner = m_surfaceOwners.begin(); owner != m_surfaceOwners.end();)
        owner = owner->second == window ? m_surfaceOwners.erase(owner) : std::next(owner);

    if (m_frameHover == window)
        m_frameHover = nullptr;
    std::erase_if(m_frameTouches, [window](const auto &entry) {
        return entry.second == window;
    });

    m_eventHandler->onWindowRemoving(window);
    m_desks->onWindowRemoving(window);
    m_transientManager->windowDestroying(window);
    if (m_popupKeyboardRoot == window) {
        m_popupKeyboardRoot = nullptr;
        m_popupKeyboardSurface = nullptr;
    }
    const bool grabbed = m_keyboardGrab == window;
    if (grabbed)
        m_keyboardGrab = nullptr;
    // Activation moves on first, so the keyboard goes back to where it lands.
    m_activation.onWindowRemoving(window);
    if (grabbed)
        releaseKeyboardGrab();
    pointerTargetsChanged();

    windowRemoved(window);
    scheduleTiling();
}

void WindowManager::insertIntoStackingOrder(Window *window)
{
    auto it = std::find(m_stackingOrder.begin(), m_stackingOrder.end(), window);
    if (it == m_stackingOrder.end())
        return;

    const StackingLayer layer = layerFor(window);
    m_stackingOrder.erase(it);

    const auto target = std::find_if(m_stackingOrder.begin(), m_stackingOrder.end(),
                                     [layer](const Window *other) {
                                         return layerFor(other) > layer;
                                     });
    m_stackingOrder.insert(target, window);
}

void WindowManager::restackScene()
{
    std::vector<Window *> ordered;
    std::function<void(Window *)> append = [&](Window *window) {
        ordered.push_back(window);
        for (Window *child : m_stackingOrder) {
            if (child->transientParent() == window)
                append(child);
        }
    };
    for (Window *window : m_stackingOrder) {
        if (!hasWindow(window->transientParent()))
            append(window);
    }
    std::stable_sort(ordered.begin(), ordered.end(), [](const Window *a, const Window *b) {
        return layerFor(a) < layerFor(b);
    });
    m_stackingOrder = std::move(ordered);

    for (Window *window : m_stackingOrder) {
        if (scene::Node *node = window->node())
            node->setExcludedFromCapture(layerFor(window) == StackingLayer::Capture);
    }

    scene::Node *container = m_compositor ? m_compositor->surfaceContainer() : nullptr;
    if (!container)
        return;

    if (cfCompositor.isEnabled(base::LogLevel::Debug)) {
        std::vector<std::string> order;
        for (Window *window : m_stackingOrder)
            order.push_back(window->title() + "(" + toString(window->role()) + ")");
        CF_DEBUG(cfCompositor) << "stacking, bottom to top:" << base::strings::join(order, " < ");
    }

    std::vector<scene::Node *> managedNodes;
    auto appendAuxiliary = [&] {
        for (auto *surface : m_auxiliarySurfaces) {
            if (m_surfaceOwners.contains(surface))
                continue;
            if (auto *node = static_cast<scene::Node *>(surface->node());
                node && node->parent() == container)
                managedNodes.push_back(node);
        }
        for (scene::Node *overlay : m_deskOverlays) {
            if (overlay->parent() == container)
                managedNodes.push_back(overlay);
        }
    };
    bool appendedAuxiliary = false;
    for (Window *window : m_stackingOrder) {
        if (!appendedAuxiliary && layerFor(window) > StackingLayer::Normal) {
            appendAuxiliary();
            appendedAuxiliary = true;
        }
        if (window->state()->isMinimized())
            continue;
        if (m_dragOverlay && m_dragOverlayBelow == window && m_dragOverlay->parent() == container)
            managedNodes.push_back(m_dragOverlay);
        if (scene::Node *node = window->node(); node && node->parent() == container)
            managedNodes.push_back(node);

        for (const auto &[surface, owner] : m_surfaceOwners) {
            if (owner != window)
                continue;
            if (scene::Node *node = static_cast<scene::Node *>(surface->node());
                node && node->parent() == container) {
                managedNodes.push_back(node);
            }
        }
    }

    if (!appendedAuxiliary)
        appendAuxiliary();

    auto order = container->children();
    size_t next = 0;
    for (scene::Node *&node : order) {
        if (std::find(managedNodes.begin(), managedNodes.end(), node) != managedNodes.end())
            node = managedNodes[next++];
    }

    scene::Node *panelTop = nullptr;
    for (Window *window : m_stackingOrder) {
        if (window->isPopup() || window->state()->isMinimized()
            || layerFor(window) > StackingLayer::Dock)
            continue;
        if (scene::Node *node = window->node(); node && node->parent() == container)
            panelTop = node;
    }
    std::vector<scene::Node *> dockTransitions;
    for (scene::Node *node : order) {
        if (auto *animation = dynamic_cast<scene::WindowAnimation *>(node);
            m_dockTransitionsAbovePanels && animation && animation->drawsAbovePanels()
            && node != panelTop)
            dockTransitions.push_back(node);
    }
    // A lifted window's frame may lie under the dock, which must keep the pointer to magnify.
    for (Window *window : m_stackingOrder) {
        scene::Node *node = window->node();
        const bool lifted = node && std::find(dockTransitions.begin(), dockTransitions.end(), node)
                != dockTransitions.end();
        if (lifted && m_liftedOverDock.insert(window->id()).second)
            node->setEventTargetingBlocked(true);
        else if (!lifted && m_liftedOverDock.erase(window->id()) && node)
            node->setEventTargetingBlocked(false);
    }
    std::erase_if(m_liftedOverDock, [this](uint64_t id) { return !windowById(id); });
    if (!dockTransitions.empty()) {
        order.erase(std::remove_if(order.begin(), order.end(),
                                   [&](scene::Node *node) {
                                       return std::find(dockTransitions.begin(),
                                                        dockTransitions.end(), node)
                                               != dockTransitions.end();
                                   }),
                    order.end());
        auto anchor = panelTop ? std::find(order.begin(), order.end(), panelTop) + 1 : order.end();
        order.insert(anchor, dockTransitions.begin(), dockTransitions.end());
    }

    container->reorderChildren(order);
    pointerTargetsChanged();
}

void WindowManager::setDragOverlay(scene::Node *overlay, Window *below)
{
    if (m_dragOverlay == overlay && m_dragOverlayBelow == below)
        return;
    m_dragOverlay = overlay;
    m_dragOverlayBelow = overlay ? below : nullptr;
    restackScene();
}

void WindowManager::setDeskOverlays(std::vector<scene::Node *> overlays)
{
    m_deskOverlays = std::move(overlays);
    restackScene();
}

void WindowManager::setDockTransitionsAbovePanels(bool above)
{
    if (m_dockTransitionsAbovePanels == above)
        return;
    m_dockTransitionsAbovePanels = above;
    restackScene();
}

void WindowManager::stackAtBottomOfLayer(Window *window)
{
    auto it = std::find(m_stackingOrder.begin(), m_stackingOrder.end(), window);
    if (it == m_stackingOrder.end())
        return;
    const StackingLayer layer = layerFor(window);
    m_stackingOrder.erase(it);
    const auto target = std::find_if(m_stackingOrder.begin(), m_stackingOrder.end(),
                                     [layer](const Window *other) {
                                         return layerFor(other) >= layer;
                                     });
    m_stackingOrder.insert(target, window);
    restackScene();
    if (m_compositor)
        m_compositor->scheduleRepaint();
}

void WindowManager::raise(Window *window)
{
    if (!hasWindow(window))
        return;

    for (Window *ancestor = window; hasWindow(ancestor); ancestor = ancestor->transientParent())
        insertIntoStackingOrder(ancestor);
    restackScene();

    if (m_compositor)
        m_compositor->scheduleRepaint();
}

void WindowManager::onWindowStackingChanged(Window *window)
{
    if (!hasWindow(window))
        return;
    m_desks->updateWindow(window);
    insertIntoStackingOrder(window);
    restackScene();
    if (m_compositor)
        m_compositor->scheduleRepaint();
}

void WindowManager::attachSheet(Window *sheet, uint64_t parentId)
{
    Window *parent = windowById(parentId);
    if (parent == sheet || (parent && (parent->isShellWindow() || parent->isPopup())))
        parent = nullptr;
    sheet->setTransientParent(parent);
    sheet->setModal(parent != nullptr);
    if (hasWindow(sheet))
        placeSheet(sheet);
}

void WindowManager::placeSheet(Window *sheet)
{
    Window *parent = sheet->transientParent();
    if (!hasWindow(sheet) || !hasWindow(parent))
        return;
    const base::Rect bounds = parent->presentedBounds().translated(parent->bounds().topLeft());
    const base::Size size = sheet->bounds().size();
    sheet->setClientPosition(base::Point(bounds.x() + (bounds.width() - size.width()) / 2,
                                    bounds.y() + (bounds.height() - size.height()) / 2));
}

void WindowManager::onWindowModalChanged(Window *window)
{
    if (hasWindow(window)) {
        m_modality.updateModality(window, true);
        scheduleTiling();
    }
}

void WindowManager::onWindowModalityInputsChanged(Window *window)
{
    if (hasWindow(window))
        m_modality.updateModality(window, false);
}

void WindowManager::onWindowVisibilityChanged(Window *window)
{
    if (!window->isVisible() && m_keyboardGrab == window)
        releaseKeyboardGrab();
    pointerTargetsChanged();
    scheduleTiling();
}

void WindowManager::onWindowTargetBoundsChanged(Window *window, const base::Rect &oldBounds,
                                                const base::Rect &newBounds)
{
    if (newBounds.topLeft() != oldBounds.topLeft())
        windowMoved(window);
    const scene::Node *node = window->node();
    if (!m_seat || !hasWindow(window) || !node || !node->isEffectivelyVisible()
        || node->isEventTargetingBlocked())
        return;
    // Only when the pointer enters or leaves the bounds, or the bounds move under it.
    const base::PointF cursor = m_seat->cursorPosition();
    const base::Point location(static_cast<int>(std::floor(cursor.x())),
                          static_cast<int>(std::floor(cursor.y())));
    const bool contained = newBounds.contains(location);
    if (oldBounds.contains(location) != contained
        || (contained && newBounds.topLeft() != oldBounds.topLeft()))
        pointerTargetsChanged();
}

void WindowManager::setKeyboardGrab(Window *window)
{
    if (!hasWindow(window) || !window->isVisible() || !allowsActivation())
        return;
    m_keyboardGrab = window;
    // Borrowed: a keyboard leave would make the client draw itself inactive.
    if (m_seat)
        m_seat->setFocusedSurface(window->rootSurface(), true);
}

void WindowManager::runLater(std::chrono::milliseconds delay, std::function<void()> task)
{
    auto guarded = [manager = weakPtr(), task = std::move(task)] {
        if (manager)
            task();
    };
    base::EventLoop *loop = core::mainLoop();
    if (delay.count() == 0)
        loop->post(std::move(guarded));
    else
        loop->startTimer(delay, false, std::move(guarded));
}

void WindowManager::sendPaste()
{
    if (!m_pasteTimer) {
        m_pasteTimer = std::make_unique<base::Timer>(core::mainLoop());
        m_pasteTimer->setInterval(std::chrono::milliseconds(20));
        m_pasteTimer->onTimeout = [this] {
            sendPaste();
        };
    }
    if (!m_pasteTimer->isActive())
        m_pasteDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(kPasteWaitMs);

    if (!m_seat || !allowsActivation() || std::chrono::steady_clock::now() > m_pasteDeadline) {
        m_pasteTimer->stop();
        return;
    }
    // Held keys would join the shortcut: Shift turns Ctrl+V into another one.
    if (!m_seat->pressedKeys().empty() || m_seat->pressedButtons() != input::NoButton) {
        m_pasteTimer->start();
        return;
    }
    m_pasteTimer->stop();

    const Window *window = m_seat->focusedSurface() && !m_seat->focusIsBorrowed()
            ? windowForSurface(m_seat->focusedSurface())
            : nullptr;
    if (!window || window->role() != WindowRole::Normal)
        return;

    // V where the layout has it, else where a Latin layout has it, as toolkits look for it.
    const std::optional<input::KeyStroke> stroke =
            m_seat->clientXkbTracker()->keyStroke(XKB_KEY_v);
    std::vector<uint32_t> codes {KEY_LEFTCTRL};
    if (m_seat->keyTranslator()->terminalFocused())
        codes.push_back(KEY_LEFTSHIFT);
    codes.push_back(stroke && stroke->modifiers.empty() ? stroke->key : KEY_V);
    m_seat->tapKeys(std::chrono::steady_clock::now(), codes);
}

void WindowManager::activateForPress(Window *window)
{
    Window *root = window;
    while (root && root->transientParent())
        root = root->transientParent();
    const bool released = m_keyboardGrab && root != m_keyboardGrab;
    if (released)
        m_keyboardGrab = nullptr;
    m_activation.activate(window);
    if (released)
        releaseKeyboardGrab();
}

void WindowManager::releaseKeyboardGrab()
{
    m_keyboardGrab = nullptr;
    m_popupKeyboardRoot = nullptr;
    m_popupKeyboardSurface = nullptr;
    Window *active = m_activation.activeWindow();
    if (m_seat)
        m_seat->setFocusedSurface(active ? active->rootSurface() : nullptr);
}

Window *WindowManager::windowById(uint64_t id) const
{
    for (Window *window : m_stackingOrder) {
        if (window->id() == id)
            return window;
    }
    return nullptr;
}

bool WindowManager::belongsToApplication(const Window *candidate, const Window *window) const
{
    if (candidate->skipTaskbar())
        return false;
    if (candidate == window)
        return true;
    if (m_applicationResolver) {
        const std::string application = m_applicationResolver(window);
        if (!application.empty())
            return m_applicationResolver(candidate) == application;
    }
    // The application id first: an installed web app shares its browser's process.
    if (!window->applicationId().empty())
        return base::strings::equalsIgnoreAsciiCase(candidate->applicationId(), window->applicationId());
    return window->processId() != 0 && candidate->applicationId().empty()
            && candidate->processId() == window->processId();
}

bool WindowManager::hasApplicationWindow(int64_t process) const
{
    return std::any_of(m_stackingOrder.begin(), m_stackingOrder.end(), [process](Window *window) {
        return !window->skipTaskbar() && window->processId() == process;
    });
}

void WindowManager::quitApplication(Window *window)
{
    while (window && window->transientParent())
        window = window->transientParent();
    if (!window || window->skipTaskbar())
        return;
    if (m_applicationQuit && m_applicationQuit(window))
        return;

    std::vector<Window *> windows;
    std::set<int64_t> processes;
    for (Window *candidate : m_stackingOrder) {
        if (candidate->transientParent() || !belongsToApplication(candidate, window))
            continue;
        windows.push_back(candidate);
        // Never the compositor itself, whatever claims its pid.
        if (candidate->processId() != 0
            && candidate->processId() != getpid())
            processes.insert(candidate->processId());
    }
    // A close request can destroy its window, and with it others.
    for (Window *target : windows) {
        if (std::find(m_stackingOrder.begin(), m_stackingOrder.end(), target)
                    != m_stackingOrder.end()
            && target->canClose())
            target->requestClose();
    }

    runLater(m_quitGracePeriod, [this, processes] {
        if (!m_terminateProcess)
            return;
        for (const int64_t process : processes) {
            if (!hasApplicationWindow(process))
                m_terminateProcess(process);
        }
    });
}

void WindowManager::forceQuit(Window *window)
{
    if (!hasWindow(window))
        return;
    const int64_t process = window->processId();
    window->kill();
    // Never the compositor itself, whatever claims its pid.
    if (m_forceQuitProcess && process != 0 && process != getpid())
        m_forceQuitProcess(process);
}

bool WindowManager::promptNotResponding(Window *window)
{
    if (!hasWindow(window))
        return false;
    return m_notRespondingPrompt && m_notRespondingPrompt(window);
}

void WindowManager::hideApplication(Window *window)
{
    if (!window || window->skipTaskbar())
        return;
    const std::vector<Window *> windows = m_stackingOrder;
    for (Window *candidate : windows) {
        if (belongsToApplication(candidate, window))
            candidate->setHidden(true);
    }
}

void WindowManager::unhideApplication(Window *window)
{
    if (!window || window->skipTaskbar())
        return;
    const std::vector<Window *> windows = m_stackingOrder;
    for (Window *candidate : windows) {
        if (candidate->isHidden() && belongsToApplication(candidate, window))
            candidate->setHidden(false);
    }
}

void WindowManager::hideOtherApplications(Window *window)
{
    const bool keep = window && !window->skipTaskbar();
    const std::vector<Window *> windows = m_stackingOrder;
    for (Window *candidate : windows) {
        if (candidate->skipTaskbar() || (keep && belongsToApplication(candidate, window)))
            continue;
        candidate->setHidden(true);
    }
}

Window *WindowManager::windowForSurface(compositor::Surface *surface) const
{
    while (surface && surface->parentSurface())
        surface = surface->parentSurface();
    if (!surface)
        return nullptr;

    for (Window *window : m_stackingOrder) {
        if (window->rootSurface() == surface)
            return window;
    }

    const auto owner = m_surfaceOwners.find(surface);
    return owner != m_surfaceOwners.end() ? owner->second : nullptr;
}

void WindowManager::setSurfaceOwner(compositor::Surface *surface, Window *owner)
{
    if (!surface)
        return;
    if (owner)
        m_surfaceOwners[surface] = owner;
    else
        m_surfaceOwners.erase(surface);
}

void WindowManager::clearSurfaceOwner(compositor::Surface *surface)
{
    m_surfaceOwners.erase(surface);
    std::erase(m_auxiliarySurfaces, surface);
    restackScene();
}

void WindowManager::setAuxiliarySurface(compositor::Surface *surface, Window *owner)
{
    if (!surface)
        return;
    if (surface->node() && !surface->node()->parent() && m_compositor)
        surface->reparentNode(m_compositor->surfaceContainer());
    const bool added = std::find(m_auxiliarySurfaces.begin(), m_auxiliarySurfaces.end(), surface)
            == m_auxiliarySurfaces.end();
    if (added)
        m_auxiliarySurfaces.push_back(surface);
    const auto current = m_surfaceOwners.find(surface);
    // An X11 override-redirect window is presented again on every commit.
    if (!added && (current == m_surfaceOwners.end() ? nullptr : current->second) == owner)
        return;
    setSurfaceOwner(surface, owner);
    restackScene();
}

void WindowManager::pushPopupGrab(ShellSurface *popup)
{
    if (!popup
        || std::find(m_popupGrabs.begin(), m_popupGrabs.end(), popup) != m_popupGrabs.end()) {
        return;
    }
    while (!m_popupGrabs.empty() && m_popupGrabs.back()->grabClient() != popup->grabClient()) {
        ShellSurface *innermost = m_popupGrabs.back();
        m_popupGrabs.pop_back();
        innermost->close();
    }
    m_popupGrabs.push_back(popup);
    updatePopupKeyboard();
    popupGrabsChanged();
}

void WindowManager::removePopupGrab(ShellSurface *popup)
{
    const auto it = std::remove(m_popupGrabs.begin(), m_popupGrabs.end(), popup);
    if (it == m_popupGrabs.end())
        return;
    m_popupGrabs.erase(it, m_popupGrabs.end());
    updatePopupKeyboard();
    popupGrabsChanged();
}

bool WindowManager::isInsidePopupGrabChain(compositor::Surface *surface) const
{
    while (surface && surface->parentSurface())
        surface = surface->parentSurface();
    if (!surface)
        return false;
    for (ShellSurface *popup : m_popupGrabs) {
        if (popup->rootSurface() == surface || popup->hasPopupDescendant(surface))
            return true;
    }
    return false;
}

Window *WindowManager::popupGrabRoot() const
{
    if (m_popupGrabs.empty())
        return nullptr;
    const ShellSurface *root = m_popupGrabs.front();
    while (root->popupParent())
        root = root->popupParent();
    return root->window();
}

bool WindowManager::isPopupGrabMenuBar(const Window *window) const
{
    return window && window->role() == WindowRole::Panel && !m_popupGrabs.empty()
            && !m_popupGrabs.front()->popupAnchorSurface() && popupGrabRoot() == window;
}

bool WindowManager::isPopupGrabAnchor(compositor::Surface *surface) const
{
    for (; surface; surface = surface->parentSurface()) {
        for (ShellSurface *popup : m_popupGrabs) {
            if (popup->popupAnchorSurface() == surface)
                return true;
        }
    }
    return false;
}

bool WindowManager::pressReachesPopupGrabRoot(const Window *target) const
{
    return target && target->role() == WindowRole::Panel && !m_popupGrabs.empty()
            && m_popupGrabs.front()->popupAnchorSurface() && popupGrabRoot() == target;
}

void WindowManager::updatePopupKeyboard()
{
    Window *root = popupGrabRoot();
    if (root && root->focusPolicy() != FocusPolicy::NoFocus)
        root = nullptr;
    compositor::Surface *anchor = root ? m_popupGrabs.front()->popupAnchorSurface() : nullptr;
    if (root == m_popupKeyboardRoot && anchor == m_popupKeyboardSurface)
        return;

    const bool lent = m_popupKeyboardRoot && m_keyboardGrab == m_popupKeyboardRoot;
    m_popupKeyboardRoot = nullptr;
    m_popupKeyboardSurface = nullptr;
    // Lent from the grab request on: a client closes all its popups when it loses the keyboard.
    if (root && (!m_keyboardGrab || lent)) {
        setKeyboardGrab(root);
        if (m_keyboardGrab == root) {
            m_popupKeyboardRoot = root;
            if (anchor && m_seat) {
                m_popupKeyboardSurface = anchor;
                m_seat->setFocusedSurface(anchor, true);
            }
        }
    } else if (lent) {
        releaseKeyboardGrab();
    }
}

bool WindowManager::isCaptureWindow(const Window *window) const
{
    return window && layerFor(window) == StackingLayer::Capture;
}

void WindowManager::dismissPopupGrabs()
{
    // One at a time, each removed before its client is told: dismissing one can destroy the rest.
    CF_DEBUG(cfCompositor) << "dismissing" << m_popupGrabs.size() << "grabbing popup(s)";
    while (!m_popupGrabs.empty()) {
        ShellSurface *innermost = m_popupGrabs.back();
        m_popupGrabs.pop_back();
        innermost->close();
    }
    updatePopupKeyboard();
    popupGrabsChanged();
}

void WindowManager::cancelInteractions()
{
    m_eventHandler->completeDrag(ToplevelEventHandler::DragResult::Success);
    for (Window *window : m_stackingOrder) {
        if (WindowFrame *frame = window->frame())
            frame->cancelPress();
    }
}

bool WindowManager::allowsActivation() const
{
    return !m_sessionGate || m_sessionGate->allowsActivation();
}

scene::Node *WindowManager::inputRoot() const
{
    return input::inputRootFor(m_compositor, m_sessionGate);
}

Window *WindowManager::windowAt(const base::PointF &location, compositor::Surface **hitSurface,
                                base::PointF *surfaceLocation) const
{
    base::PointF localLocation;
    compositor::Surface *target =
            input::findTargetSurfaceIn(m_compositor, inputRoot(), location, &localLocation);
    if (hitSurface)
        *hitSurface = target;
    if (surfaceLocation)
        *surfaceLocation = localLocation;
    return windowForSurface(target);
}

Window *WindowManager::capturableWindowAt(const base::PointF &location) const
{
    Window *window = windowForSurface(input::findCapturedSurfaceIn(
            m_compositor, m_compositor ? m_compositor->surfaceContainer() : nullptr,
            location));
    while (window && window->isPopup() && window->transientParent())
        window = window->transientParent();
    return window;
}

Window *WindowManager::modalBlockedWindowAt(const base::PointF &location) const
{
    const bool anyModal =
            std::any_of(m_stackingOrder.begin(), m_stackingOrder.end(), [](const Window *window) {
                return isModalInEffect(window);
            });
    if (!anyModal)
        return nullptr;
    Window *target = frameAt(location);
    if (!target)
        target = windowAt(location);
    return modalTransient(target) ? target : nullptr;
}

bool WindowManager::isPopupSurface(compositor::Surface *surface) const
{
    while (surface && surface->parentSurface())
        surface = surface->parentSurface();
    Window *window = windowForSurface(surface);
    return (window && window->isPopup())
            || (surface && m_surfaceOwners.find(surface) != m_surfaceOwners.end())
            || input::isInputMethodSurface(m_compositor, surface);
}

bool WindowManager::isInputMethodPress(const base::PointF &location) const
{
    compositor::Surface *hit = nullptr;
    windowAt(location, &hit, nullptr);
    return input::isInputMethodSurface(m_compositor, hit);
}

Window *WindowManager::frameAt(const base::PointF &location, FrameArea *area) const
{
    if (area)
        *area = FrameArea::None;

    if (!allowsActivation())
        return nullptr;

    if (isPopupAt(location))
        return nullptr;

    for (auto it = m_stackingOrder.rbegin(); it != m_stackingOrder.rend(); ++it) {
        Window *window = *it;
        if (!window->isVisible())
            continue;

        WindowFrame *frame = window->frame();
        const base::PointF local = location;
        const base::Point drawn = local.toPoint() - window->presentationOffset();
        if (!window->presentationOffset().isOrigin()) {
            if ((frame && frame->inputBounds().contains(drawn))
                || (window->bounds().contains(drawn)
                    && (!window->visualNode() || window->visualNode()->acceptsInput(local))))
                return nullptr;
            continue;
        }

        if (frame && frame->inputBounds().contains(local.toPoint())) {
            const FrameArea hitArea = frame->areaAt(local);
            if (hitArea != FrameArea::None) {
                if (area)
                    *area = hitArea;
                return window;
            }
            return nullptr;
        }
        if (window->bounds().contains(local.toPoint())
            && (!window->visualNode() || window->visualNode()->acceptsInput(local)))
            return nullptr;
    }
    return nullptr;
}

bool WindowManager::isPopupAt(const base::PointF &location) const
{
    base::PointF surfaceLocation;
    return isPopupSurface(m_seat ? m_seat->pointerTargetAt(inputRoot(), location, &surfaceLocation)
                                 : input::findTargetSurfaceIn(m_compositor, inputRoot(), location,
                                                              &surfaceLocation));
}

Window *WindowManager::resizeHandleAt(const base::PointF &location, bool touch, ResizeEdge *edge) const
{
    *edge = ResizeEdge::None;
    if (!allowsActivation() || isPopupAt(location))
        return nullptr;

    for (auto it = m_stackingOrder.rbegin(); it != m_stackingOrder.rend(); ++it) {
        Window *window = *it;
        if (!window->isVisible())
            continue;

        // Checked before the window's own area: the handles reach a pixel in.
        // A window that is not drawn in place has no server resize handles.
        const bool inPlace = window->presentationOffset().isOrigin();
        const ResizeEdge hit = inPlace ? serverResizeEdgeAt(*window, m_visualStyle, location, touch)
                                       : ResizeEdge::None;
        if (hit != ResizeEdge::None) {
            *edge = hit;
            return window;
        }
        const base::PointF local = location;
        const base::Point drawn = local.toPoint() - window->presentationOffset();
        if (WindowFrame *frame = window->frame(); frame && frame->inputBounds().contains(drawn))
            return nullptr;
        if (window->bounds().contains(drawn) && takesInputAt(*window, local)
            && (!window->visualNode() || window->visualNode()->acceptsInput(local)))
            return nullptr;
    }
    return nullptr;
}

Window *WindowManager::drawnWindowAt(const base::PointF &location) const
{
    for (auto it = m_stackingOrder.rbegin(); it != m_stackingOrder.rend(); ++it) {
        Window *window = *it;
        if (!window->isVisible())
            continue;

        const base::PointF local = location;
        const base::Point drawn = local.toPoint() - window->presentationOffset();
        if (WindowFrame *frame = window->frame(); frame && frame->inputBounds().contains(drawn))
            return window;
        if (window->bounds().contains(drawn)
            && (!window->visualNode() || window->visualNode()->acceptsInput(local)))
            return window;
    }
    return nullptr;
}

bool WindowManager::hasWindow(const Window *window) const
{
    return std::find(m_stackingOrder.begin(), m_stackingOrder.end(), window)
            != m_stackingOrder.end();
}

Window *WindowManager::windowTrackingFramePress() const
{
    for (Window *window : m_stackingOrder) {
        WindowFrame *frame = window->frame();
        if (frame && frame->isTrackingPress())
            return window;
    }
    return nullptr;
}

void WindowManager::setFrameHover(Window *window)
{
    if (m_frameHover == window)
        return;
    if (m_frameHover && m_frameHover->frame())
        m_frameHover->frame()->onPointerLeave();
    m_frameHover = window;
}

bool WindowManager::onPointerMotion(input::Timestamp timestamp, const base::PointF &location)
{
    pointerMoved(location);
    if (m_tilingResize.active) {
        updateTilingResize(location);
        return true;
    }
    if (m_eventHandler->onPointerMotion(location))
        return true;

    if (Window *pressed = windowTrackingFramePress()) {
        setFrameHover(pressed);
        const base::PointF local = location;
        return pressed->frame()->onPointerMotion(timestamp, local);
    }

    if (m_seat && m_seat->pointerGrabSurface())
        return false;

    if (Window *blocked = modalBlockedWindowAt(location)) {
        m_modality.processLocatedEvent(blocked, false);
        setFrameHover(nullptr);
        return true;
    }

    input::CursorShape dividerShape = input::CursorShape::Default;
    if (tilingDividerCursorAt(location, &dividerShape)) {
        setFrameHover(nullptr);
        if (m_seat) {
            m_seat->setCompositorCursorShape(dividerShape);
            m_seat->clearPointerFocus();
        }
        return true;
    }

    ResizeEdge edge = ResizeEdge::None;
    if (resizeHandleAt(location, false, &edge)) {
        setFrameHover(nullptr);
        if (m_seat) {
            m_seat->setCompositorCursorShape(resizeCursor(edge));
            m_seat->clearPointerFocus();
        }
        return true;
    }

    Window *window = frameAt(location);
    const base::PointF frameLocation = location;
    if (m_seat)
        m_seat->setCompositorCursorShape(window ? window->frame()->cursorShapeAt(frameLocation)
                                                : input::CursorShape::Default);
    setFrameHover(window);
    if (!window)
        return false;

    if (m_seat)
        m_seat->clearPointerFocus();
    window->frame()->onPointerMotion(timestamp, frameLocation);
    return true;
}

bool WindowManager::onPointerButton(input::Timestamp timestamp, const base::PointF &location,
                                    uint32_t code, bool pressed)
{
    if (pressed) {
        // A press the session gate took never reached here to be released.
        m_consumedButtons.erase(code);
        const bool consumed = handlePointerButton(timestamp, location, code, true);
        if (consumed)
            m_consumedButtons.insert(code);
        return consumed;
    }
    const bool consumed = handlePointerButton(timestamp, location, code, false);
    return m_consumedButtons.erase(code) > 0 || consumed;
}

bool WindowManager::handlePointerButton(input::Timestamp timestamp, const base::PointF &location,
                                        uint32_t code, bool pressed)
{
    CF_DEBUG(cfInputTransitions) << "WM code" << code << (pressed ? "press" : "release")
                                << "drag-target" << m_eventHandler->draggedWindow()
                                << "frame-capture" << windowTrackingFramePress() << "hit-frame"
                                << frameAt(location);
    if (m_tilingResize.active) {
        if (!pressed)
            endTilingResize();
        return true;
    }

    if (m_eventHandler->isDragging())
        return pressed ? true : m_eventHandler->onPointerButtonReleased();

    if (Window *tracking = windowTrackingFramePress()) {
        const base::PointF local = location;
        return tracking->frame()->onPointerButton(timestamp, local, pressed);
    }

    if (!pressed)
        return false;

    if (m_seat && m_seat->pointerGrabSurface())
        return false;

    if (isInputMethodPress(location))
        return false;

    if (!m_popupGrabs.empty()) {
        compositor::Surface *hit = nullptr;
        Window *target = windowAt(location, &hit, nullptr);
        if (!isInsidePopupGrabChain(hit) && !isCaptureWindow(target) && !isPopupGrabAnchor(hit)
            && !isPopupGrabMenuBar(target)) {
            const bool reachesBar = pressReachesPopupGrabRoot(target);
            dismissPopupGrabs();
            if (!reachesBar)
                return true;
        }
    }

    if (Window *blocked = modalBlockedWindowAt(location)) {
        m_modality.processLocatedEvent(blocked, true);
        return true;
    }

    if (m_showDesktop->isActive()) {
        Window *window = drawnWindowAt(location);
        if (window && m_showDesktop->isMovedAside(window)) {
            m_showDesktop->exit(window);
            return true;
        }
    }

    // A press on a gap strip between two tiles starts resizing their split.
    if (code == BTN_LEFT && beginTilingResize(location))
        return true;

    ResizeEdge edge = ResizeEdge::None;
    if (Window *window = resizeHandleAt(location, false, &edge)) {
        activateForPress(window);
        if (!hasWindow(window))
            return true;
        window->ping();
        m_eventHandler->beginResize(window, edge, location, std::nullopt);
        return true;
    }

    if (Window *window = frameAt(location)) {
        // Activation first: a press on a frame raises its window.
        activateForPress(window);
        // Activation runs client-visible code, which can destroy the window.
        if (!hasWindow(window))
            return true;
        window->ping();
        if (m_seat)
            m_seat->clearPointerFocus();
        setFrameHover(window);
        const base::PointF local = location;
        window->frame()->onPointerButton(timestamp, local, true);
        return true;
    }

    Window *window = windowAt(location);
    activateForPress(window);
    if (window && hasWindow(window))
        window->ping();
    return false;
}

bool WindowManager::onTouchDown(input::Timestamp timestamp, int32_t id, const base::PointF &location)
{
    if (m_eventHandler->isDragging())
        return true;

    if (isInputMethodPress(location))
        return false;

    if (!m_popupGrabs.empty()) {
        compositor::Surface *hit = nullptr;
        Window *target = windowAt(location, &hit, nullptr);
        if (!isInsidePopupGrabChain(hit) && !isCaptureWindow(target) && !isPopupGrabAnchor(hit)
            && !isPopupGrabMenuBar(target)) {
            const bool reachesBar = pressReachesPopupGrabRoot(target);
            dismissPopupGrabs();
            if (!reachesBar)
                return true;
        }
    }

    if (Window *blocked = modalBlockedWindowAt(location)) {
        m_modality.processLocatedEvent(blocked, true);
        return true;
    }

    ResizeEdge edge = ResizeEdge::None;
    if (Window *window = resizeHandleAt(location, true, &edge)) {
        activateForPress(window);
        if (!hasWindow(window))
            return true;
        window->ping();
        m_eventHandler->beginResize(window, edge, location, id);
        return true;
    }

    if (Window *window = frameAt(location)) {
        activateForPress(window);
        if (!hasWindow(window))
            return true;
        window->ping();
        if (WindowFrame *frame = window->frame()) {
            m_frameTouches[id] = window;
            frame->onTouchDown(timestamp, id, location);
        }
        return true;
    }
    Window *window = windowAt(location);
    activateForPress(window);
    if (window && hasWindow(window))
        window->ping();
    return false;
}

bool WindowManager::onTouchMotion(input::Timestamp timestamp, int32_t id,
                                  const base::PointF &location)
{
    // Before the frame: a touch that started a drag moves the window from then on.
    if (m_eventHandler->onTouchMotion(id, location))
        return true;
    const auto it = m_frameTouches.find(id);
    if (it == m_frameTouches.end())
        return false;
    if (WindowFrame *frame = it->second->frame())
        frame->onTouchMotion(timestamp, id, location);
    return true;
}

bool WindowManager::onTouchUp(input::Timestamp timestamp, int32_t id)
{
    const auto it = m_frameTouches.find(id);
    Window *frameWindow = it != m_frameTouches.end() ? it->second : nullptr;
    if (frameWindow)
        m_frameTouches.erase(it);
    if (m_eventHandler->onTouchUp(id))
        return true;
    if (!frameWindow)
        return false;
    if (WindowFrame *frame = frameWindow->frame())
        frame->onTouchUp(timestamp, id);
    return true;
}

void WindowManager::onTouchCancel(input::Timestamp)
{
    m_eventHandler->onTouchCancel();
    for (const auto &[id, window] : std::exchange(m_frameTouches, {})) {
        if (hasWindow(window) && window->frame())
            window->frame()->onTouchCancel();
    }
}

bool WindowManager::onPointerAxis(input::Timestamp, const base::PointF &location, const base::PointF &, bool)
{
    if (m_eventHandler->isDragging())
        return true;
    if (m_seat && m_seat->pointerGrabSurface())
        return false;
    return modalBlockedWindowAt(location) != nullptr;
}

bool WindowManager::onPointerAxisStop(input::Timestamp, const base::PointF &location)
{
    if (m_eventHandler->isDragging())
        return true;
    if (m_seat && m_seat->pointerGrabSurface())
        return false;
    return modalBlockedWindowAt(location) != nullptr;
}

bool WindowManager::onKey(input::Timestamp, uint32_t evdevCode, bool pressed)
{
    if (!allowsActivation())
        return false;
    if (pressed && !m_keyboardGrab) {
        if (Window *active = m_activation.activeWindow())
            active->ping();
    }
    if (!m_eventHandler->isDragging())
        return false;
    if (pressed)
        m_eventHandler->onKeyPressed(evdevCode);
    // A client must never see a release whose press it did not get.
    return true;
}

void WindowManager::onWindowActivated(Window *gainedActive, Window *)
{
    if (m_keyboardGrab
        && (m_keyboardGrab->role() == WindowRole::Picker || m_keyboardGrab == m_popupKeyboardRoot))
        m_keyboardGrab = nullptr;
    if (m_seat && !m_keyboardGrab)
        m_seat->setFocusedSurface(gainedActive ? gainedActive->rootSurface() : nullptr);
    activeWindowChanged(gainedActive);
}

} // namespace cutefish::wm
