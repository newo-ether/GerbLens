#ifndef GERBERDOCUMENT_H
#define GERBERDOCUMENT_H

#include "polarity.h"
#include "vector2d.h"

#include <cstdint>
#include <span>
#include <string>
#include <map>
#include <memory>
#include <QPainterPath>
#include <QTransform>
#include <unordered_map>
#include <variant>
#include <vector>

namespace GerbLens {

struct CircleAperture {
    double diameter;
};

struct RectangleAperture {
    double width;
    double height;
};

struct ObroundAperture {
    double width;
    double height;
};

struct PathAperture {
    QPainterPath path;
};

using Attributes = std::map<std::string, std::string>;

using Aperture = std::variant<
    CircleAperture,
    RectangleAperture,
    ObroundAperture,
    PathAperture
>;

using ApertureId = std::uint32_t;

struct Flash {
    Vector2Dd position;
    ApertureId aperture;
};

struct Draw {
    Vector2Dd start;
    Vector2Dd end;
    ApertureId aperture;
};

struct ArcDraw {
    Vector2Dd start;
    Vector2Dd end;
    Vector2Dd centerOffset;
    ApertureId aperture;
    bool clockwise;
};

struct Region {
    std::vector<QPainterPath> contours;
};

struct ObjectInfo {
    QTransform transform;
    std::shared_ptr<const Attributes> attributes;
};

enum class OperationType : std::uint8_t {
    Flash,
    Draw,
    ArcDraw,
    Region
};

struct Operation {
    std::uint32_t index;
    OperationType type;
    Polarity polarity;
};

struct GerberDocument {
    std::string imageName;
    // Only explicit LN names create groups. Empty names cover unlabelled objects.
    std::vector<std::string> layerNames;
    std::vector<std::uint32_t> operationLayers;
    std::vector<std::uint32_t> centerGroups; // Same flash-then-arc order as Layer::indexCenters.
    std::unordered_map<ApertureId, std::size_t> usage;
    ApertureId apertureAt(std::size_t order) const {
        const auto op = operationData[order];
        switch (op.type) {
        case OperationType::Flash: return flashData[op.index].aperture;
        case OperationType::Draw: return drawData[op.index].aperture;
        case OperationType::ArcDraw: return arcData[op.index].aperture;
        case OperationType::Region: return 0;
        }
        return 0;
    }
    std::unordered_map<ApertureId, Aperture> apertures;

    Attributes fileAttributes;
    std::unordered_map<ApertureId, Attributes> apertureAttributes;
    std::unordered_map<ApertureId, std::string> definitions;
    std::unordered_map<std::size_t, ObjectInfo> info;
    void append(const Region &region, Polarity polarity);
    std::span<const Region> regions() const {
        return regionData;
    }
    void append(const Flash &flash, Polarity polarity);
    void append(const Draw &draw, Polarity polarity);
    void append(const ArcDraw &arc, Polarity polarity);

    std::span<const Flash> flashes() const {
        return flashData;
    }

    std::span<const Draw> draws() const {
        return drawData;
    }

    std::span<const ArcDraw> arcs() const {
        return arcData;
    }

    std::span<const Operation> operations() const {
        return operationData;
    }

private:
    std::vector<Region> regionData;
    std::vector<Flash> flashData;
    std::vector<Draw> drawData;
    std::vector<ArcDraw> arcData;
    std::vector<Operation> operationData;
};

} // namespace GerbLens

#endif // GERBERDOCUMENT_H
