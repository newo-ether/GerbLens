#pragma once

#include "scenegeometry.h"
#include <QPointF>

namespace GerbLens {

struct FeatureLocation {
    int row = -1;
    unsigned code = 0;
};
QString inspectAt(const SceneGeometry &scene, QPointF world, FeatureLocation *first = nullptr);
QPointF snapAt(const SceneGeometry &scene, QPointF world, double radius);

} // namespace GerbLens
