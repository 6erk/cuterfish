// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SCENE_THEME_TRANSITION_NODE_H_
#define CUTEFISH_SCENE_THEME_TRANSITION_NODE_H_

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>

#include "base/geometry.h"
#include "scene/node.h"

namespace cutefish::scene {

// Covers the freshly painted theme with one outgoing frame per output, and
// clears it away from the point where the theme switch was triggered with an
// organic, gooey expanding front. The new theme is painted live underneath
// the node, so clients that restyle a moment later are already current as the
// front reaches them. It never scales or blurs the frame; one masked quad per
// output is drawn per frame.
class ThemeTransitionNode : public Node
{
public:
    using Outputs = std::map<std::string, std::unique_ptr<render::Texture>>;

    static constexpr int kDurationMs = 420;

    explicit ThemeTransitionNode(std::function<int64_t()> clock = {});

    // `origin` is the trigger point in logical output coordinates. Outputs
    // that do not contain it spread from their own centre.
    void start(Outputs outgoing, const base::PointF &origin, int durationMs = kDurationMs);

    bool isActive() const { return !m_outputs.empty(); }

    void cancel() { finish(); }

    void render(render::Renderer &renderer) const override;

    Content content() const override { return isActive() ? Content::Translucent : Content::None; }

    bool paintsSubtree() const override { return isActive(); }

    bool requiresFullRepaint() const override { return isActive(); }

    bool acceptsInput(const base::PointF &) const override { return false; }

    void releaseRenderResources() override;

private:
    void finish() const;

    mutable Outputs m_outputs;
    base::PointF m_origin;
    std::function<int64_t()> m_now;
    mutable int64_t m_started = -1;
    int m_durationMs = kDurationMs;
};

} // namespace cutefish::scene

#endif // CUTEFISH_SCENE_THEME_TRANSITION_NODE_H_
