#pragma once

#include "shape.h"
#include <QPainterPath>

namespace GerbLens {

std::vector<TrianglePOD> tessellate(const QPainterPath &path);

} // namespace GerbLens
