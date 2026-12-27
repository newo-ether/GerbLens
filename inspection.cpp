#include "inspection.h"
#include "gerberdocument.h"
#include "roundrect.h"
#include "arc.h"

#include <numbers>
#include <set>

namespace GerbLens {
namespace {

using Point = Vector2Dd;

bool contains(const TrianglePOD &t, Point p) {
    const double a = Point::Cross(t.b - t.a, p - t.a);
    const double b = Point::Cross(t.c - t.b, p - t.b);
    const double c = Point::Cross(t.a - t.c, p - t.c);
    return std::min({a, b, c}) >= 0 || std::max({a, b, c}) <= 0;
}

bool contains(const RoundRectPOD &pod, Point p) {
    const RoundRect r(pod);
    const auto d = p - r.center;
    const double x = std::abs(Point::Dot(d, r.axisX)) - r.halfExtent.x + r.radius;
    const double y = std::abs(Point::Cross(r.axisX, d)) - r.halfExtent.y + r.radius;
    return std::hypot(std::max(x, 0.), std::max(y, 0.)) <= r.radius;
}

Point endpoint(const Arc &a, double angle) {
    return a.center + Point{std::cos(angle), std::sin(angle)} * a.radius;
}

bool contains(const ArcPOD &pod, Point p) {
    const Arc a(pod);
    const auto d = p - a.center;
    const double half = a.width / 2;
    constexpr double turn = 2 * std::numbers::pi;
    double angle = std::atan2(d.y, d.x) - a.startAngle;
    angle = std::fmod((a.sweepAngle < 0 ? -angle : angle), turn);
    if (angle < 0) {
        angle += turn;
    }
    if (angle <= std::abs(a.sweepAngle) && std::abs(Point::Length(d) - a.radius) <= half) {
        return true;
    }
    for (double t : {a.startAngle, a.startAngle + a.sweepAngle}) {
        const auto v = p - endpoint(a, t);
        if (a.capStyle == CapStyle::Round && Point::Length(v) <= half) {
            return true;
        }
        if (a.capStyle == CapStyle::Square) {
            const Point axis{std::cos(t), std::sin(t)};
            if (std::max(std::abs(Point::Dot(axis, v)), std::abs(Point::Cross(axis, v))) <= half) {
                return true;
            }
        }
    }
    return false;
}

template<class Visit>
void nearby(const SceneGeometry &scene, Point p, double radius, Visit visit) {
    const Point r(radius);
    SceneCandidates ids;
    const auto leaf = [&](const SceneGeometry &g, const Layer *layer) {
        g.query({p - r, p + r}, ids);
        const auto batch = [&](auto shapes, const auto &indices) {
            for (auto i : indices) {
                if (!layer || layer->groups.empty() || layer->includes(shapes[i].order)) {
                    visit(layer, shapes[i]);
                }
            }
        };
        batch(g.roundRects.shapes(), ids.roundRects);
        batch(g.arcs.shapes(), ids.arcs);
        batch(g.triangles.shapes(), ids.triangles);
    };
    if (scene.layers.empty()) {
        leaf(scene, nullptr);
    }
    for (auto it = scene.layers.rbegin(); it != scene.layers.rend(); ++it) {
        if (it->visible && it->opacity) {
            leaf(*it->geometry, &*it);
        }
    }
}

QString xy(Point p) {
    return QString("(%1, %2) mm").arg(p.x, 0, 'f', 5).arg(p.y, 0, 'f', 5);
}

QString describe(const Layer &layer, std::uint32_t order) {
    const auto &doc = *layer.document;
    const auto op = doc.operations()[order];
    QString text = layer.name;
    if (!doc.operationLayers.empty()) {
        const auto &name = doc.layerNames[doc.operationLayers[order]];
        if (!name.empty()) {
            text += "  /  " + QString::fromStdString(name);
        }
    }
    text += QString("\n#%1    ").arg(order + 1) + (op.polarity == Polarity::Dark ? "Dark" : "Clear");
    ApertureId id = 0;
    if (op.type == OperationType::Flash) {
        const auto &f = doc.flashes()[op.index];
        id = f.aperture;
        text += "    Flash\n" + xy(f.position);
    }
    else if (op.type == OperationType::Region) {
        text += QString("    Region\n%1 contour(s)").arg(doc.regions()[op.index].contours.size());
    }
    else {
        const auto line = [&](const auto &d) {
            id = d.aperture;
            text += "\nFrom    " + xy(d.start) + "\nTo      " + xy(d.end);
        };
        if (op.type == OperationType::Draw) {
            text += "    Draw";
            line(doc.draws()[op.index]);
        }
        else {
            const auto &a = doc.arcs()[op.index];
            text += a.clockwise ? "    Arc CW" : "    Arc CCW";
            line(a);
            text += "\nCenter  " + xy(a.start + a.centerOffset);
        }
    }
    const auto attrs = [&](const Attributes &items) {
        for (const auto &[key, value] : items) {
            text += "\n" + QString::fromStdString(key + "    " + value);
        }
    };
    if (id) {
        text += QString("\nD%1    ").arg(id) + QString::fromStdString(doc.definitions.at(id));
        if (doc.apertureAttributes.contains(id)) {
            attrs(doc.apertureAttributes.at(id));
        }
    }
    if (auto it = doc.info.find(order); it != doc.info.end() && it->second.attributes) {
        attrs(*it->second.attributes);
    }
    attrs(doc.fileAttributes);
    return text;
}

} // namespace

QString inspectAt(const SceneGeometry &scene, QPointF world, FeatureLocation *first) {
    if (first) {
        *first = {};
    }
    Point p{world.x(), world.y()};
    std::map<const Layer *, std::set<std::uint32_t, std::greater<>>> hits;
    nearby(scene, p, 0, [&](const Layer *layer, const auto &shape) {
        if (layer && layer->document && contains(shape, p)) {
            hits[layer].insert(shape.order);
        }
    });
    QStringList result;
    for (auto it = scene.layers.rbegin(); it != scene.layers.rend(); ++it) {
        for (const auto order : hits[&*it]) {
            if (result.size() >= 50) {
                return result.join("\n\n") + "\n\nShowing first 50 hits.";
            }
            if (first && result.empty()) {
                *first = {int(it - scene.layers.rbegin()), it->document->apertureAt(order)};
            }
            result << describe(*it, order);
        }
    }
    return result.join("\n\n");
}

QPointF snapAt(const SceneGeometry &scene, QPointF world, double radius) {
    const Point p{world.x(), world.y()};
    double best = radius * radius;
    const auto test = [&](Point point) {
        const double d = Point::LengthSquared(point - p);
        if (d < best) {
            best = d;
            world = {point.x, point.y};
        }
    };
    nearby(scene, p, radius, [&]<typename T>(const Layer *layer, const T &shape) {
        if (layer && layer->document) {
            const auto &doc = *layer->document;
            const auto op = doc.operations()[shape.order];
            if (op.type == OperationType::Flash) {
                test(doc.flashes()[op.index].position);
                return;
            }
            if (op.type == OperationType::Draw) {
                const auto &d = doc.draws()[op.index];
                test(d.start);
                test(d.end);
                return;
            }
        }
        if constexpr (std::is_same_v<T, TrianglePOD>) {
            test(shape.a);
            test(shape.b);
            test(shape.c);
        }
        else if constexpr (std::is_same_v<T, ArcPOD>) {
            const Arc a(shape);
            test(a.center);
            test(endpoint(a, a.startAngle));
            test(endpoint(a, a.startAngle + a.sweepAngle));
        }
        else {
            test({shape.center[0], shape.center[1]});
        }
    });
    const Point r(radius);
    std::vector<std::size_t> ids;
    for (const auto &layer : scene.layers) {
        if (layer.visible && layer.opacity && layer.centers) {
            ids.clear();
            layer.centers->query({p - r, p + r}, ids);
            for (auto id : ids) {
                if (layer.groups.empty() || layer.groups[layer.document->centerGroups[id]]) {
                    test(layer.centers->bounds()[id].min);
                }
            }
        }
    }
    return world;
}

} // namespace GerbLens
