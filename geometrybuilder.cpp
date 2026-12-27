#include "geometrybuilder.h"
#include "arc.h"
#include "roundrect.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <numbers>
#include <numeric>
#include <stdexcept>
#include <utility>
#include <variant>

namespace GerbLens {

namespace {

RoundRect makeFlash(Vector2Dd center, const CircleAperture &aperture) {
    return RoundRect::Circle(center, aperture.diameter * 0.5);
}

RoundRect makeFlash(Vector2Dd center, const RectangleAperture &aperture) {
    return RoundRect(center, {aperture.width * 0.5, aperture.height * 0.5});
}

RoundRect makeFlash(Vector2Dd center, const ObroundAperture &aperture) {
    const Vector2Dd halfExtent{aperture.width * 0.5, aperture.height * 0.5};
    return RoundRect(center, halfExtent, std::min(halfExtent.x, halfExtent.y));
}

RoundRect makeFlash(const Flash &flash, const GerberDocument &document) {
    const auto &aperture = document.apertures.at(flash.aperture);

    return std::visit([&](const auto &shape) {
        return makeFlash(flash.position, shape);
    }, aperture);
}

RoundRect makeDraw(const Draw &draw, const CircleAperture &aperture) {
    return RoundRect::Line(draw.start, draw.end, aperture.diameter, CapStyle::Round);
}

RoundRect sweepAxisAligned(const Draw &draw, RoundRect shape) {
    const auto delta = draw.end - draw.start;

    if (delta.x != 0.0 && delta.y != 0.0) {
        throw std::runtime_error("Unsupported diagonal aperture sweep.");
    }

    shape.center = (draw.start + draw.end) * 0.5;
    shape.halfExtent.x += std::abs(delta.x) * 0.5;
    shape.halfExtent.y += std::abs(delta.y) * 0.5;
    return shape;
}

RoundRect makeDraw(const Draw &draw, const RectangleAperture &aperture) {
    return sweepAxisAligned(draw, makeFlash(draw.start, aperture));
}

RoundRect makeDraw(const Draw &draw, const ObroundAperture &aperture) {
    if (aperture.width == aperture.height) {
        return makeDraw(draw, CircleAperture{aperture.width});
    }

    return sweepAxisAligned(draw, makeFlash(draw.start, aperture));
}

RoundRect makeDraw(const Draw &draw, const GerberDocument &document) {
    const auto &aperture = document.apertures.at(draw.aperture);

    return std::visit([&](const auto &shape) {
        return makeDraw(draw, shape);
    }, aperture);
}

double partialArcSweep(Vector2Dd from, Vector2Dd to, bool clockwise) {
    constexpr double turn = 2.0 * std::numbers::pi;
    const double angle = std::atan2(Vector2Dd::Cross(from, to),
                                    Vector2Dd::Dot(from, to));

    if (clockwise && angle > 0.0) {
        return angle - turn;
    }
    if (!clockwise && angle < 0.0) {
        return angle + turn;
    }
    return angle;
}

double arcSweep(const ArcDraw &draw) {
    if (draw.start.x == draw.end.x && draw.start.y == draw.end.y) {
        constexpr double turn = 2.0 * std::numbers::pi;
        return draw.clockwise ? -turn : turn;
    }

    const auto from = -draw.centerOffset;
    const auto to = from + (draw.end - draw.start);
    return partialArcSweep(from, to, draw.clockwise);
}

Arc makeCircularArc(const ArcDraw &draw, const CircleAperture &aperture) {
    const auto from = -draw.centerOffset;
    const double radius = Vector2Dd::Length(from);
    if (radius == 0.0) {
        throw std::runtime_error("Zero arc radius.");
    }

    return Arc(
        draw.start + draw.centerOffset,
        radius,
        std::atan2(from.y, from.x),
        arcSweep(draw),
        aperture.diameter,
        CapStyle::Round
    );
}

Vector2Dd projectedCenterOffset(const ArcDraw &draw) {
    const auto chord = draw.end - draw.start;
    const double lengthSquared = Vector2Dd::LengthSquared(chord);
    if (lengthSquared == 0.0) {
        return draw.centerOffset;
    }

    const auto delta = draw.centerOffset - chord * 0.5;
    const double t = Vector2Dd::Dot(delta, chord) / lengthSquared;
    return draw.centerOffset - chord * t;
}

Vector2Dd arcSplitPoint(const ArcDraw &draw, double sweep) {
    const auto from = -draw.centerOffset;
    const auto to = from + (draw.end - draw.start);
    const double radius = std::midpoint(
        Vector2Dd::Length(from), Vector2Dd::Length(to));
    const double angle = std::atan2(from.y, from.x) + sweep * 0.5;
    const auto center = draw.start + draw.centerOffset;
    return center + Vector2Dd{std::cos(angle), std::sin(angle)} * radius;
}

std::pair<ArcDraw, ArcDraw> splitArc(const ArcDraw &draw, double sweep) {
    const auto middle = arcSplitPoint(draw, sweep);

    auto first = draw;
    first.end = middle;

    auto second = draw;
    second.start = middle;
    second.centerOffset = draw.centerOffset - (middle - draw.start);

    return {first, second};
}

bool arcRadiiDiffer(const ArcDraw &draw) {
    const auto from = -draw.centerOffset;
    const auto to = from + (draw.end - draw.start);
    const double r0 = Vector2Dd::Length(from);
    const double r1 = Vector2Dd::Length(to);
    if (r0 == 0.0 || r1 == 0.0) {
        throw std::runtime_error("Zero arc radius.");
    }

    constexpr double tolerance = 8.0 * std::numeric_limits<double>::epsilon();
    return std::abs(r0 - r1) > tolerance * std::max(r0, r1);
}

bool needsArcSplit(const ArcDraw &draw, double sweep) {
    return std::abs(sweep) > std::numbers::pi && arcRadiiDiffer(draw);
}

CircleAperture arcAperture(const Aperture &aperture) {
    if (const auto *circle = std::get_if<CircleAperture>(&aperture)) {
        return *circle;
    }
    if (const auto *oval = std::get_if<ObroundAperture>(&aperture);
        oval && oval->width == oval->height) {
        return CircleAperture{oval->width};
    }
    throw std::runtime_error("Unsupported non-circular arc aperture.");
}

void appendArc(ShapeList &shapes,
               const ArcDraw &draw,
               const CircleAperture &aperture,
               std::uint32_t order,
               Polarity polarity) {
    if (aperture.diameter == 0.0) {
        return;
    }

    const double sweep = arcSweep(draw);
    if (sweep == 0.0) {
        throw std::runtime_error("Degenerate arc draw.");
    }

    const auto append = [&](const ArcDraw &part) {
        auto arc = std::make_unique<Arc>(makeCircularArc(part, aperture));
        arc->order = order;
        arc->polarity = polarity;
        shapes.push_back(std::move(arc));
    };

    // Projecting a nearly closed arc in one step can shift its center far away.
    if (needsArcSplit(draw, sweep)) {
        auto [first, second] = splitArc(draw, sweep);
        first.centerOffset = projectedCenterOffset(first);
        second.centerOffset = projectedCenterOffset(second);
        append(first);
        append(second);
    }
    else if (std::abs(sweep) <= std::numbers::pi && arcRadiiDiffer(draw)) {
        auto corrected = draw;
        corrected.centerOffset = projectedCenterOffset(draw);
        append(corrected);
    }
    else {
        append(draw);
    }
}

} // namespace

ShapeList buildGeometry(const GerberDocument &document) {
    const auto operations = document.operations();
    if (!operations.empty() && !std::in_range<std::uint32_t>(operations.size() - 1)) {
        throw std::length_error("Too many Gerber operations.");
    }

    ShapeList shapes;
    shapes.reserve(operations.size());

    for (std::size_t i = 0; i < operations.size(); ++i) {
        const auto &op = operations[i];
        const auto order = static_cast<std::uint32_t>(i);
        RoundRect shape;

        switch (op.type) {
        case OperationType::Flash:
            shape = makeFlash(document.flashes()[op.index], document);
            break;
        case OperationType::Draw:
            shape = makeDraw(document.draws()[op.index], document);
            break;
        case OperationType::ArcDraw: {
            const auto &draw = document.arcs()[op.index];
            const auto aperture = arcAperture(document.apertures.at(draw.aperture));
            appendArc(shapes, draw, aperture, order, op.polarity);
            continue;
        }
        }

        if (shape.halfExtent.x == 0.0 || shape.halfExtent.y == 0.0) {
            continue;
        }

        shape.order = order;
        shape.polarity = op.polarity;
        shapes.push_back(std::make_unique<RoundRect>(shape));
    }

    return shapes;
}

} // namespace GerbLens
