#include "bvh.h"
#include "loadcancel.h"

#include <algorithm>
#include <numeric>
#include <utility>

namespace GerbLens {

BVH::BVH(std::vector<AABB> bounds):
    boxes(std::move(bounds)),
    indices(boxes.size()) {
    std::iota(indices.begin(), indices.end(), std::size_t{0});
    if (!indices.empty()) {
        build(0, indices.size());
    }
}

void BVH::build(std::size_t first, std::size_t count) {
    LoadScope::checkpoint();
    constexpr std::size_t leafSize = 16;
    const auto begin = indices.begin() + first;
    const auto end = begin + count;
    const auto center = [&](std::size_t index) {
        const auto &box = boxes[index];
        return (box.min + box.max) * 0.5;
    };

    AABB box = boxes[*begin];
    AABB centers{center(*begin), center(*begin)};
    for (auto it = begin + 1; it != end; ++it) {
        box.expand(boxes[*it].min);
        box.expand(boxes[*it].max);
        centers.expand(center(*it));
    }

    const auto node = nodes.size();
    nodes.push_back({box, first, count, 0});
    if (count > leafSize) {
        const auto extent = centers.max - centers.min;
        const bool splitX = extent.x >= extent.y;
        const auto left = count / 2;
        std::nth_element(begin, begin + left, end, [&](auto a, auto b) {
            const auto ca = center(a);
            const auto cb = center(b);
            return splitX ? ca.x < cb.x : ca.y < cb.y;
        });
        build(first, left);
        build(first + left, count - left);
    }
    nodes[node].end = nodes.size();
}

void BVH::query(const AABB &area, std::vector<std::size_t> &out) const {
    for (std::size_t i = 0; i < nodes.size();) {
        const auto &node = nodes[i];
        if (!area.intersects(node.box)) {
            i = node.end;
            continue;
        }

        const auto range = std::span(indices).subspan(node.first, node.count);
        if (area.contains(node.box)) {
            out.insert(out.end(), range.begin(), range.end());
            i = node.end;
            continue;
        }
        if (node.end == i + 1) {
            for (auto index : range) {
                if (area.intersects(boxes[index])) {
                    out.push_back(index);
                }
            }
        }
        ++i;
    }
}

} // namespace GerbLens
