#include "roundrect.h"

#include <algorithm>
#include <cmath>

namespace GerbLens {

RoundRect::RoundRect(const RoundRectPOD &pod):
    RoundRect(
        {pod.center[0], pod.center[1]},
        {pod.halfExtent[0], pod.halfExtent[1]},
        pod.radius,
        {pod.axisX[0], pod.axisX[1]}
    ) {
    order = pod.order;
    polarity = static_cast<Polarity>(pod.polarity);
}

RoundRect::RoundRect(Vector2Dd center,
                     Vector2Dd halfExtent,
                     double radius,
                     Vector2Dd axisX):
    center(center),
    halfExtent(halfExtent),
    axisX(axisX),
    radius(radius) {}

RoundRect RoundRect::Circle(Vector2Dd center, double radius) {
    return RoundRect(center, {radius, radius}, radius);
}

RoundRect RoundRect::Line(Vector2Dd a,
                          Vector2Dd b,
                          double width,
                          CapStyle capStyle) {
    Vector2Dd delta = b - a;
    double length = Vector2Dd::Length(delta);
    double r = width * 0.5;

    Vector2Dd center = (a + b) * 0.5;

    Vector2Dd axisX = length == 0.0
        ? Vector2Dd{1.0, 0.0}
        : delta / length;

    double extension = capStyle == CapStyle::Flat ? 0.0 : r;
    double radius = capStyle == CapStyle::Round ? r : 0.0;

    return RoundRect(
        center,
        {length * 0.5 + extension, r},
        radius,
        axisX
    );
}

AABB RoundRect::bounds() const {
    double r = std::clamp(
        radius,
        0.0,
        std::min(halfExtent.x, halfExtent.y)
    );

    Vector2Dd inner = halfExtent - Vector2Dd(r);

    double x = std::abs(axisX.x);
    double y = std::abs(axisX.y);

    Vector2Dd extent{
        x * inner.x + y * inner.y + r,
        y * inner.x + x * inner.y + r
    };

    return {center - extent, center + extent};
}

ShapePOD RoundRect::serialize() const {
    return RoundRectPOD{
        .center = {center.x, center.y},
        .halfExtent = {halfExtent.x, halfExtent.y},
        .axisX = {axisX.x, axisX.y},
        .radius = radius,
        .order = order,
        .polarity = static_cast<std::uint32_t>(polarity)
    };
}

} // namespace GerbLens
