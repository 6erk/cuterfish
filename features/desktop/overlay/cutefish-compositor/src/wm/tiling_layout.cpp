// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "wm/tiling_layout.h"

#include <algorithm>
#include <cmath>

namespace cutefish::wm {

struct TilingLayout::Node {
    bool leaf = true;
    // An equal-share split: its ratio is computed from the leaf counts and the
    // gaps at layout time, so every leaf gets the same size. setRatio() clears
    // it when the user drags the divider.
    bool equal = false;
    // Number of equal shares this subtree stands for in its parent's equal
    // split: one per leaf for a column/row split, one per row for the row
    // stack (a row with fewer windows is still one row high).
    int units = 1;
    uint64_t windowId = 0;
    bool horizontal = false;
    double ratio = 0.5;
    uint64_t splitId = 0;
    std::unique_ptr<Node> first;
    std::unique_ptr<Node> second;
};

TilingLayout::TilingLayout() = default;
TilingLayout::~TilingLayout() = default;
TilingLayout::TilingLayout(TilingLayout&&) noexcept = default;
TilingLayout& TilingLayout::operator=(TilingLayout&&) noexcept = default;

std::unique_ptr<TilingLayout::Node> TilingLayout::cloneNode(const Node* node)
{
    if (!node)
        return nullptr;
    auto copy = std::make_unique<Node>();
    copy->leaf = node->leaf;
    copy->equal = node->equal;
    copy->units = node->units;
    copy->windowId = node->windowId;
    copy->horizontal = node->horizontal;
    copy->ratio = node->ratio;
    copy->splitId = node->splitId;
    copy->first = cloneNode(node->first.get());
    copy->second = cloneNode(node->second.get());
    return copy;
}

TilingLayout::TilingLayout(const TilingLayout& other)
    : m_root(cloneNode(other.m_root.get()))
    , m_nextSplitId(other.m_nextSplitId)
{
}

TilingLayout& TilingLayout::operator=(const TilingLayout& other)
{
    if (this == &other)
        return *this;
    m_root = cloneNode(other.m_root.get());
    m_nextSplitId = other.m_nextSplitId;
    return *this;
}

std::unique_ptr<TilingLayout::Node> TilingLayout::makeLeaf(uint64_t windowId)
{
    auto node = std::make_unique<Node>();
    node->leaf = true;
    node->windowId = windowId;
    return node;
}

std::unique_ptr<TilingLayout::Node> TilingLayout::makeSplit(std::unique_ptr<Node> first,
                                                            std::unique_ptr<Node> second,
                                                            bool horizontal, double ratio,
                                                            uint64_t splitId)
{
    auto node = std::make_unique<Node>();
    node->leaf = false;
    node->horizontal = horizontal;
    node->ratio = ratio;
    node->splitId = splitId;
    node->first = std::move(first);
    node->second = std::move(second);
    return node;
}

std::unique_ptr<TilingLayout::Node> TilingLayout::makeEqualSplit(const std::vector<uint64_t>& order,
                                                                 size_t begin, size_t end,
                                                                 bool horizontal,
                                                                 uint64_t& nextSplitId)
{
    const size_t leaves = end - begin;
    if (leaves == 0)
        return nullptr;
    if (leaves == 1)
        return makeLeaf(order[begin]);
    const size_t mid = begin + leaves / 2;
    std::unique_ptr<Node> first = makeEqualSplit(order, begin, mid, horizontal, nextSplitId);
    std::unique_ptr<Node> second = makeEqualSplit(order, mid, end, horizontal, nextSplitId);
    const int units = first->units + second->units;
    std::unique_ptr<Node> node = makeSplit(std::move(first), std::move(second), horizontal,
                                           double(mid - begin) / double(leaves), nextSplitId++);
    node->equal = true;
    node->units = units;
    return node;
}

double TilingLayout::equalRatio(const Node& node, int extent, int gap)
{
    if (node.leaf)
        return 0.5;
    const int first = node.first->units;
    const int total = first + node.second->units;
    const int usable = extent - gap;
    if (total <= 1 || usable <= 1)
        return 0.5;
    // Leave one gap between every two neighbouring shares. The first subtree
    // gets its shares plus its own inner gaps, so all shares end up equal.
    const double share = std::max(0.0, double(extent - (total - 1) * gap)) / double(total);
    const double firstExtent = double(first) * share + double(first - 1) * gap;
    return std::clamp(firstExtent / double(usable), 0.01, 0.99);
}

const char* tilingModeKey(TilingMode mode)
{
    switch (mode) {
    case TilingMode::Grid:
        return "grid";
    case TilingMode::Columns:
        return "columns";
    case TilingMode::Rows:
        return "rows";
    case TilingMode::MainStack:
        return "main-stack";
    }
    return "grid";
}

bool tilingModeFromKey(const std::string& key, TilingMode* mode)
{
    if (key == "grid")
        *mode = TilingMode::Grid;
    else if (key == "columns")
        *mode = TilingMode::Columns;
    else if (key == "rows")
        *mode = TilingMode::Rows;
    else if (key == "main-stack")
        *mode = TilingMode::MainStack;
    else
        return false;
    return true;
}

TilingLayout TilingLayout::forMode(TilingMode mode, const std::vector<uint64_t>& order)
{
    TilingLayout layout;
    const size_t count = order.size();
    if (count == 0)
        return layout;

    if (mode == TilingMode::Columns) {
        layout.m_root = makeEqualSplit(order, 0, count, true, layout.m_nextSplitId);
        return layout;
    }
    if (mode == TilingMode::Rows) {
        layout.m_root = makeEqualSplit(order, 0, count, false, layout.m_nextSplitId);
        return layout;
    }
    if (mode == TilingMode::MainStack) {
        if (count == 1) {
            layout.m_root = makeLeaf(order[0]);
            return layout;
        }
        const std::vector<uint64_t> others(order.begin() + 1, order.end());
        return sideBySide(order[0], others, true);
    }

    size_t cols = count <= 1 ? 1 : (count <= 4 ? 2 : (count <= 9 ? 3 : 4));
    // An even count that divides into a near-square grid (2, 4, 6, 8, 12 ...)
    // uses it, so every tile has the same size; 8 windows are a 4 x 2 grid
    // instead of three columns with a last row of two wider tiles.
    if (count >= 6 && count % 2 == 0) {
        for (size_t candidate = size_t(std::ceil(std::sqrt(double(count))));
             candidate <= count / 2; ++candidate) {
            if (count % candidate == 0) {
                cols = candidate;
                break;
            }
        }
    }
    const size_t rows = (count + cols - 1) / cols;

    // Each row is a horizontal split with equal shares. A full row holds the
    // same number of leaves as every other full row; only an odd count's last
    // row is wider per tile, because it spans the whole width.
    std::vector<std::unique_ptr<Node>> rowNodes;
    rowNodes.reserve(rows);
    for (size_t row = 0; row < rows; ++row) {
        const size_t begin = row * cols;
        const size_t end = std::min(count, begin + cols);
        std::unique_ptr<Node> node = makeEqualSplit(order, begin, end, true, layout.m_nextSplitId);
        // A row is one share high even when its last row holds fewer windows.
        node->units = 1;
        rowNodes.push_back(std::move(node));
    }

    // The rows are stacked with equal heights, split by row count and gaps so
    // three rows are equal thirds rather than halves of halves.
    std::function<std::unique_ptr<Node>(size_t, size_t)> buildRows
            = [&](size_t from, size_t to) -> std::unique_ptr<Node> {
        if (to - from == 1)
            return std::move(rowNodes[from]);
        const size_t mid = from + (to - from) / 2;
        std::unique_ptr<Node> first = buildRows(from, mid);
        std::unique_ptr<Node> second = buildRows(mid, to);
        const double ratio = double(mid - from) / double(to - from);
        const int units = first->units + second->units;
        std::unique_ptr<Node> node = makeSplit(std::move(first), std::move(second), false, ratio,
                                               layout.m_nextSplitId++);
        node->equal = true;
        node->units = units;
        return node;
    };
    layout.m_root = buildRows(0, rowNodes.size());
    return layout;
}

TilingLayout TilingLayout::defaultFor(const std::vector<uint64_t>& order)
{
    return forMode(TilingMode::Grid, order);
}

TilingLayout TilingLayout::sideBySide(uint64_t pinned, const std::vector<uint64_t>& others,
                                      bool pinnedFirst)
{
    TilingLayout layout;
    if (others.empty()) {
        layout.m_root = makeLeaf(pinned);
        return layout;
    }
    // Half for the pinned window, half shared equally by the others: two
    // windows are a 50/50 split, never a weighted one.
    std::unique_ptr<Node> pinnedNode = makeLeaf(pinned);
    std::unique_ptr<Node> othersNode = makeEqualSplit(others, 0, others.size(), false,
                                                      layout.m_nextSplitId);
    const uint64_t splitId = layout.allocateSplitId();
    layout.m_root = pinnedFirst
            ? makeSplit(std::move(pinnedNode), std::move(othersNode), true, 0.5, splitId)
            : makeSplit(std::move(othersNode), std::move(pinnedNode), true, 0.5, splitId);
    return layout;
}

TilingLayout TilingLayout::topRow(uint64_t pinned, const std::vector<uint64_t>& others)
{
    TilingLayout layout;
    if (others.empty()) {
        layout.m_root = makeLeaf(pinned);
        return layout;
    }
    std::unique_ptr<Node> othersNode = makeEqualSplit(others, 0, others.size(), true,
                                                      layout.m_nextSplitId);
    const uint64_t splitId = layout.allocateSplitId();
    layout.m_root = makeSplit(makeLeaf(pinned), std::move(othersNode), false, 0.5, splitId);
    return layout;
}

TilingLayout TilingLayout::bottomRow(uint64_t pinned, const std::vector<uint64_t>& others)
{
    TilingLayout layout;
    if (others.empty()) {
        layout.m_root = makeLeaf(pinned);
        return layout;
    }
    std::unique_ptr<Node> othersNode = makeEqualSplit(others, 0, others.size(), true,
                                                      layout.m_nextSplitId);
    const uint64_t splitId = layout.allocateSplitId();
    layout.m_root = makeSplit(std::move(othersNode), makeLeaf(pinned), false, 0.5, splitId);
    return layout;
}

TilingLayout TilingLayout::pinnedTo(Side side, uint64_t pinned, const std::vector<uint64_t>& others)
{
    switch (side) {
    case Side::Left:
        return sideBySide(pinned, others, true);
    case Side::Right:
        return sideBySide(pinned, others, false);
    case Side::Top:
        return topRow(pinned, others);
    case Side::Bottom:
        return bottomRow(pinned, others);
    }
    return TilingLayout();
}

bool TilingLayout::empty() const
{
    return !m_root;
}

size_t TilingLayout::size() const
{
    std::vector<uint64_t> out;
    if (m_root)
        collectIds(*m_root, out);
    return out.size();
}

bool TilingLayout::contains(uint64_t windowId) const
{
    return m_root && containsId(*m_root, windowId);
}

std::vector<uint64_t> TilingLayout::ids() const
{
    std::vector<uint64_t> out;
    if (m_root)
        collectIds(*m_root, out);
    return out;
}

void TilingLayout::collectIds(const Node& node, std::vector<uint64_t>& out)
{
    if (node.leaf) {
        out.push_back(node.windowId);
        return;
    }
    collectIds(*node.first, out);
    collectIds(*node.second, out);
}

bool TilingLayout::containsId(const Node& node, uint64_t windowId)
{
    if (node.leaf)
        return node.windowId == windowId;
    return containsId(*node.first, windowId) || containsId(*node.second, windowId);
}

bool TilingLayout::assignIds(Node& node, const std::vector<uint64_t>& order, size_t& index)
{
    if (node.leaf) {
        if (index >= order.size())
            return false;
        node.windowId = order[index++];
        return true;
    }
    return assignIds(*node.first, order, index) && assignIds(*node.second, order, index);
}

bool TilingLayout::reorder(const std::vector<uint64_t>& order)
{
    if (!m_root)
        return false;
    const std::vector<uint64_t> current = ids();
    if (order.size() != current.size())
        return false;
    std::vector<uint64_t> a = current;
    std::vector<uint64_t> b = order;
    std::sort(a.begin(), a.end());
    std::sort(b.begin(), b.end());
    if (a != b)
        return false;
    size_t index = 0;
    return assignIds(*m_root, order, index) && index == order.size();
}

const TilingLayout::Node* TilingLayout::findLeaf(const Node& node, uint64_t windowId)
{
    if (node.leaf)
        return node.windowId == windowId ? &node : nullptr;
    if (const Node* found = findLeaf(*node.first, windowId))
        return found;
    return findLeaf(*node.second, windowId);
}

TilingLayout::Node* TilingLayout::findLeaf(Node& node, uint64_t windowId)
{
    if (node.leaf)
        return node.windowId == windowId ? &node : nullptr;
    if (Node* found = findLeaf(*node.first, windowId))
        return found;
    return findLeaf(*node.second, windowId);
}

size_t TilingLayout::visibleCount(const Node& node, const std::function<bool(uint64_t)>& visible)
{
    if (node.leaf)
        return visible(node.windowId) ? 1 : 0;
    return visibleCount(*node.first, visible) + visibleCount(*node.second, visible);
}

void TilingLayout::collectCells(const Node& node, const base::Rect& rect, int gap,
                                const std::function<bool(uint64_t)>& visible,
                                std::vector<TilingCell>& cells,
                                std::vector<TilingDivider>* dividers)
{
    if (node.leaf) {
        if (visible(node.windowId))
            cells.push_back(TilingCell {node.windowId, rect});
        return;
    }

    const size_t firstVisible = visibleCount(*node.first, visible);
    const size_t secondVisible = visibleCount(*node.second, visible);
    if (firstVisible == 0 && secondVisible == 0)
        return;
    if (firstVisible == 0) {
        collectCells(*node.second, rect, gap, visible, cells, dividers);
        return;
    }
    if (secondVisible == 0) {
        collectCells(*node.first, rect, gap, visible, cells, dividers);
        return;
    }

    // Only setRatio() clamps a user drag. An equal-share split gets its ratio
    // from the leaf counts and the gaps so every tile has the same size.
    const int extent = node.horizontal ? rect.width() : rect.height();
    const double ratio = node.equal ? equalRatio(node, extent, gap)
                                    : std::clamp(node.ratio, 0.01, 0.99);
    base::Rect firstRect;
    base::Rect secondRect;
    base::Rect dividerRect;
    if (node.horizontal) {
        const int usable = rect.width() - gap;
        if (usable <= 1)
            return;
        int firstSize = int(std::lround(double(usable) * ratio));
        firstSize = std::clamp(firstSize, 1, usable - 1);
        firstRect = base::Rect(rect.x(), rect.y(), firstSize, rect.height());
        secondRect = base::Rect(rect.x() + firstSize + gap, rect.y(), usable - firstSize, rect.height());
        dividerRect = base::Rect(rect.x() + firstSize, rect.y(), gap, rect.height());
    } else {
        const int usable = rect.height() - gap;
        if (usable <= 1)
            return;
        int firstSize = int(std::lround(double(usable) * ratio));
        firstSize = std::clamp(firstSize, 1, usable - 1);
        firstRect = base::Rect(rect.x(), rect.y(), rect.width(), firstSize);
        secondRect = base::Rect(rect.x(), rect.y() + firstSize + gap, rect.width(), usable - firstSize);
        dividerRect = base::Rect(rect.x(), rect.y() + firstSize, rect.width(), gap);
    }
    if (dividers)
        dividers->push_back(TilingDivider {node.splitId, node.horizontal, dividerRect, rect, base::Rect()});
    collectCells(*node.first, firstRect, gap, visible, cells, dividers);
    collectCells(*node.second, secondRect, gap, visible, cells, dividers);
}

std::vector<TilingCell> TilingLayout::cells(const base::Rect& bounds, int gap,
                                            const std::function<bool(uint64_t)>& visible,
                                            std::vector<TilingDivider>* dividers) const
{
    std::vector<TilingCell> out;
    if (!m_root || bounds.width() <= 0 || bounds.height() <= 0)
        return out;
    collectCells(*m_root, bounds, gap, visible, out, dividers);
    return out;
}

double TilingLayout::ratioFor(const Node& node, uint64_t splitId)
{
    if (node.leaf)
        return 0;
    if (node.splitId == splitId)
        return node.ratio;
    if (const double found = ratioFor(*node.first, splitId); found > 0)
        return found;
    return ratioFor(*node.second, splitId);
}

double TilingLayout::ratio(uint64_t splitId) const
{
    return m_root ? ratioFor(*m_root, splitId) : 0;
}

bool TilingLayout::setRatioFor(Node& node, uint64_t splitId, double ratio)
{
    if (node.leaf)
        return false;
    if (node.splitId == splitId) {
        node.equal = false;
        node.ratio = ratio;
        return true;
    }
    return setRatioFor(*node.first, splitId, ratio) || setRatioFor(*node.second, splitId, ratio);
}

bool TilingLayout::setRatio(uint64_t splitId, double ratio)
{
    if (!m_root)
        return false;
    return setRatioFor(*m_root, splitId, std::clamp(ratio, kMinRatio, kMaxRatio));
}

bool TilingLayout::swapIn(Node& node, uint64_t a, uint64_t b)
{
    Node* first = findLeaf(node, a);
    Node* second = findLeaf(node, b);
    if (!first || !second)
        return false;
    std::swap(first->windowId, second->windowId);
    return true;
}

bool TilingLayout::swap(uint64_t a, uint64_t b)
{
    if (!m_root || a == b)
        return false;
    return swapIn(*m_root, a, b);
}

bool TilingLayout::removeId(std::unique_ptr<Node>& node, uint64_t windowId)
{
    if (!node)
        return false;
    if (node->leaf) {
        if (node->windowId != windowId)
            return false;
        node.reset();
        return true;
    }
    if (removeId(node->first, windowId)) {
        if (!node->first)
            node = std::move(node->second);
        else if (!node->second)
            node = std::move(node->first);
        return true;
    }
    if (removeId(node->second, windowId)) {
        if (!node->second)
            node = std::move(node->first);
        else if (!node->first)
            node = std::move(node->second);
        return true;
    }
    return false;
}

bool TilingLayout::remove(uint64_t windowId)
{
    return removeId(m_root, windowId);
}

void TilingLayout::chooseLeaf(Node& node, const base::Rect& rect, int gap, Node** best,
                              base::Rect* bestRect, double* bestArea)
{
    if (node.leaf) {
        const double area = double(rect.width()) * double(rect.height());
        if (!*best || area > *bestArea) {
            *best = &node;
            *bestRect = rect;
            *bestArea = area;
        }
        return;
    }
    const int extent = node.horizontal ? rect.width() : rect.height();
    const double ratio = node.equal ? equalRatio(node, extent, gap)
                                    : std::clamp(node.ratio, 0.01, 0.99);
    if (node.horizontal) {
        const int usable = rect.width() - gap;
        if (usable <= 1)
            return;
        int firstSize = std::clamp(int(std::lround(double(usable) * ratio)), 1, usable - 1);
        chooseLeaf(*node.first, base::Rect(rect.x(), rect.y(), firstSize, rect.height()), gap, best,
                   bestRect, bestArea);
        chooseLeaf(*node.second,
                   base::Rect(rect.x() + firstSize + gap, rect.y(), usable - firstSize, rect.height()),
                   gap, best, bestRect, bestArea);
    } else {
        const int usable = rect.height() - gap;
        if (usable <= 1)
            return;
        int firstSize = std::clamp(int(std::lround(double(usable) * ratio)), 1, usable - 1);
        chooseLeaf(*node.first, base::Rect(rect.x(), rect.y(), rect.width(), firstSize), gap, best,
                   bestRect, bestArea);
        chooseLeaf(*node.second,
                   base::Rect(rect.x(), rect.y() + firstSize + gap, rect.width(), usable - firstSize),
                   gap, best, bestRect, bestArea);
    }
}

bool TilingLayout::insert(uint64_t windowId)
{
    if (contains(windowId))
        return false;
    if (!m_root) {
        m_root = makeLeaf(windowId);
        return true;
    }
    Node* leaf = nullptr;
    base::Rect leafRect;
    double leafArea = 0;
    chooseLeaf(*m_root, base::Rect(0, 0, 1000, 1000), 0, &leaf, &leafRect, &leafArea);
    if (!leaf)
        return false;
    // The leaf becomes the first child of a new split along its longer side.
    const uint64_t existing = leaf->windowId;
    const bool horizontal = leafRect.width() >= leafRect.height();
    leaf->leaf = false;
    leaf->windowId = 0;
    leaf->horizontal = horizontal;
    leaf->ratio = 0.5;
    leaf->splitId = allocateSplitId();
    leaf->first = makeLeaf(existing);
    leaf->second = makeLeaf(windowId);
    return true;
}

bool TilingLayout::moveBeside(uint64_t moved, uint64_t target, Side side)
{
    if (!m_root || moved == target || !contains(moved) || !contains(target))
        return false;
    if (!remove(moved) || !m_root)
        return false;
    Node* leaf = findLeaf(*m_root, target);
    if (!leaf)
        return false;
    const bool horizontal = side == Side::Left || side == Side::Right;
    const bool before = side == Side::Left || side == Side::Top;
    leaf->leaf = false;
    leaf->windowId = 0;
    leaf->horizontal = horizontal;
    leaf->ratio = 0.5;
    leaf->splitId = allocateSplitId();
    if (before) {
        leaf->first = makeLeaf(moved);
        leaf->second = makeLeaf(target);
    } else {
        leaf->first = makeLeaf(target);
        leaf->second = makeLeaf(moved);
    }
    return true;
}

} // namespace cutefish::wm
