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

class Triangle;

struct alignas(16) TrianglePOD {
    using ShapeType = Triangle;
    Vector2Dd a, b, c;
    std::uint32_t order, polarity;
    std::uint32_t padding[2]{};
};
static_assert(sizeof(TrianglePOD) == 64);

using ShapePOD = std::variant<RoundRectPOD, ArcPOD, TrianglePOD>;

class Shape {
public:
    virtual ~Shape() = default;

    virtual AABB bounds() const = 0;
    virtual ShapePOD serialize() const = 0;

    static std::unique_ptr<Shape> deserialize(const ShapePOD &pod);

    std::uint32_t order = 0;
    Polarity polarity = Polarity::Dark;
};

class Triangle : public Shape {
public:
    explicit Triangle(const TrianglePOD &t):
        data(t) {
        order = t.order;
        polarity = static_cast<Polarity>(t.polarity);
    }

    AABB bounds() const override {
        AABB box{data.a, data.a};
        box.expand(data.b);
        box.expand(data.c);
        return box;
    }

    ShapePOD serialize() const override {
        auto t = data;
        t.order = order;
        t.polarity = static_cast<std::uint32_t>(polarity);
        return t;
    }

private:
    TrianglePOD data;
};

using ShapeList = std::vector<std::unique_ptr<Shape>>;

} // namespace GerbLens

#endif // SHAPE_H
