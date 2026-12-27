#include "geometrybuilder.h"
#include "loadcancel.h"
#include "tessellation.h"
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

RoundRect makeFlash(Vector2Dd, const PathAperture &) {
    throw std::runtime_error("Expected a simple aperture.");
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

RoundRect makeDraw(const Draw &, const PathAperture &) {
    throw std::runtime_error("A complex aperture can only be flashed.");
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
    std::unordered_map<ApertureId, std::vector<TrianglePOD>> templates;

    for (std::size_t i = 0; i < operations.size(); ++i) {
        if ((i & 1023) == 0) {
            LoadScope::checkpoint();
        }
        const auto &op = operations[i];
        const auto order = static_cast<std::uint32_t>(i);
        RoundRect shape;

        const auto meta = document.info.find(i);
        const auto t = meta == document.info.end() ? QTransform() : meta->second.transform;
        const double scale = std::hypot(t.m11(), t.m12());
        const Vector2Dd axis{t.m11() / scale, t.m12() / scale};
        const auto appendMesh = [&](const auto &mesh, Vector2Dd center) {
            if (mesh.size() + shapes.size() > 12000000) {
                throw std::length_error("Expanded mesh limit exceeded.");
            }
            for (auto tri : mesh) {
                LoadScope::checkpoint();
                for (auto *p : {&tri.a, &tri.b, &tri.c}) {
                    const auto mapped = t.map(QPointF(p->x, p->y));
                    *p = center + Vector2Dd{mapped.x(), mapped.y()};
                }
                tri.order = order;
                tri.polarity = static_cast<std::uint32_t>(op.polarity);
                shapes.push_back(std::make_unique<Triangle>(tri));
            }
        };
        switch (op.type) {
        case OperationType::Region:
            for (const auto &contour : document.regions()[op.index].contours) {
                appendMesh(tessellate(contour), {});
            }
            continue;
        case OperationType::Flash: {
            const auto &flash = document.flashes()[op.index];
            if (const auto *path = std::get_if<PathAperture>(&document.apertures.at(flash.aperture))) {
                auto [it, inserted] = templates.try_emplace(flash.aperture);
                if (inserted) {
                    it->second = tessellate(path->path);
                }
                appendMesh(it->second, flash.position);
                continue;
            }
            shape = makeFlash(flash, document);
            shape.halfExtent *= scale;
            shape.radius *= scale;
            shape.axisX = axis;
            break;
        }
        case OperationType::Draw: {
            const auto &draw = document.draws()[op.index];
            const auto &ap = document.apertures.at(draw.aperture);
            if (auto *circle = std::get_if<CircleAperture>(&ap)) {
                shape = makeDraw(draw, CircleAperture{circle->diameter * scale});
            }
            else if (t.isIdentity() && (draw.start.x == draw.end.x || draw.start.y == draw.end.y)) {
                shape = makeDraw(draw, document);
            }
            else {
                // Sweep a rectangle's four edges or an obround's centre segment.
                const auto rr = makeFlash(Flash{draw.start, draw.aperture}, document);
                const auto y = Vector2Dd::Perpendicular(axis);
                const auto u = axis * ((rr.halfExtent.x - rr.radius) * scale);
                const auto v = y * ((rr.halfExtent.y - rr.radius) * scale);
                const auto add = [&](RoundRect part) {
                    part.order = order;
                    part.polarity = op.polarity;
                    shapes.push_back(std::make_unique<RoundRect>(part));
                };
                const auto quad = [&](Vector2Dd a, Vector2Dd b, Vector2Dd delta) {
                    if (Vector2Dd::Cross(b - a, delta) == 0) {
                        return;
                    }
                    for (auto c : {a, b}) {
                        TrianglePOD tri{a, b + delta, c.x == a.x && c.y == a.y ? a + delta : b,
                                        order, static_cast<std::uint32_t>(op.polarity)};
                        shapes.push_back(std::make_unique<Triangle>(tri));
                    }
                };
                for (auto p : {draw.start, draw.end}) {
                    add(RoundRect(p, rr.halfExtent * scale, rr.radius * scale, axis));
                }
                const auto delta = draw.end - draw.start;
                if (rr.radius > 0) {
                    for (auto d : {u + v, -u - v}) {
                        add(RoundRect::Line(draw.start + d, draw.end + d, 2 * rr.radius * scale, CapStyle::Round));
                    }
                    quad(draw.start - u - v, draw.start + u + v, delta);
                }
                else {
                    for (double sign : {-1., 1.}) {
                        quad(draw.start + u * sign - v, draw.start + u * sign + v, delta);
                        quad(draw.start + v * sign - u, draw.start + v * sign + u, delta);
                    }
                }
                continue;
            }
            break;
        }
        case OperationType::ArcDraw: {
            const auto &draw = document.arcs()[op.index];
            auto aperture = arcAperture(document.apertures.at(draw.aperture));
            aperture.diameter *= scale;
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
