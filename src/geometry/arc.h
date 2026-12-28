#ifndef ARC_H
#define ARC_H

#include "capstyle.h"
#include "shape.h"
#include "vector2d.h"

namespace GerbLens {

struct ArcPOD;

class Arc : public Shape {
public:
    Arc() = default;
    explicit Arc(const ArcPOD &pod);
    Arc(Vector2Dd center,
        double radius,
        double startAngle,
        double sweepAngle,
        double width,
        CapStyle capStyle);

    AABB bounds() const override;
    ShapePOD serialize() const override;

    Vector2Dd center;
    double radius = 0.0;
    double startAngle = 0.0; // Radians from the positive X axis.
    double sweepAngle = 0.0; // Positive counterclockwise, negative clockwise.
    double width = 0.0;
    CapStyle capStyle = CapStyle::Round;
};

} // namespace GerbLens

#endif // ARC_H
