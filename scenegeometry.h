#ifndef SCENEGEOMETRY_H
#define SCENEGEOMETRY_H

#include "geometrybatch.h"
#include "shape.h"

#include <cstddef>
#include <optional>
#include <vector>

namespace GerbLens {

struct SceneCandidates {
    std::vector<std::size_t> roundRects;
    std::vector<std::size_t> arcs;
};

struct SceneGeometry {
    static SceneGeometry fromShapes(const ShapeList &shapes);
    std::optional<AABB> bounds() const;

    // Replace both lists with batch-local indices in BVH traversal order.
    void query(const AABB &area, SceneCandidates &out) const;

    GeometryBatch<RoundRectPOD> roundRects;
    GeometryBatch<ArcPOD> arcs;
};

} // namespace GerbLens

#endif // SCENEGEOMETRY_H
