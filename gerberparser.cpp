#include "gerberparser.h"
#include "gerbercommandreader.h"
#include "gerberstate.h"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <optional>
#include <stdexcept>

namespace GerbLens {

namespace {

ApertureId readApertureId(std::string_view &text) {
    if (!text.starts_with('D')) {
        throw std::runtime_error("Missing aperture D code.");
    }

    ApertureId id{};
    const char *end = text.data() + text.size();
    const auto [ptr, ec] = std::from_chars(text.data() + 1, end, id);

    if (ec != std::errc{} || id < 10 || id > 2'147'483'647) {
        throw std::runtime_error("Invalid aperture ID.");
    }

    text.remove_prefix(ptr - text.data());
    return id;
}

double readApertureSize(std::string_view &text, GerberUnit unit) {
    auto number = text.substr(0, text.find('X'));
    const auto length = number.size();

    if (number.starts_with('+')) {
        number.remove_prefix(1);
    }

    if (number.empty() || number.starts_with('-')) {
        throw std::runtime_error("Invalid aperture size.");
    }

    double value{};
    const char *end = number.data() + number.size();
    const auto [ptr, ec] = std::from_chars(
        number.data(), end, value, std::chars_format::fixed);

    if (ec != std::errc{} || ptr != end) {
        throw std::runtime_error("Invalid aperture size.");
    }

    const double mm = value * millimetersPerUnit(unit);

    if (!std::isfinite(mm)) {
        throw std::runtime_error("Invalid aperture size.");
    }

    text.remove_prefix(length);
    return mm;
}

Aperture readAperture(std::string_view text, GerberUnit unit) {
    if (text.starts_with("C,")) {
        text.remove_prefix(2);
        const double diameter = readApertureSize(text, unit);

        if (!text.empty()) {
            throw std::runtime_error("Unsupported circle parameters.");
        }

        return CircleAperture{diameter};
    }

    if (text.starts_with("R,") || text.starts_with("O,")) {
        const char type = text.front();
        text.remove_prefix(2);
        const double width = readApertureSize(text, unit);

        if (!text.starts_with('X')) {
            throw std::runtime_error("Missing aperture height.");
        }

        text.remove_prefix(1);
        const double height = readApertureSize(text, unit);

        if (width <= 0 || height <= 0) {
            throw std::runtime_error("Invalid aperture dimensions.");
        }

        if (!text.empty()) {
            throw std::runtime_error("Unsupported aperture parameters.");
        }

        if (type == 'R') {
            return RectangleAperture{width, height};
        }

        return ObroundAperture{width, height};
    }

    throw std::runtime_error("Unsupported aperture template.");
}

double readCoordinate(std::string_view &text,
                      CoordinateFormat format,
                      GerberUnit unit) {
    constexpr double divisors[] = {
        1, 10, 100, 1000, 10000, 100000, 1000000
    };

    auto digits = text;
    const bool negative = digits.starts_with('-');

    if (negative || digits.starts_with('+')) {
        digits.remove_prefix(1);
    }

    if (digits.empty()) {
        throw std::runtime_error("Missing coordinate digits.");
    }

    std::uint64_t raw{};
    const char *end = digits.data() + digits.size();
    const auto [ptr, ec] = std::from_chars(digits.data(), end, raw);

    if (ec != std::errc{} ||
        ptr - digits.data() > format.integerDigits + format.decimalDigits) {
        throw std::runtime_error("Invalid coordinate.");
    }

    const double mm = raw / divisors[format.decimalDigits]
                    * millimetersPerUnit(unit);

    text.remove_prefix(ptr - text.data());
    return negative ? -mm : mm;
}

Vector2Dd readPoint(std::string_view &text, const GerberState &state) {
    if (!state.coordinateFormat || !state.unit) {
        throw std::runtime_error("Missing coordinate format or unit.");
    }

    auto remaining = text;

    const auto readAxis = [&](char axis) {
        if (remaining.starts_with(axis)) {
            remaining.remove_prefix(1);
            return readCoordinate(remaining, *state.coordinateFormat, *state.unit);
        }

        if (!state.currentPoint) {
            throw std::runtime_error("Incomplete initial point.");
        }

        return axis == 'X' ? state.currentPoint->x : state.currentPoint->y;
    };

    const Vector2Dd point{readAxis('X'), readAxis('Y')};
    text = remaining;
    return point;
}

Vector2Dd readCenterOffset(std::string_view text,
                          CoordinateFormat format,
                          GerberUnit unit) {
    const auto readAxis = [&](char axis) {
        if (!text.starts_with(axis)) {
            throw std::runtime_error("Missing arc center offset component.");
        }
        text.remove_prefix(1);
        return readCoordinate(text, format, unit);
    };

    const Vector2Dd offset{readAxis('I'), readAxis('J')};
    if (!text.empty()) {
        throw std::runtime_error("Invalid arc center offset.");
    }
    return offset;
}

void executeExtended(std::string_view text,
                     GerberState &state,
                     GerberDocument &document) {
    if (text.starts_with("FS")) {
        if (state.coordinateFormat) {
            throw std::runtime_error("Duplicate format specification.");
        }

        if (text.size() != 10 ||
            !text.starts_with("FSLAX") ||
            text[7] != 'Y') {
            throw std::runtime_error("Unsupported coordinate format.");
        }

        if (text[5] != text[8] || text[6] != text[9]) {
            throw std::runtime_error("Inconsistent coordinate formats.");
        }

        const int integerDigits = text[5] - '0';
        const int decimalDigits = text[6] - '0';

        if (integerDigits < 1 || integerDigits > 6 ||
            decimalDigits < 1 || decimalDigits > 6) {
            throw std::runtime_error("Invalid coordinate digits.");
        }

        state.coordinateFormat = CoordinateFormat{
            static_cast<std::uint8_t>(integerDigits),
            static_cast<std::uint8_t>(decimalDigits)
        };

        return;
    }

    if (text == "MOMM") {
        state.unit = GerberUnit::Millimeter;
        return;
    }

    if (text == "MOIN") {
        state.unit = GerberUnit::Inch;
        return;
    }

    if (text == "IPPOS") {
        return;
    }

    if (text == "LPD") {
        state.polarity = Polarity::Dark;
        return;
    }

    if (text == "LPC") {
        state.polarity = Polarity::Clear;
        return;
    }

    if (text.starts_with("AD")) {
        if (!state.unit) {
            throw std::runtime_error("Missing aperture unit.");
        }

        text.remove_prefix(2);
        const auto id = readApertureId(text);
        const auto aperture = readAperture(text, *state.unit);

        if (!document.apertures.emplace(id, aperture).second) {
            throw std::runtime_error("Duplicate aperture ID.");
        }

        return;
    }

    throw std::runtime_error("Unsupported extended command.");
}

std::optional<OperationCode> takeOperationCode(std::string_view &text) {
    const auto pos = text.rfind('D');
    if (pos == std::string_view::npos) {
        return std::nullopt;
    }

    auto digits = text.substr(pos + 1);
    if (digits.starts_with('0')) {
        digits.remove_prefix(1);
    }
    if (digits.size() != 1 || digits[0] < '1' || digits[0] > '3') {
        return std::nullopt;
    }

    text = text.substr(0, pos);
    return static_cast<OperationCode>(digits[0] - '0');
}

void executeStandard(std::string_view text,
                     GerberState &state,
                     GerberDocument &document) {
    if (text.empty() || text.starts_with("G04")) {
        return;
    }

    if (text == "G01") {
        state.interpolationMode = InterpolationMode::Linear;
        return;
    }

    if (text == "G02") {
        state.interpolationMode = InterpolationMode::Clockwise;
        return;
    }

    if (text == "G03") {
        state.interpolationMode = InterpolationMode::Counterclockwise;
        return;
    }

    if (text == "G75") {
        state.hasG75 = true;
        return;
    }

    auto code = takeOperationCode(text);
    if (!code && text.starts_with('D')) {
        const auto id = readApertureId(text);

        if (!text.empty()) {
            throw std::runtime_error("Invalid aperture selection.");
        }

        if (!document.apertures.contains(id)) {
            throw std::runtime_error("Undefined aperture.");
        }

        state.currentAperture = id;
        return;
    }

    if (!code && (text.starts_with('X') || text.starts_with('Y'))) {
        code = state.lastOperation;
    }
    if (!code) {
        throw std::runtime_error("Unsupported standard command or missing D code.");
    }

    const auto point = readPoint(text, state);
    const bool isArc = *code == OperationCode::Draw &&
        (state.interpolationMode == InterpolationMode::Clockwise ||
         state.interpolationMode == InterpolationMode::Counterclockwise);

    if (!isArc && !text.empty()) {
        throw std::runtime_error("Invalid operation coordinates.");
    }

    switch (*code) {
    case OperationCode::Move:
        break;
    case OperationCode::Flash:
        if (!state.currentAperture) {
            throw std::runtime_error("No aperture selected.");
        }
        document.append(Flash{point, *state.currentAperture}, state.polarity);
        break;
    case OperationCode::Draw:
        if (!state.currentPoint || !state.currentAperture) {
            throw std::runtime_error("Missing draw start point or aperture.");
        }

        if (isArc) {
            if (!state.hasG75) {
                throw std::runtime_error("Missing G75 before arc.");
            }

            const auto offset = readCenterOffset(
                text, *state.coordinateFormat, *state.unit);

            document.append(ArcDraw{
                *state.currentPoint,
                point,
                offset,
                *state.currentAperture,
                state.interpolationMode == InterpolationMode::Clockwise
            }, state.polarity);

            break;
        }

        document.append(Draw{
            *state.currentPoint, point, *state.currentAperture
        }, state.polarity);
        break;
    }
    state.currentPoint = point;
    state.lastOperation = code;
}

} // namespace

GerberDocument parseGerber(std::string_view source) {
    GerberCommandReader reader(source);
    GerberDocument document;
    GerberState state;

    while (auto command = reader.next()) {
        if (command->extended) {
            executeExtended(command->text, state, document);
        }
        else {
            if (command->text == "M02") {
                return document;
            }

            executeStandard(command->text, state, document);
        }
    }

    throw std::runtime_error("Missing M02 end-of-file command.");
}

} // namespace GerbLens
