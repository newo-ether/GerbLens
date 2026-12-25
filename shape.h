#ifndef SHAPE_H
#define SHAPE_H

#include "aabb.h"
#include "polarity.h"
#include "primitives.h"

#include <cstdint>
#include <memory>
#include <variant>
#include <vector>

namespace GerbLens {

using ShapePOD = std::variant<RoundRectPOD, ArcPOD>;

class Shape {
public:
    virtual ~Shape() = default;

    virtual AABB bounds() const = 0;
    virtual ShapePOD serialize() const = 0;

    static std::unique_ptr<Shape> deserialize(const ShapePOD &pod);

    std::uint32_t order = 0;
    Polarity polarity = Polarity::Dark;
};

using ShapeList = std::vector<std::unique_ptr<Shape>>;

} // namespace GerbLens

#endif // SHAPE_H
