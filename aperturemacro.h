#pragma once

#include "gerberdocument.h"
#include <string_view>

namespace GerbLens {

using Macros = std::unordered_map<std::string, std::string>;

double decimal(std::string_view text);
Aperture defineAperture(std::string_view text, double unit, const Macros &macros);
void traceArc(QPainterPath &path, Vector2Dd start, Vector2Dd end,
              Vector2Dd offset, bool clockwise);

} // namespace GerbLens
