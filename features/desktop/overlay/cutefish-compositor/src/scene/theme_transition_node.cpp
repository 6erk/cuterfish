// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "scene/theme_transition_node.h"

#include <algorithm>
#include <chrono>
#include <cmath>

#include "render/renderer.h"

namespace cutefish::scene {

ThemeTransitionNode::ThemeTransitionNode(std::function<int64_t()> clock)
    : Node("theme-transition")
    , m_now(clock ? std::move(clock) : [] {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::steady_clock::now().time_since_epoch())
                .count();
    })
{
}

void ThemeTransitionNode::start(Outputs outgoing, const base::PointF &origin, int durationMs)
{
    if (outgoing.empty()) {
        finish();
        return;
    }
    m_outputs = std::move(outgoing);
    m_origin = origin;
    m_started = -1;
    m_durationMs = std::max(1, durationMs);
    notifyChanged();
}

void ThemeTransitionNode::finish() const
{
    if (m_outputs.empty() && m_started < 0)
        return;
    m_outputs.clear();
    m_started = -1;
    notifyChanged();
}

void ThemeTransitionNode::render(render::Renderer &renderer) const
{
    if (!isActive() || !isVisible() || renderer.capturing)
        return;

    const int64_t now = m_now();
    if (m_started < 0)
        m_started = now;
    const double progress = double(now - m_started) / double(m_durationMs);
    if (progress >= 1.0) {
        finish();
        return;
    }

    const auto &context = renderer.outputContext();
    const auto it = m_outputs.find(context.outputId);
    if (it == m_outputs.end() || !it->second)
        return;

    const base::Rect viewport =
            context.logicalViewport.isEmpty() ? absoluteGeometry() : context.logicalViewport;
    if (viewport.isEmpty())
        return;
    base::PointF origin = m_origin;
    if (!base::RectF(viewport).contains(origin))
        origin = base::RectF(viewport).center();

    // The front must pass every corner even at its most deeply indented lobe.
    const auto cornerDistance = [&origin](double x, double y) {
        return std::hypot(x - origin.x(), (y - origin.y()) * 0.94);
    };
    const double farthest =
            std::max({cornerDistance(viewport.left(), viewport.top()),
                      cornerDistance(viewport.right(), viewport.top()),
                      cornerDistance(viewport.left(), viewport.bottom()),
                      cornerDistance(viewport.right(), viewport.bottom())});
    const double t = std::clamp(progress, 0.0, 1.0);
    // Snappy start, soft landing. Quadratic ease-out keeps the gooey front
    // visibly moving for about 300 ms of the 420 ms, so the fingers and wet
    // rim have time to read without the switch feeling slow.
    const double eased = 1.0 - (1.0 - t) * (1.0 - t);
    const float radius = float((farthest * 1.38 + 100.0) * eased);

    renderer.drawGooReveal(it->second.get(), base::RectF(viewport), origin, radius, 1.0f);
    // The front moves every frame even when no client redraws.
    notifyChanged();
}

void ThemeTransitionNode::releaseRenderResources()
{
    m_outputs.clear();
    m_started = -1;
    Node::releaseRenderResources();
}

} // namespace cutefish::scene
