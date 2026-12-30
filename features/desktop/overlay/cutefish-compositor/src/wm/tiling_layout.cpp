// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "wm/tiling_layout.h"

#include <algorithm>
#include <cmath>

namespace cutefish::wm {

struct TilingLayout::Node {
    bool leaf = true;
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

double TilingLayout::preferredExtent(uint64_t windowId, bool horizontal,
                                     const PreferredSize& preferred)
{
    if (!preferred)
        return 1.0;
    const base::Size size = preferred(windowId);
    const double extent = horizontal ? double(size.width()) : double(size.height());
    return extent > 0 ? extent : 1.0;
}

double TilingLayout::splitRatio(double firstWeight, double secondWeight)
{
    if (!(firstWeight > 0) || !(secondWeight > 0))
        return 0.5;
    return std::clamp(firstWeight / (firstWeight + secondWeight), 0.2, 0.8);
}

double TilingLayout::rangeWeight(const std::vector<uint64_t>& order, size_t begin, size_t end,
                                 bool horizontal, bool maxOnly, const PreferredSize& preferred)
{
    double weight = 0.0;
    for (size_t i = begin; i < end; ++i) {
        const double extent = preferredExtent(order[i], horizontal, preferred);
        weight = maxOnly ? std::max(weight, extent) : weight + extent;
    }
    return weight > 0 ? weight : 1.0;
}

TilingLayout TilingLayout::defaultFor(const std::vector<uint64_t>& order,
                                      const PreferredSize& preferred)
{
    TilingLayout layout;
    layout.m_preferred = preferred;
    const size_t count = order.size();
    if (count == 0)
        return layout;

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

    // A balanced binary split keeps every cell exactly equal when the count
    // divides evenly: a 4-window grid splits into two halves of two, and an
    // 8-window grid into four columns over two rows, with exact 0.5 ratios and
    // no accumulated rounding drift between tiles.
    const auto halves = [](size_t begin, size_t end) { return begin + (end - begin) / 2; };

    // Each row is a horizontal split with equal shares.
    std::vector<std::unique_ptr<Node>> rowNodes;
    rowNodes.reserve(rows);
    for (size_t row = 0; row < rows; ++row) {
        const size_t begin = row * cols;
        const size_t end = std::min(count, begin + cols);
        std::function<std::unique_ptr<Node>(size_t, size_t)> buildRow
                = [&](size_t from, size_t to) -> std::unique_ptr<Node> {
            if (to - from == 1)
                return makeLeaf(order[from]);
            const size_t mid = halves(from, to);
            std::unique_ptr<Node> first = buildRow(from, mid);
            std::unique_ptr<Node> second = buildRow(mid, to);
            const double ratio = splitRatio(rangeWeight(order, from, mid, true, false, preferred),
                                            rangeWeight(order, mid, to, true, false, preferred));
            return makeSplit(std::move(first), std::move(second), true, ratio,
                             layout.m_nextSplitId++);
        };
        rowNodes.push_back(buildRow(begin, end));
    }

    // The rows are stacked vertically with equal shares.
    std::function<std::unique_ptr<Node>(size_t, size_t)> buildRows
            = [&](size_t from, size_t to) -> std::unique_ptr<Node> {
        if (to - from == 1)
            return std::move(rowNodes[from]);
        const size_t mid = halves(from, to);
        std::unique_ptr<Node> first = buildRows(from, mid);
        std::unique_ptr<Node> second = buildRows(mid, to);
        const double firstWeight = rangeWeight(order, from * cols,
                                               std::min(count, mid * cols), false, true, preferred);
        const double secondWeight = rangeWeight(order, mid * cols,
                                                std::min(count, to * cols), false, true, preferred);
        const double ratio = splitRatio(firstWeight, secondWeight);
        return makeSplit(std::move(first), std::move(second), false, ratio,
                         layout.m_nextSplitId++);
    };
    std::unique_ptr<Node> root = buildRows(0, rowNodes.size());
    layout.m_root = std::move(root);
    return layout;
}

std::unique_ptr<TilingLayout::Node> TilingLayout::makeWeightedSplit(const std::vector<uint64_t>& order,
                                                                  bool horizontal,
                                                                  uint64_t& nextSplitId,
                                                                  const PreferredSize& preferred)
{
    if (order.size() == 1)
        return makeLeaf(order.front());
    const size_t mid = order.size() / 2;
    const std::vector<uint64_t> firstOrder(order.begin(), order.begin() + mid);
    const std::vector<uint64_t> secondOrder(order.begin() + mid, order.end());
    std::unique_ptr<Node> first = makeWeightedSplit(firstOrder, horizontal, nextSplitId, preferred);
    std::unique_ptr<Node> second = makeWeightedSplit(secondOrder, horizontal, nextSplitId, preferred);
    const double ratio = splitRatio(
            rangeWeight(order, 0, mid, horizontal, false, preferred),
            rangeWeight(order, mid, order.size(), horizontal, false, preferred));
    return makeSplit(std::move(first), std::move(second), horizontal, ratio, nextSplitId++);
}

TilingLayout TilingLayout::sideBySide(uint64_t pinned, const std::vector<uint64_t>& others,
                                      bool pinnedFirst, const PreferredSize& preferred)
{
    TilingLayout layout;
    layout.m_preferred = preferred;
    if (others.empty()) {
        layout.m_root = makeLeaf(pinned);
        return layout;
    }
    const double pinnedWidth = preferredExtent(pinned, true, preferred);
    double othersWidth = 0.0;
    for (uint64_t id : others)
        othersWidth = std::max(othersWidth, preferredExtent(id, true, preferred));
    std::unique_ptr<Node> pinnedNode = makeLeaf(pinned);
    std::unique_ptr<Node> othersNode = makeWeightedSplit(others, false, layout.m_nextSplitId,
                                                         preferred);
    const uint64_t splitId = layout.allocateSplitId();
    const double ratio = pinnedFirst ? splitRatio(pinnedWidth, othersWidth)
                                     : splitRatio(othersWidth, pinnedWidth);
    layout.m_root = pinnedFirst
            ? makeSplit(std::move(pinnedNode), std::move(othersNode), true, ratio, splitId)
            : makeSplit(std::move(othersNode), std::move(pinnedNode), true, ratio, splitId);
    return layout;
}

TilingLayout TilingLayout::topRow(uint64_t pinned, const std::vector<uint64_t>& others,
                                  const PreferredSize& preferred)
{
    TilingLayout layout;
    layout.m_preferred = preferred;
    if (others.empty()) {
        layout.m_root = makeLeaf(pinned);
        return layout;
    }
    const double pinnedHeight = preferredExtent(pinned, false, preferred);
    double othersHeight = 0.0;
    for (uint64_t id : others)
        othersHeight = std::max(othersHeight, preferredExtent(id, false, preferred));
    std::unique_ptr<Node> othersNode = makeWeightedSplit(others, true, layout.m_nextSplitId,
                                                         preferred);
    const uint64_t splitId = layout.allocateSplitId();
    layout.m_root = makeSplit(makeLeaf(pinned), std::move(othersNode), false,
                              splitRatio(pinnedHeight, othersHeight), splitId);
    return layout;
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

    const double ratio = std::clamp(node.ratio, kMinRatio, kMaxRatio);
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
    const double ratio = std::clamp(node.ratio, kMinRatio, kMaxRatio);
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
    const double existingWeight = preferredExtent(existing, horizontal, m_preferred);
    const double newWeight = preferredExtent(windowId, horizontal, m_preferred);
    leaf->leaf = false;
    leaf->windowId = 0;
    leaf->horizontal = horizontal;
    leaf->ratio = splitRatio(existingWeight, newWeight);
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
    const double movedWeight = preferredExtent(moved, horizontal, m_preferred);
    const double targetWeight = preferredExtent(target, horizontal, m_preferred);
    leaf->leaf = false;
    leaf->windowId = 0;
    leaf->horizontal = horizontal;
    leaf->ratio = before ? splitRatio(movedWeight, targetWeight)
                         : splitRatio(targetWeight, movedWeight);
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
