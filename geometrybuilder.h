#ifndef GEOMETRYBUILDER_H
#define GEOMETRYBUILDER_H

#include "gerberdocument.h"
#include "shape.h"

namespace GerbLens {

ShapeList buildGeometry(const GerberDocument &document);

} // namespace GerbLens

#endif // GEOMETRYBUILDER_H
