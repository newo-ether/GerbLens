#include "examplescene.h"
#include "arc.h"
#include "roundrect.h"

#include <cmath>
#include <numbers>

namespace GerbLens {

SceneGeometry createExampleScene() {
    using V = Vector2Dd;
    ShapeList traces, pads, silk;

    const auto line = [](ShapeList &layer, V a, V b, double width) {
        layer.push_back(std::make_unique<RoundRect>(RoundRect::Line(a, b, width, CapStyle::Round)));
    };
    const auto circle = [](ShapeList &layer, V center, double radius) {
        layer.push_back(std::make_unique<RoundRect>(RoundRect::Circle(center, radius)));
    };
    const auto pad = [&](V center, V halfExtent, double radius, V axis = {1, 0}) {
        pads.push_back(std::make_unique<RoundRect>(center, halfExtent, radius, axis));
    };
    const auto frame = [&](V center, double x, double y, double width) {
        for (double s : {-1.0, 1.0}) {
            line(silk, center + V{-x, s * y}, center + V{x, s * y}, width);
            line(silk, center + V{s * x, -y}, center + V{s * x, y}, width);
        }
    };

    constexpr double pi = std::numbers::pi;

    for (double s : {-1.0, 1.0}) {
        for (double t : {-1.0, 1.0}) {
            const V center{s * 42, t * 23};

            circle(pads, center, 2.52);

            silk.push_back(std::make_unique<Arc>(
                center,
                3.1,
                std::atan2(t, s) + pi / 4.0,
                1.5 * pi,
                0.22,
                CapStyle::Round
            ));
        }
    }
    pad({}, {4.35, 4.35}, 0.35);
    circle(silk, {-7.6, 7.6}, 0.48);

    for (double s : {-1.0, 1.0}) {
        for (double t : {-1.0, 1.0}) {
            line(silk, {s * 6.2, t * 6.2}, {s * 7.75, t * 6.2}, 0.20);
            line(silk, {s * 6.2, t * 6.2}, {s * 6.2, t * 7.75}, 0.20);
        }
        frame({s * 42, 0}, 1.65, 19.35, 0.18);
        frame({0, s * 23}, 15.25, 1.56, 0.18);

        // Fan out the four rows of IC pins to the edge connectors.
        for (int i = 0; i < 12; ++i) {
            const double k = i - 5.5;
            const double y = k * 0.9;
            const double bend = 10.0 + (5.5 - std::abs(k)) * 1.45;
            const V pin{s * 6.45, y};
            const V a{s * bend, y};
            const V b{s * (bend + std::abs(k) * 2.35), k * 3.25};
            const V socket{s * 42, k * 3.25};
            pad(pin, {1.1, 0.255}, 0.12);
            line(traces, pin, a, 0.31);
            line(traces, a, b, 0.31);
            line(traces, b, socket, 0.31);
            if (i == 11) {
                pad(socket, {1.10, 1.10}, 0.18);
            }
            else {
                circle(pads, socket, 1.10);
            }

            const V up{y, s * 6.45};
            const V first{y, s * (8.6 + (5.5 - std::abs(k)) * 0.7)};
            const V second{k * 2.54, first.y + s * std::abs(k) * 1.64};
            const V end{k * 2.54, s * 23};
            pad(up, {0.255, 1.1}, 0.12);
            line(traces, up, first, 0.26);
            line(traces, first, second, 0.26);
            line(traces, second, end, 0.26);
            pad(end, {0.71, 1.05}, 0.22);
        }

        for (double t : {-1.0, 1.0}) {
            const V center{s * 28.3, t * 22.7};
            frame(center, 9.45, 2.23, 0.17);
            for (int i = 0; i < 6; ++i) {
                const double x = center.x + (i - 2.5) * 3.06;
                pad({x, t * 21.68}, {0.78, 0.58}, 0.12);
                pad({x, t * 23.72}, {0.78, 0.58}, 0.12);
                line(traces, {x, t * 21.68}, {x, t * 23.72}, 0.28);
            }
            for (int i = 0; i < 5; ++i) {
                const V via{s * (25.7 + i * 2.6), t * (17.875 - (i + 0.5) * 3.25)};
                circle(pads, via, 0.66);
                line(traces, via, {via.x, via.y + t * 1.625}, 0.32);
            }
            for (int i = 0; i < 3; ++i) {
                const V p{s * (9.65 + i * 1.65), t * (10.1 + i * 1.65)};
                const V axis{0.70710678118 * s, -0.70710678118 * t};
                pad(p, {0.72, 0.38}, 0.14, axis);
                pad(p + V{1.55 * s, -1.55 * t}, {0.72, 0.38}, 0.14, axis);
            }
        }
    }

    auto scene = SceneGeometry::fromShapes({});
    const auto add = [&](const char *name, const ShapeList &shapes, QRgb tint) {
        auto geometry = std::make_shared<SceneGeometry>(SceneGeometry::fromShapes(shapes));
        scene.layers.push_back({QString::fromLatin1(name), std::move(geometry), {}, QColor::fromRgb(tint)});
    };
    add("Traces", traces, 0x56baff);
    add("Pads", pads, 0xffc178);
    add("Silkscreen", silk, 0xe1e8f2);
    return scene;
}

} // namespace GerbLens
