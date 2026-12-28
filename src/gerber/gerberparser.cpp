#include "gerberparser.h"
#include "loadcancel.h"
#include "aperturemacro.h"
#include "gerbercommandreader.h"
#include "gerberstate.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace GerbLens {
namespace {

using Text = std::string_view;
using Point = Vector2Dd;
using Mode = InterpolationMode;
using Code = OperationCode;
using Object = std::variant<Flash, Draw, ArcDraw, Region>;

void check(bool valid, const char *message) {
    if (!valid) {
        throw std::runtime_error(message);
    }
}

unsigned number(Text &text) {
    unsigned n{};
    check(!text.empty(), "Missing integer.");
    auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), n);
    check(ec == std::errc{}, "Invalid integer.");
    text.remove_prefix(end - text.data());
    return n;
}

unsigned apertureId(Text &text) {
    check(text.starts_with('D'), "Missing aperture D code.");
    text.remove_prefix(1);
    const auto id = number(text);
    check(id >= 10 && id <= 2147483647, "Invalid aperture ID.");
    return id;
}

Text numericField(Text &text, char key) {
    check(text.starts_with(key), "Missing numeric field.");
    text.remove_prefix(1);
    auto value = text.substr(0, text.find_first_not_of("-+0123456789."));
    text.remove_prefix(value.size());
    return value;
}

Point mapPoint(const QTransform &t, Point p) {
    const auto v = t.map(QPointF(p.x, p.y));
    return {v.x(), v.y()};
}

Point singleQuadrant(Point delta, Point ij, bool cw) {
    double best = 1e100;
    Point result{};
    for (double x : {ij.x, -ij.x}) {
        for (double y : {ij.y, -ij.y}) {
            const Point c{x, y};
            const double angle = std::atan2(Point::Cross(-c, delta - c), Point::Dot(-c, delta - c)) * (cw ? -1 : 1);
            const double error = std::abs(Point::Length(c) - Point::Length(delta - c));
            if (angle > 0 && angle <= std::numbers::pi / 2 + 0.001 && error < best) {
                result = c;
                best = error;
            }
        }
    }
    check(best < 1e100, "Invalid G74 arc.");
    return result;
}

struct Item {
    Object object;
    Polarity polarity;
    ObjectInfo info;
    std::uint32_t group = 0;
};

struct Group {
    ApertureId id = 0;
    unsigned nx = 1, ny = 1;
    Point step;
    std::vector<Item> items;
};

struct Parser {
    GerberDocument doc;
    GerberState state;
    std::vector<std::string> names{std::string{}};
    std::unordered_map<std::string, std::uint32_t> named{{"", 0}};
    std::unordered_map<std::uint32_t, std::uint32_t> usedGroups;
    std::uint32_t currentGroup = 0;
    Macros macros;
    std::vector<Group> stack;
    std::unordered_map<ApertureId, std::vector<Item>> blocks;
    Attributes apertureAttrs, objectAttrs;
    std::shared_ptr<const Attributes> snapshot;
    std::optional<Region> region;
    Point contourStart;
    bool trailing = false, incremental = false, g74 = false;
    double rotation = 0, scale = 1;
    Point mirror{1, 1};
    std::size_t count = 0;
    static constexpr std::size_t budget = 8000000;

    double unit() const {
        check(state.unit.has_value(), "Missing unit.");
        return millimetersPerUnit(*state.unit);
    }

    double coord(Text &text, char key) const {
        check(state.coordinateFormat.has_value(), "Missing coordinate format.");
        auto token = numericField(text, key);
        const double value = decimal(token);
        if (token.find('.') != Text::npos) {
            return value * unit();
        }
        const auto fmt = *state.coordinateFormat;
        const int digits = int(token.size()) - int(token.starts_with('-') || token.starts_with('+'));
        const int total = fmt.integerDigits + fmt.decimalDigits;
        check(digits <= total, "Too many coordinate digits.");
        const int power = fmt.decimalDigits - (trailing ? total - digits : 0);
        return value / std::pow(10., power) * unit();
    }

    QTransform transform() const {
        QTransform t;
        t.rotate(rotation);
        t.scale(mirror.x * scale, mirror.y * scale);
        return t;
    }

    void store(Item item) {
        check(++count <= budget, "Expanded Gerber object limit exceeded.");
        if (!stack.empty()) {
            stack.back().items.push_back(std::move(item));
            return;
        }
        const auto order = doc.operations().size();
        std::visit([&](const auto &obj) { doc.append(obj, item.polarity); }, item.object);
        if (const auto id = doc.apertureAt(order)) {
            ++doc.usage[id];
        }
        if (item.group || !doc.operationLayers.empty()) {
            if (doc.operationLayers.empty() && order) {
                doc.layerNames.emplace_back();
                usedGroups.emplace(0, 0);
                doc.operationLayers.resize(order, 0);
            }
            const auto [it, inserted] = usedGroups.emplace(item.group, doc.layerNames.size());
            if (inserted) {
                doc.layerNames.push_back(names[item.group]);
            }
            doc.operationLayers.push_back(it->second);
        }
        if (item.info.attributes || !item.info.transform.isIdentity()) {
            doc.info.emplace(order, std::move(item.info));
        }
    }

    void place(const std::vector<Item> &items, Point offset, const QTransform &t, bool flip, bool block = false) {
        const auto move = [&](Point point) { return mapPoint(t, point) + offset; };
        for (auto item : items) {
            LoadScope::checkpoint();
            if (flip) {
                item.polarity = item.polarity == Polarity::Dark ? Polarity::Clear : Polarity::Dark;
            }
            std::visit([&]<typename T>(T &obj) {
                if constexpr (std::is_same_v<T, Region>) {
                    for (auto &path : obj.contours) {
                        path = t.map(path).translated(offset.x, offset.y);
                    }
                }
                else if constexpr (std::is_same_v<T, Flash>) {
                    obj.position = move(obj.position);
                }
                else {
                    obj.start = move(obj.start);
                    obj.end = move(obj.end);
                    if constexpr (std::is_same_v<T, ArcDraw>) {
                        obj.centerOffset = mapPoint(t, obj.centerOffset);
                        obj.clockwise ^= t.determinant() < 0;
                    }
                }
            }, item.object);
            if (block) {
                item.group = currentGroup;
            }
            item.info.transform *= t;
            store(std::move(item));
        }
    }

    void add(Object object) {
        if (!snapshot && !objectAttrs.empty()) {
            snapshot = std::make_shared<Attributes>(objectAttrs);
        }
        ObjectInfo info{transform(), snapshot};
        if (std::holds_alternative<Region>(object)) {
            info.transform.reset();
            if (!apertureAttrs.empty()) {
                auto attrs = objectAttrs;
                attrs.insert(apertureAttrs.begin(), apertureAttrs.end());
                info.attributes = std::make_shared<Attributes>(std::move(attrs));
            }
        }
        store({std::move(object), state.polarity, std::move(info), currentGroup});
    }

    void closeGroup(bool block) {
        check(!stack.empty() && bool(stack.back().id) == block, "Unmatched AB or SR.");
        auto group = std::move(stack.back());
        stack.pop_back();
        if (block) {
            check(!doc.apertures.contains(group.id) && blocks.emplace(group.id, std::move(group.items)).second,
                  "Duplicate block ID.");
            state.currentPoint.reset();
            return;
        }
        if (group.items.empty()) {
            return;
        }
        check(group.nx <= (budget - count) / group.items.size() / group.ny, "SR expansion too large.");
        for (unsigned x = 0; x < group.nx; ++x) {
            for (unsigned y = 0; y < group.ny; ++y) {
                place(group.items, {x * group.step.x, y * group.step.y}, {}, false);
            }
        }
    }

    void attribute(Text text) {
        const char type = text[1];
        text.remove_prefix(2);
        const auto split = text.find(',');
        const std::string key(text.substr(0, split));
        if (type == 'D') {
            for (auto *attrs : {&apertureAttrs, &objectAttrs}) {
                if (key.empty()) {
                    attrs->clear();
                }
                else {
                    attrs->erase(key);
                }
            }
        }
        else {
            auto &attrs = type == 'F' ? doc.fileAttributes : type == 'A' ? apertureAttrs : objectAttrs;
            attrs[key] = split == Text::npos ? "" : std::string(text.substr(split + 1));
        }
        snapshot.reset();
    }

    void extended(Text text) {
        // GerbMagic writes LN and LP in a single multiline parameter block.
        // Normalize each command separately so spaces within names survive.
        constexpr Text space = " \r\n\t";
        text.remove_prefix(std::min(text.size(), text.find_first_not_of(space)));
        text = text.substr(0, text.find_last_not_of(space) + 1);
        std::string compact;
        if (!text.starts_with("LN") && !text.starts_with("IN") && !text.starts_with('T') &&
            text.find_first_of(space) != Text::npos) {
            compact = text;
            std::erase_if(compact, [=](char c) { return space.find(c) != Text::npos; });
            text = compact;
        }
        if (text.empty()) {
            return;
        }
        check(!region, "Extended command inside G36.");
        if (text.starts_with("TF") || text.starts_with("TA") || text.starts_with("TO") || text.starts_with("TD")) {
            attribute(text);
        }
        else if (text.starts_with("FS")) {
            check(!state.coordinateFormat && text.size() == 10 && text[4] == 'X' && text[7] == 'Y' &&
                  text.substr(5, 2) == text.substr(8, 2) && (text[2] == 'L' || text[2] == 'T') &&
                  (text[3] == 'A' || text[3] == 'I') && text[5] >= '1' && text[5] <= '6' &&
                  text[6] >= '0' && text[6] <= '6', "Unsupported coordinate format.");
            trailing = text[2] == 'T';
            incremental = text[3] == 'I';
            state.coordinateFormat = CoordinateFormat{std::uint8_t(text[5] - '0'), std::uint8_t(text[6] - '0')};
        }
        else if (text == "MOMM" || text == "MOIN") {
            state.unit = text == "MOMM" ? GerberUnit::Millimeter : GerberUnit::Inch;
        }
        else if (text == "LPD" || text == "LPC") {
            state.polarity = text == "LPD" ? Polarity::Dark : Polarity::Clear;
        }
        else if (text.starts_with("LM")) {
            check(text == "LMN" || text == "LMX" || text == "LMY" || text == "LMXY", "Invalid LM.");
            mirror = {text.find('X') == Text::npos ? 1. : -1., text.find('Y') == Text::npos ? 1. : -1.};
        }
        else if (text.starts_with("LR")) {
            rotation = decimal(text.substr(2));
        }
        else if (text.starts_with("LS")) {
            scale = decimal(text.substr(2));
            check(scale > 0 && scale <= 1e6, "Invalid LS.");
        }
        else if (text.starts_with("AM")) {
            const auto split = text.find('*');
            check(split != Text::npos && split > 2, "Invalid aperture macro.");
            check(macros.emplace(text.substr(2, split - 2), text.substr(split + 1)).second, "Duplicate macro.");
        }
        else if (text.starts_with("AD")) {
            text.remove_prefix(2);
            auto id = apertureId(text);
            check(!blocks.contains(id) && doc.apertures.emplace(id, defineAperture(text, unit(), macros)).second,
                  "Duplicate aperture ID.");
            doc.definitions.emplace(id, text);
            if (!apertureAttrs.empty()) {
                doc.apertureAttributes.emplace(id, apertureAttrs);
            }
        }
        else if (text == "AB" || text == "SR") {
            closeGroup(text == "AB");
        }
        else if (text.starts_with("AB") || text.starts_with("SR")) {
            check(stack.size() < 32, "Excessive nesting.");
            const bool block = text.starts_with("AB");
            text.remove_prefix(2);
            Group g;
            if (block) {
                g.id = apertureId(text);
                state.currentPoint.reset();
            }
            else {
                check(text.starts_with('X'), "Invalid SR X.");
                text.remove_prefix(1);
                g.nx = number(text);
                check(text.starts_with('Y'), "Invalid SR Y.");
                text.remove_prefix(1);
                g.ny = number(text);
                g.step = {decimal(numericField(text, 'I')) * unit(), decimal(numericField(text, 'J')) * unit()};
                check(g.nx && g.ny && g.step.x >= 0 && g.step.y >= 0, "Invalid SR parameters.");
            }
            check(text.empty(), "Unexpected AB/SR fields.");
            stack.push_back(std::move(g));
        }
        else if (text.starts_with("SF") || text.starts_with("MI") || text.starts_with("OF")) {
            const double identity = text.starts_with("SF") ? 1 : 0;
            text.remove_prefix(2);
            for (char key : {'A', 'B'}) {
                if (text.starts_with(key)) {
                    check(decimal(numericField(text, key)) == identity, "Nonidentity legacy image transform.");
                }
            }
            check(text.empty(), "Invalid legacy transform.");
        }
        else if (text.starts_with("IN")) {
            doc.imageName = text.substr(2);
        }
        else if (text.starts_with("LN")) {
            auto [it, inserted] = named.emplace(text.substr(2), names.size());
            if (inserted) {
                names.push_back(it->first);
            }
            currentGroup = it->second;
        }
        else if (text != "IPPOS" && text != "ASAXBY" && text != "IR0") {
            throw std::runtime_error("Unsupported extended command " + std::string(text.substr(0, 24)));
        }
    }

    void closeContour() {
        if (!region->contours.empty()) {
            check(state.currentPoint && state.currentPoint->x == contourStart.x && state.currentPoint->y == contourStart.y &&
                  !region->contours.back().isEmpty(), "Open or empty region contour.");
            region->contours.back().closeSubpath();
        }
    }

    void standard(Text text) {
        while (text.starts_with('G')) {
            text.remove_prefix(1);
            const auto g = number(text);
            switch (g) {
            case 1: state.interpolationMode = Mode::Linear; break;
            case 2: state.interpolationMode = Mode::Clockwise; break;
            case 3: state.interpolationMode = Mode::Counterclockwise; break;
            case 4:
                if (text.starts_with(" #@! T")) {
                    extended(text.substr(5));
                }
                return;
            case 36:
                check(!region, "Nested G36.");
                region.emplace();
                break;
            case 37:
                check(region && !region->contours.empty(), "Unmatched or empty G37.");
                closeContour();
                add(std::move(*region));
                region.reset();
                break;
            case 54: case 55: break;
            case 70: state.unit = GerberUnit::Inch; break;
            case 71: state.unit = GerberUnit::Millimeter; break;
            case 74: case 75: state.hasG75 = g == 75; g74 = g == 74; break;
            case 90: case 91: incremental = g == 91; break;
            default: throw std::runtime_error("Unsupported G" + std::to_string(g));
            }
        }
        if (text.empty()) {
            return;
        }
        auto code = state.lastOperation;
        if (const auto pos = text.find('D'); pos != Text::npos) {
            auto digits = text.substr(pos + 1);
            const auto d = number(digits);
            check(digits.empty(), "Invalid D code.");
            if (d >= 10) {
                check(!region && !pos && (doc.apertures.contains(d) || blocks.contains(d)), "Invalid aperture selection.");
                state.currentAperture = d;
                return;
            }
            check(d >= 1 && d <= 3, "Invalid operation.");
            code = Code(d);
            text = text.substr(0, pos);
        }
        check(code.has_value(), "Missing D code.");
        const auto previous = state.currentPoint.value_or(Point{});
        const auto axis = [&](char key, double old) {
            if (text.starts_with(key)) {
                return coord(text, key) + (incremental ? old : 0.0);
            }
            check(state.currentPoint.has_value() || incremental, "Incomplete initial point.");
            return old;
        };
        const Point p{axis('X', previous.x), axis('Y', previous.y)};
        const bool arc = *code == Code::Draw && state.interpolationMode.value_or(Mode::Linear) != Mode::Linear;
        const bool cw = state.interpolationMode == Mode::Clockwise;
        Point offset;
        if (arc) {
            check(g74 || state.hasG75, "Missing G74 or G75 before arc.");
            if (text.starts_with('I')) {
                offset.x = coord(text, 'I');
            }
            if (text.starts_with('J')) {
                offset.y = coord(text, 'J');
            }
            if (g74) {
                offset = singleQuadrant(p - previous, offset, cw);
            }
        }
        check(text.empty(), "Invalid operation coordinates.");
        if (region) {
            if (*code == Code::Move) {
                closeContour();
                contourStart = p;
                region->contours.emplace_back().moveTo(p.x, p.y);
            }
            else {
                check(*code == Code::Draw && !region->contours.empty(), "Region must start with D02 and contain only draws.");
                auto &path = region->contours.back();
                if (arc) {
                    traceArc(path, previous, p, offset, cw);
                }
                else {
                    path.lineTo(p.x, p.y);
                }
            }
        }
        else if (*code != Code::Move) {
            check(state.currentAperture.has_value(), "No aperture selected.");
            const auto id = *state.currentAperture;
            if (*code == Code::Flash) {
                if (auto it = blocks.find(id); it != blocks.end()) {
                    place(it->second, p, transform(), state.polarity == Polarity::Clear, true);
                }
                else {
                    add(Flash{p, id});
                }
            }
            else {
                check(state.currentPoint && !blocks.contains(id), "Missing draw start or invalid aperture.");
                if (arc) {
                    add(ArcDraw{previous, p, offset, id, cw});
                }
                else {
                    add(Draw{previous, p, id});
                }
            }
        }
        state.currentPoint = p;
        state.lastOperation = code;
    }
};

} // namespace

GerberDocument parseGerber(Text source) {
    if (source.starts_with("\xef\xbb\xbf")) {
        source.remove_prefix(3);
    }
    Parser parser;
    GerberCommandReader reader(source);
    std::size_t index = 0;
    while (auto command = reader.next()) {
        if ((++index & 1023) == 0) {
            LoadScope::checkpoint();
        }
        try {
            Text text = command->text;
            std::string compact;
            if (!command->extended && text.find_first_of("\r\n\t ") != Text::npos && !text.starts_with("G04")) {
                compact = text;
                std::erase_if(compact, [](char c) { return c == ' ' || c == '\r' || c == '\n' || c == '\t'; });
                text = compact;
            }
            if (command->extended) {
                while (!text.empty()) {
                    text.remove_prefix(std::min(text.size(), text.find_first_not_of(" \r\n\t")));
                    const auto end = text.starts_with("AM") ? Text::npos : text.find('*');
                    parser.extended(text.substr(0, end));
                    if (end == Text::npos) {
                        break;
                    }
                    text.remove_prefix(end + 1);
                }
            }
            else if (text == "M02" || text == "M2") {
                check(!parser.region && parser.stack.empty(), "Unterminated region, block or repeat.");
                auto &doc = parser.doc;
                if (doc.layerNames.size() > 1) {
                    const auto flashes = doc.flashes().size();
                    doc.centerGroups.resize(flashes + doc.arcs().size());
                    for (std::size_t i = 0; i < doc.operations().size(); ++i) {
                        LoadScope::checkpoint();
                        const auto op = doc.operations()[i];
                        if (op.type == OperationType::Flash) {
                            doc.centerGroups[op.index] = doc.operationLayers[i];
                        }
                        else if (op.type == OperationType::ArcDraw) {
                            doc.centerGroups[flashes + op.index] = doc.operationLayers[i];
                        }
                    }
                }
                return std::move(parser.doc);
            }
            else {
                parser.standard(text);
            }
        }
        catch (const std::exception &e) {
            throw std::runtime_error("Command " + std::to_string(index) + ": " + e.what());
        }
    }
    throw std::runtime_error("Missing M02 end-of-file command.");
}

} // namespace GerbLens
