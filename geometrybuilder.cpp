#include "geometrybuilder.h"
#include "roundrect.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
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
        RoundRect shape;

        switch (op.type) {
        case OperationType::Flash:
            shape = makeFlash(document.flashes()[op.index], document);
            break;
        case OperationType::Draw:
            shape = makeDraw(document.draws()[op.index], document);
            break;
        case OperationType::ArcDraw:
            throw std::runtime_error("Unsupported Gerber arc draw.");
        }

        if (shape.halfExtent.x == 0.0 || shape.halfExtent.y == 0.0) {
            continue;
        }

        shape.order = static_cast<std::uint32_t>(i);
        shape.polarity = op.polarity;
        shapes.push_back(std::make_unique<RoundRect>(shape));
    }

    return shapes;
}

} // namespace GerbLens
