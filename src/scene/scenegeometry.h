#ifndef SCENEGEOMETRY_H
#define SCENEGEOMETRY_H

#include "geometrybatch.h"
#include "shape.h"

#include <cstddef>
#include <memory>
#include <QColor>
#include <QString>
#include <optional>
#include <vector>

namespace GerbLens {

struct SceneGeometry;
struct GerberDocument;

struct Layer {
    QString name;
    std::shared_ptr<const SceneGeometry> geometry;
    std::shared_ptr<const GerberDocument> document;
    QColor color = Qt::white;
    int opacity = 100;
    bool visible = true;

    // The centre of a hollow flash or a short arc may lie outside its mesh bounds.
    static std::shared_ptr<const BVH> indexCenters(const GerberDocument *document);
    std::shared_ptr<const BVH> centers = indexCenters(document.get());
    std::vector<std::uint32_t> groups; // Empty means all LN groups are visible.
    std::uint32_t focusCode = 0; // Inspection only, ignored by mask exports.
    bool includes(std::uint32_t order, std::uint32_t code = 0) const;
    static constexpr QRgb accent = qRgb(255, 206, 92);
    int dimOpacity() const { return (opacity + 2) / 5; }
};

struct SceneCandidates {
    std::vector<std::size_t> roundRects;
    std::vector<std::size_t> arcs;
    std::vector<std::size_t> triangles;
};

struct SceneGeometry {
    static SceneGeometry fromShapes(const ShapeList &shapes);
    std::optional<AABB> bounds() const;

    // Replace all lists with batch-local indices in BVH traversal order.
    void query(const AABB &area, SceneCandidates &out) const;

    GeometryBatch<RoundRectPOD> roundRects;
    GeometryBatch<ArcPOD> arcs;
    GeometryBatch<TrianglePOD> triangles;
    bool hasClear = false;
    // A workspace contains leaf scenes in bottom to top order.
    std::vector<Layer> layers;
    const Layer *focusedLayer() const {
        for (const auto &layer : layers) {
            if (layer.focusCode && layer.visible && layer.opacity && layer.document) {
                return &layer;
            }
        }
        return nullptr;
    }
};

} // namespace GerbLens

#endif // SCENEGEOMETRY_H
