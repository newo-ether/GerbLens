#ifndef SHAPE_H
#define SHAPE_H

#include "primitives.h"

#include <cstdint>
#include <memory>
#include <variant>

namespace GerbLens {

enum class Polarity : std::uint32_t {
    Clear = 0,
    Dark = 1
};

using ShapePOD = std::variant<RoundRectPOD>;

class Shape {
public:
    virtual ~Shape() = default;

    virtual ShapePOD serialize() const = 0;

    static std::unique_ptr<Shape> deserialize(const ShapePOD &pod);

    std::uint32_t order = 0;
    Polarity polarity = Polarity::Dark;
};

} // namespace GerbLens

#endif // SHAPE_H
