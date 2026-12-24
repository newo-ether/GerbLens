#include "arc.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace GerbLens {

Arc::Arc(const ArcPOD &pod):
    Arc(
        {pod.center[0], pod.center[1]},
        pod.radius,
        pod.startAngle,
        pod.sweepAngle,
        pod.width,
        static_cast<CapStyle>(pod.capStyle)
    ) {
    order = pod.order;
    polarity = static_cast<Polarity>(pod.polarity);
}

Arc::Arc(Vector2Dd center,
         double radius,
         double startAngle,
         double sweepAngle,
         double width,
         CapStyle capStyle):
    center(center),
    radius(radius),
    startAngle(startAngle),
    sweepAngle(sweepAngle),
    width(width),
    capStyle(capStyle) {
}

AABB Arc::bounds() const {
    constexpr double turn = 2.0 * std::numbers::pi;
    const double halfWidth = width * 0.5;
    const double outer = radius + halfWidth;
    const double sweep = std::abs(sweepAngle);

    if (sweep >= turn) {
        return {center - Vector2Dd(outer), center + Vector2Dd(outer)};
    }

    // Orient the two radial directions counterclockwise without changing the arc.
    const double endAngle = startAngle + sweepAngle;
    Vector2Dd a{std::cos(startAngle), std::sin(startAngle)};
    Vector2Dd b{std::cos(endAngle), std::sin(endAngle)};
    if (sweepAngle < 0.0) {
        std::swap(a, b);
    }

    const double inner = std::max(0.0, radius - halfWidth);

    AABB box{a * outer, a * outer};
    box.expand(b * outer);
    box.expand(a * inner);
    box.expand(b * inner);

    // Strict tests on short arcs exclude the opposite ray at zero sweep.
    auto includeAxis = [&](Vector2Dd direction) {
        const double fromStart = Vector2Dd::Cross(a, direction);
        const double toEnd = Vector2Dd::Cross(direction, b);
        const bool inside = sweep <= std::numbers::pi
            ? fromStart > 0.0 && toEnd > 0.0
            : fromStart >= 0.0 || toEnd >= 0.0;
        if (inside) {
            box.expand(direction * outer);
        }
    };

    includeAxis({1.0, 0.0});
    includeAxis({0.0, 1.0});
    includeAxis({-1.0, 0.0});
    includeAxis({0.0, -1.0});

    if (capStyle == CapStyle::Round) {
        const Vector2Dd r(halfWidth);
        box.expand(a * radius - r);
        box.expand(a * radius + r);
        box.expand(b * radius - r);
        box.expand(b * radius + r);
    }
    else if (capStyle == CapStyle::Square) {
        const Vector2Dd from = -Vector2Dd::Perpendicular(a) * halfWidth;
        const Vector2Dd to = Vector2Dd::Perpendicular(b) * halfWidth;
        const double capInner = radius - halfWidth;
        box.expand(a * capInner);
        box.expand(b * capInner);
        box.expand(a * outer + from);
        box.expand(a * capInner + from);
        box.expand(b * outer + to);
        box.expand(b * capInner + to);
    }

    return {center + box.min, center + box.max};
}

ShapePOD Arc::serialize() const {
    return ArcPOD{
        .center = {center.x, center.y},
        .radius = radius,
        .startAngle = startAngle,
        .sweepAngle = sweepAngle,
        .width = width,
        .capStyle = static_cast<std::uint32_t>(capStyle),
        .order = order,
        .polarity = static_cast<std::uint32_t>(polarity),
        .reserved = 0
    };
}

} // namespace GerbLens
