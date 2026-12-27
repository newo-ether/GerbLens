#include "aperturemacro.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace GerbLens {
namespace {

using Text = std::string_view;
constexpr double pi = std::numbers::pi;

void require(bool ok) {
    if (!ok) {
        throw std::runtime_error("Invalid aperture or macro expression.");
    }
}

double checked(double n) {
    require(std::isfinite(n) && std::abs(n) <= 1e10);
    return n;
}

int integer(double n, int low, int high) {
    require(n >= low && n <= high && std::floor(n) == n);
    return int(n);
}

Text take(Text &text, char delimiter) {
    auto part = text.substr(0, text.find(delimiter));
    text.remove_prefix(part.size() + (part.size() != text.size()));
    return part;
}

struct Expression {
    Text input;
    const std::unordered_map<int, double> &variables;

    bool accept(char c) {
        if (!input.starts_with(c)) {
            return false;
        }
        input.remove_prefix(1);
        return true;
    }

    double factor(int depth) {
        require(depth < 64);
        if (accept('-')) {
            return -factor(depth + 1);
        }
        if (accept('+')) {
            return factor(depth + 1);
        }
        if (accept('(')) {
            const auto n = sum(depth + 1);
            require(accept(')'));
            return n;
        }
        const bool variable = accept('$');
        auto token = input.substr(0, input.find_first_not_of(variable ? "0123456789" : "0123456789."));
        input.remove_prefix(token.size());
        const auto n = decimal(token);
        if (!variable) {
            return n;
        }
        const int id = integer(n, 1, 2147483647);
        const auto it = variables.find(id);
        return it == variables.end() ? 0.0 : it->second;
    }

    double product(int depth) {
        double n = factor(depth);
        for (;;) {
            if (accept('x') || accept('X')) {
                n = checked(n * factor(depth));
            }
            else if (accept('/')) {
                const double divisor = factor(depth);
                require(divisor != 0);
                n = checked(n / divisor);
            }
            else {
                return n;
            }
        }
    }

    double sum(int depth = 0) {
        double n = product(depth);
        for (;;) {
            if (accept('+')) {
                n = checked(n + product(depth));
            }
            else if (accept('-')) {
                n = checked(n - product(depth));
            }
            else {
                return n;
            }
        }
    }
};

// Build polygonal curves explicitly. Qt's default curve flattening depends on
// device units and is too coarse when the coordinates are millimetres.
void curve(QPainterPath &p, Vector2Dd center, double r, double angle, double sweep) {
    require(r > 0 && std::isfinite(r));
    const double step = 2 * std::acos(std::clamp(1.0 - 0.00002 / r, 0.0, 1.0));
    const int n = int(std::clamp(std::ceil(std::abs(sweep) / step), 4.0, 65536.0));
    for (int k = 1; k < n; ++k) {
        const double a = angle + sweep * k / n;
        p.lineTo(center.x + r * std::cos(a), center.y + r * std::sin(a));
    }
}

QPainterPath disk(double x, double y, double d) {
    require(d >= 0);
    QPainterPath p;
    if (d > 0) {
        p.moveTo(x + d / 2, y);
        curve(p, {x, y}, d / 2, 0, 2 * pi);
        p.closeSubpath();
    }
    return p;
}

QPainterPath box(double x, double y, double w, double h) {
    require(w >= 0 && h >= 0);
    QPainterPath p;
    if (w && h) {
        p.addRect(x - w / 2, y - h / 2, w, h);
    }
    return p;
}

QPainterPath polygon(double x, double y, double diameter, int sides) {
    require(diameter > 0);
    QPainterPath p;
    p.moveTo(x + diameter / 2, y);
    for (int i = 1; i < sides; ++i) {
        const double a = 2 * pi * i / sides;
        p.lineTo(x + diameter / 2 * std::cos(a), y + diameter / 2 * std::sin(a));
    }
    p.closeSubpath();
    return p;
}

QPainterPath macro(Text body, const std::vector<double> &args, double unit) {
    std::unordered_map<int, double> vars;
    for (std::size_t i = 0; i < args.size(); ++i) {
        vars[int(i + 1)] = args[i];
    }
    const auto eval = [&](Text token) {
        Expression expr{token, vars};
        const auto value = expr.sum();
        require(expr.input.empty());
        return value;
    };
    QPainterPath ink;
    while (!body.empty()) {
        auto line = take(body, '*');
        if (line.empty() || line.starts_with('0')) {
            continue;
        }
        if (line.starts_with('$')) {
            line.remove_prefix(1);
            const auto id = integer(decimal(take(line, '=')), 1, 2147483647);
            vars[id] = eval(line);
            continue;
        }
        std::vector<double> v;
        while (!line.empty()) {
            v.push_back(eval(take(line, ',')));
        }
        const int code = integer(v.at(0), 1, 22);
        const auto mm = [&](int i) { return checked(v.at(i) * unit); };
        const bool add = code == 7 || code == 6 || integer(v.at(1), 0, 1);
        double angle = v.back();
        QPainterPath p;
        switch (code) {
        case 1:
            require(v.size() == 5 || v.size() == 6);
            if (v.size() == 5) {
                angle = 0;
            }
            p = disk(mm(3), mm(4), mm(2));
            break;
        case 2:
        case 20: {
            require(v.size() == 8);
            const double dx = mm(5) - mm(3), dy = mm(6) - mm(4);
            QTransform t;
            t.translate((mm(3) + mm(5)) / 2, (mm(4) + mm(6)) / 2);
            t.rotateRadians(std::atan2(dy, dx));
            p = t.map(box(0, 0, std::hypot(dx, dy), mm(2)));
            break;
        }
        case 21:
        case 22: {
            require(v.size() == 7);
            const double shift = code == 22 ? 0.5 : 0;
            p = box(mm(4) + shift * mm(2), mm(5) + shift * mm(3), mm(2), mm(3));
            break;
        }
        case 4: {
            const int n = integer(v.at(2), 3, 5000);
            require(v.size() == std::size_t(2 * n + 6));
            p.moveTo(mm(3), mm(4));
            for (int i = 1; i <= n; ++i) {
                p.lineTo(mm(3 + 2 * i), mm(4 + 2 * i));
            }
            require(p.currentPosition() == QPointF(mm(3), mm(4)));
            p.closeSubpath();
            break;
        }
        case 5:
            require(v.size() == 7);
            p = polygon(mm(3), mm(4), mm(5), integer(v[2], 3, 12));
            break;
        case 6: {
            require(v.size() == 10 && mm(4) > 0 && mm(5) >= 0);
            const int count = integer(v[6], 0, 4096);
            double d = mm(3);
            for (int k = 0; k < count && d > 0; ++k) {
                p.addPath(disk(mm(1), mm(2), d));
                d -= 2 * mm(4);
                if (d > 0) {
                    p.addPath(disk(mm(1), mm(2), d));
                }
                d -= 2 * mm(5);
            }
            p = p.united(box(mm(1), mm(2), mm(7), mm(8)))
                    .united(box(mm(1), mm(2), mm(8), mm(7)));
            break;
        }
        case 7:
            require(v.size() == 7 && mm(3) > mm(4));
            p = disk(mm(1), mm(2), mm(3));
            p.addPath(disk(mm(1), mm(2), mm(4)));
            p = p.subtracted(box(mm(1), mm(2), mm(5), mm(3) * 2))
                 .subtracted(box(mm(1), mm(2), mm(3) * 2, mm(5)));
            break;
        default:
            throw std::runtime_error("Unsupported macro primitive " + std::to_string(code));
        }
        p = QTransform().rotate(angle).map(p);
        // Exposure off removes only the material accumulated in this aperture.
        ink = add ? ink.united(p) : ink.subtracted(p);
    }
    return ink;
}

} // namespace

double decimal(Text text) {
    if (text.starts_with('+')) {
        text.remove_prefix(1);
    }
    require(!text.empty());
    double n{};
    auto end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, n, std::chars_format::fixed);
    require(result.ec == std::errc{} && result.ptr == end);
    return checked(n);
}

Aperture defineAperture(Text text, double unit, const Macros &macros) {
    const auto name = take(text, ',');
    std::vector<double> v;
    require(!text.ends_with('X'));
    while (!text.empty()) {
        v.push_back(decimal(take(text, 'X')));
    }
    if (auto it = macros.find(std::string(name)); it != macros.end()) {
        return PathAperture{macro(it->second, v, unit)};
    }
    const double w = checked(v.at(0) * unit);
    require(w >= 0);
    std::size_t hole = 1;
    QPainterPath p;
    if (name == "C") {
        if (v.size() == 1) {
            return CircleAperture{w};
        }
        p = disk(0, 0, w);
    }
    else if (name == "P") {
        hole = 3;
        p = polygon(0, 0, w, integer(v.at(1), 3, 12));
        if (v.size() >= 3) {
            p = QTransform().rotate(v[2]).map(p);
        }
    }
    else if (name == "R" || name == "O") {
        hole = 2;
        const double h = checked(v.at(1) * unit);
        require(w > 0 && h > 0);
        if (v.size() == 2) {
            if (name == "R") {
                return RectangleAperture{w, h};
            }
            return ObroundAperture{w, h};
        }
        if (name == "R") {
            p = box(0, 0, w, h);
        }
        else {
            const double d = std::min(w, h), dx = (w - d) / 2, dy = (h - d) / 2;
            p = disk(dx, dy, d).united(disk(-dx, -dy, d))
                    .united(box(0, 0, dx ? 2 * dx : d, dy ? 2 * dy : d));
            if (!dx && !dy) {
                p = disk(0, 0, d);
            }
        }
    }
    else {
        throw std::runtime_error("Undefined aperture template " + std::string(name));
    }
    require(v.size() <= hole + 2);
    if (v.size() > hole) {
        const double d = v[hole] * unit;
        p = p.subtracted(v.size() == hole + 1 ? disk(0, 0, d) : box(0, 0, d, v[hole + 1] * unit));
    }
    return PathAperture{p};
}

void traceArc(QPainterPath &path, Vector2Dd start, Vector2Dd end,
              Vector2Dd offset, bool clockwise) {
    const auto chord = end - start;
    const double r = Vector2Dd::Length(offset);
    require(r > 0 && Vector2Dd::Length(chord - offset) > 0);
    const double startAngle = std::atan2(-offset.y, -offset.x);
    double sweep = std::atan2(Vector2Dd::Cross(-offset, chord - offset),
                              Vector2Dd::Dot(-offset, chord - offset));
    if (clockwise && sweep >= 0) {
        sweep -= 2 * pi;
    }
    if (!clockwise && sweep <= 0) {
        sweep += 2 * pi;
    }
    curve(path, start + offset, r, startAngle, sweep);
    path.lineTo(end.x, end.y);
}

} // namespace GerbLens
