#include "scenegeometry.h"
#include "loadcancel.h"
#include "gerberdocument.h"

#include <type_traits>
#include <utility>
#include <variant>

namespace GerbLens {

bool Layer::includes(std::uint32_t order, std::uint32_t code) const {
    return (groups.empty() || groups[document->operationLayers[order]]) &&
           (!code || (document && document->apertureAt(order) == code));
}
std::shared_ptr<const BVH> Layer::indexCenters(const GerberDocument *document) {
    if (!document) {
        return {};
    }
    std::vector<AABB> centers;
    centers.reserve(document->flashes().size() + document->arcs().size());
    for (const auto &flash : document->flashes()) {
        LoadScope::checkpoint();
        centers.push_back({flash.position, flash.position});
    }
    for (const auto &arc : document->arcs()) {
        LoadScope::checkpoint();
        const auto center = arc.start + arc.centerOffset;
        centers.push_back({center, center});
    }
    return std::make_shared<BVH>(std::move(centers));
}

SceneGeometry SceneGeometry::fromShapes(const ShapeList &shapes) {
    std::vector<RoundRectPOD> roundRects;
    std::vector<AABB> roundRectBounds;
    std::vector<ArcPOD> arcs;
    std::vector<AABB> arcBounds;
    std::vector<TrianglePOD> triangles;
    std::vector<AABB> triangleBounds;
    bool clear = false;

    for (const auto &shape : shapes) {
        LoadScope::checkpoint();
        if (!shape) {
            continue;
        }

        clear |= shape->polarity == Polarity::Clear;
        const auto box = shape->bounds();
        std::visit([&]<typename T>(const T &pod) {
            if constexpr (std::is_same_v<T, RoundRectPOD>) {
                roundRects.push_back(pod);
                roundRectBounds.push_back(box);
            }
            else if constexpr (std::is_same_v<T, TrianglePOD>) {
                triangles.push_back(pod);
                triangleBounds.push_back(box);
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
        {std::move(arcs), std::move(arcBounds)},
        {std::move(triangles), std::move(triangleBounds)}, clear, {}
    };
}

std::optional<AABB> SceneGeometry::bounds() const {
    auto box = roundRects.bvh().rootBounds();
    const auto include = [&](const std::optional<AABB> &next) {
        if (!box) {
            box = next;
        }
        else if (next) {
            box->expand(next->min);
            box->expand(next->max);
        }
    };
    include(arcs.bvh().rootBounds());
    include(triangles.bvh().rootBounds());
    for (const auto &layer : layers) {
        if (layer.visible && layer.opacity > 0) {
            include(layer.geometry->bounds());
        }
    }
    return box;
}

void SceneGeometry::query(const AABB &area, SceneCandidates &out) const {
    out.roundRects.clear();
    out.arcs.clear();
    out.triangles.clear();
    triangles.bvh().query(area, out.triangles);
    roundRects.bvh().query(area, out.roundRects);
    arcs.bvh().query(area, out.arcs);
}

} // namespace GerbLens
