#ifndef AABB_H
#define AABB_H

#include "vector2d.h"

#include <algorithm>

namespace GerbLens {

struct AABB {
    Vector2Dd min;
    Vector2Dd max;

    void expand(Vector2Dd point) {
        min.x = std::min(min.x, point.x);
        min.y = std::min(min.y, point.y);
        max.x = std::max(max.x, point.x);
        max.y = std::max(max.y, point.y);
    }

    bool contains(const AABB &other) const {
        return min.x <= other.min.x &&
               min.y <= other.min.y &&
               max.x >= other.max.x &&
               max.y >= other.max.y;
    }

    bool intersects(const AABB &other) const {
        return min.x <= other.max.x &&
               max.x >= other.min.x &&
               min.y <= other.max.y &&
               max.y >= other.min.y;
    }
};

} // namespace GerbLens

#endif // AABB_H
