#ifndef BVH_H
#define BVH_H

#include "aabb.h"

#include <cstddef>
#include <span>
#include <vector>

namespace GerbLens {

class BVH {
public:
    explicit BVH(std::vector<AABB> bounds);

    std::span<const AABB> bounds() const {
        return boxes;
    }

    // Append batch-local indices. The caller may reuse the output buffer.
    void query(const AABB &area, std::vector<std::size_t> &out) const;

private:
    struct Node {
        AABB box;
        std::size_t first;
        std::size_t count;
        std::size_t end; // First node after this subtree in preorder.
    };

    void build(std::size_t first, std::size_t count);

    std::vector<AABB> boxes;
    std::vector<std::size_t> indices;
    std::vector<Node> nodes;
};

} // namespace GerbLens

#endif // BVH_H
