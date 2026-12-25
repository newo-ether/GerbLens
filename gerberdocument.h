#ifndef GERBERDOCUMENT_H
#define GERBERDOCUMENT_H

#include "polarity.h"
#include "vector2d.h"

#include <cstdint>
#include <span>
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

using Aperture = std::variant<
    CircleAperture,
    RectangleAperture,
    ObroundAperture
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

enum class OperationType : std::uint8_t {
    Flash,
    Draw,
    ArcDraw
};

struct Operation {
    std::uint32_t index;
    OperationType type;
    Polarity polarity;
};

struct GerberDocument {
    std::unordered_map<ApertureId, Aperture> apertures;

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
    std::vector<Flash> flashData;
    std::vector<Draw> drawData;
    std::vector<ArcDraw> arcData;
    std::vector<Operation> operationData;
};

} // namespace GerbLens

#endif // GERBERDOCUMENT_H
