#ifndef GERBERSTATE_H
#define GERBERSTATE_H

#include "gerberdocument.h"

#include <cstdint>
#include <optional>
#include <stdexcept>

namespace GerbLens {

enum class GerberUnit : std::uint8_t {
    Millimeter,
    Inch
};

constexpr double millimetersPerUnit(GerberUnit unit) {
    switch (unit) {
    case GerberUnit::Millimeter:
        return 1.0;
    case GerberUnit::Inch:
        return 25.4;
    }

    throw std::invalid_argument("Invalid Gerber unit.");
}

struct CoordinateFormat {
    std::uint8_t integerDigits;
    std::uint8_t decimalDigits;
};

enum class InterpolationMode : std::uint8_t {
    Linear,
    Clockwise,
    Counterclockwise
};

enum class OperationCode : std::uint8_t {
    Draw = 1,
    Move = 2,
    Flash = 3
};

struct GerberState {
    std::optional<ApertureId> currentAperture;
    std::optional<Vector2Dd> currentPoint;
    std::optional<GerberUnit> unit;
    std::optional<CoordinateFormat> coordinateFormat;
    Polarity polarity = Polarity::Dark;
    std::optional<InterpolationMode> interpolationMode;
    std::optional<OperationCode> lastOperation;
    bool hasG75 = false;
};

} // namespace GerbLens

#endif // GERBERSTATE_H
