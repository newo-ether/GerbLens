#include "shape.h"
#include "roundrect.h"
#include "arc.h"

namespace GerbLens {

std::unique_ptr<Shape> Shape::deserialize(const ShapePOD &pod) {
    return std::visit([]<typename T>(const T &data)
        -> std::unique_ptr<Shape> {
        using ShapeType = typename T::ShapeType;

        return std::make_unique<ShapeType>(data);
    }, pod);
}

} // namespace GerbLens
