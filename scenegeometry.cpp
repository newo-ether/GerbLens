#include "scenegeometry.h"

#include <type_traits>
#include <utility>
#include <variant>

namespace GerbLens {

SceneGeometry SceneGeometry::fromShapes(const ShapeList &shapes) {
    std::vector<RoundRectPOD> roundRects;
    std::vector<AABB> roundRectBounds;
    std::vector<ArcPOD> arcs;
    std::vector<AABB> arcBounds;

    for (const auto &shape : shapes) {
        if (!shape) {
            continue;
        }

        const auto box = shape->bounds();
        std::visit([&]<typename T>(const T &pod) {
            if constexpr (std::is_same_v<T, RoundRectPOD>) {
                roundRects.push_back(pod);
                roundRectBounds.push_back(box);
            }
            else {
                static_assert(std::is_same_v<T, ArcPOD>);
                arcs.push_back(pod);
                arcBounds.push_back(box);
            }
        }, shape->serialize());
    }

    return {
        {std::move(roundRects), std::move(roundRectBounds)},
        {std::move(arcs), std::move(arcBounds)}
    };
}

std::optional<AABB> SceneGeometry::bounds() const {
    auto box = roundRects.bvh().rootBounds();
    const auto arcBox = arcs.bvh().rootBounds();
    if (!box) {
        return arcBox;
    }
    if (arcBox) {
        box->expand(arcBox->min);
        box->expand(arcBox->max);
    }
    return box;
}

void SceneGeometry::query(const AABB &area, SceneCandidates &out) const {
    out.roundRects.clear();
    out.arcs.clear();
    roundRects.bvh().query(area, out.roundRects);
    arcs.bvh().query(area, out.arcs);
}

} // namespace GerbLens
