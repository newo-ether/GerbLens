#ifndef ROUNDRECT_H
#define ROUNDRECT_H

#include "aabb.h"
#include "capstyle.h"
#include "shape.h"
#include "vector2d.h"

namespace GerbLens {

class RoundRect : public Shape {
public:
    RoundRect() = default;
    explicit RoundRect(const RoundRectPOD &pod);
    RoundRect(Vector2Dd center,
              Vector2Dd halfExtent,
              double radius = 0.0,
              Vector2Dd axisX = {1.0, 0.0});

    static RoundRect Circle(Vector2Dd center, double radius);
    static RoundRect Line(Vector2Dd a,
                          Vector2Dd b,
                          double width,
                          CapStyle capStyle);

    AABB bounds() const override;
    ShapePOD serialize() const override;

    Vector2Dd center;
    Vector2Dd halfExtent;
    Vector2Dd axisX{1.0, 0.0};
    double radius = 0.0;
};

} // namespace GerbLens

#endif // ROUNDRECT_H
