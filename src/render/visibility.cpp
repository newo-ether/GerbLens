#include "visibility.h"
#include "scenegeometry.h"

#include <algorithm>

namespace GerbLens {

DrawSelection selectVisible(const SceneGeometry &scene,
                            const AABB &area,
                            SceneCandidates &out) {
    const auto bounds = scene.bounds();
    if (!bounds || !area.intersects(*bounds)) {
        return DrawSelection::None;
    }
    if (area.contains(*bounds)) {
        return DrawSelection::All;
    }

    scene.query(area, out);
    if (out.roundRects.empty() && out.arcs.empty() && out.triangles.empty()) {
        return DrawSelection::None;
    }

    // Restore the original instance order within each batch before blending.
    std::sort(out.roundRects.begin(), out.roundRects.end());
    std::sort(out.arcs.begin(), out.arcs.end());
    std::sort(out.triangles.begin(), out.triangles.end());
    return DrawSelection::Subset;
}

} // namespace GerbLens
