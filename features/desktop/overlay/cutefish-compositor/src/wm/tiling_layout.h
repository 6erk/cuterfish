// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_WM_TILING_LAYOUT_H_
#define CUTEFISH_WM_TILING_LAYOUT_H_

#include <cstdint>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include "base/geometry.h"

namespace cutefish::wm {

// The space kept around the tiled area and between two tiles, in logical px.
// It matches the side margin of Cutefish's floating menu bar.
inline constexpr int kTilingGap = 8;

struct TilingCell {
    uint64_t windowId = 0;
    base::Rect rect;
};

// The gap strip between the two visible children of a split, in output
// coordinates. Dragging the strip changes the split's ratio.
struct TilingDivider {
    uint64_t splitId = 0;
    // True while the children sit side by side and the divider is vertical.
    bool horizontal = false;
    // The gap strip and the rectangle of the split it belongs to.
    base::Rect rect;
    base::Rect parent;
    // Filled by the window manager; the layout itself is output-agnostic.
    base::Rect output;
};

// The tiling tree of one output. Leaves hold window ids, splits divide their
// rectangle between two children either side by side (horizontal) or stacked
// (vertical), by `ratio` for the first child. A window that is minimized,
// hidden or fullscreen keeps its leaf: its space is given to its sibling while
// it is away, and it returns to its cell when it is shown again.
class TilingLayout
{
public:
    enum class Side { Left, Right, Top, Bottom };
    // Preferred outer size of a window for the layout's proportions. Empty
    // falls back to equal shares.
    using PreferredSize = std::function<base::Size(uint64_t)>;

    TilingLayout();
    ~TilingLayout();
    TilingLayout(TilingLayout&&) noexcept;
    TilingLayout& operator=(TilingLayout&&) noexcept;
    TilingLayout(const TilingLayout&) = delete;
    TilingLayout& operator=(const TilingLayout&) = delete;

    // The balanced default: a grid with shares from the windows' preferred
    // sizes, the last row holding the windows that are left and spanning the
    // full width.
    static TilingLayout defaultFor(const std::vector<uint64_t>& order,
                                   const PreferredSize& preferred = {});

    // A snap shape: `pinned` takes the full height (left or right) and `others`
    // are stacked in the other half, with shares from the preferred sizes.
    // With no others the pinned window has the whole area.
    static TilingLayout sideBySide(uint64_t pinned, const std::vector<uint64_t>& others,
                                   bool pinnedFirst, const PreferredSize& preferred = {});
    // `pinned` takes the top row at full width; `others` share the bottom row.
    // With no others the pinned window has the whole area.
    static TilingLayout topRow(uint64_t pinned, const std::vector<uint64_t>& others,
                               const PreferredSize& preferred = {});

    // Updates the preferred-size lookup used for new splits and inserts. The
    // ratios of existing splits stay as they are.
    void setPreferredSizeLookup(PreferredSize preferred) { m_preferred = std::move(preferred); }

    bool empty() const;
    size_t size() const;
    bool contains(uint64_t windowId) const;
    std::vector<uint64_t> ids() const;

    // The rectangles of the visible windows, in the order of the tree. `bounds`
    // is the area the tiles cover with the outer margin already removed;
    // `gap` is kept between tiles. Dividers between two visible subtrees are
    // reported in output coordinates, so `bounds` must be in output coordinates.
    std::vector<TilingCell> cells(const base::Rect& bounds, int gap,
                                  const std::function<bool(uint64_t)>& visible,
                                  std::vector<TilingDivider>* dividers = nullptr) const;

    double ratio(uint64_t splitId) const;
    bool setRatio(uint64_t splitId, double ratio);

    // Swaps the cells of two windows.
    bool swap(uint64_t a, uint64_t b);
    // Takes the window out of the tree; its sibling takes the split's space.
    bool remove(uint64_t windowId);
    // Adds a window by splitting the largest leaf along its longer side.
    bool insert(uint64_t windowId);
    // Moves `moved` beside `target`, splitting `target`'s cell on that side.
    // The old cell of `moved` collapses.
    bool moveBeside(uint64_t moved, uint64_t target, Side side);

    static constexpr double kMinRatio = 0.1;
    static constexpr double kMaxRatio = 0.9;

private:
    struct Node;

    uint64_t allocateSplitId() { return m_nextSplitId++; }
    static std::unique_ptr<Node> makeLeaf(uint64_t windowId);
    static std::unique_ptr<Node> makeSplit(std::unique_ptr<Node> first, std::unique_ptr<Node> second,
                                           bool horizontal, double ratio, uint64_t splitId);
    static size_t visibleCount(const Node& node, const std::function<bool(uint64_t)>& visible);
    static void collectCells(const Node& node, const base::Rect& rect, int gap,
                             const std::function<bool(uint64_t)>& visible,
                             std::vector<TilingCell>& cells,
                             std::vector<TilingDivider>* dividers);
    static bool containsId(const Node& node, uint64_t windowId);
    static void collectIds(const Node& node, std::vector<uint64_t>& out);
    static const Node* findLeaf(const Node& node, uint64_t windowId);
    static Node* findLeaf(Node& node, uint64_t windowId);
    static double ratioFor(const Node& node, uint64_t splitId);
    static bool setRatioFor(Node& node, uint64_t splitId, double ratio);
    static bool swapIn(Node& node, uint64_t a, uint64_t b);
    static bool removeId(std::unique_ptr<Node>& node, uint64_t windowId);
    static void chooseLeaf(Node& node, const base::Rect& rect, int gap, Node** best,
                           base::Rect* bestRect, double* bestArea);
    static std::unique_ptr<Node> makeWeightedSplit(const std::vector<uint64_t>& order,
                                                   bool horizontal, uint64_t& nextSplitId,
                                                   const PreferredSize& preferred);
    static double preferredExtent(uint64_t windowId, bool horizontal,
                                  const PreferredSize& preferred);
    static double splitRatio(double firstWeight, double secondWeight);
    static double rangeWeight(const std::vector<uint64_t>& order, size_t begin, size_t end,
                              bool horizontal, bool maxOnly, const PreferredSize& preferred);

    std::unique_ptr<Node> m_root;
    uint64_t m_nextSplitId = 1;
    PreferredSize m_preferred;
};

} // namespace cutefish::wm

#endif // CUTEFISH_WM_TILING_LAYOUT_H_
