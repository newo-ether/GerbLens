#ifndef RENDERPARAMS_H
#define RENDERPARAMS_H

#include "aabb.h"

#include <QPointF>
#include <QSize>

namespace GerbLens {

struct RenderParams {
    QPointF cameraCenter;
    double pixelsPerUnit;
    QSize targetSize;

    // For a valid target, padding is measured in physical pixels per edge.
    AABB worldBounds(double padding = 0.0) const {
        Q_ASSERT(pixelsPerUnit > 0.0 && !targetSize.isEmpty() && padding >= 0.0);
        const Vector2Dd center{cameraCenter.x(), cameraCenter.y()};
        const Vector2Dd halfSize{
            targetSize.width() * 0.5 + padding,
            targetSize.height() * 0.5 + padding
        };
        const auto extent = halfSize / pixelsPerUnit;
        return {center - extent, center + extent};
    }
};

} // namespace GerbLens

#endif // RENDERPARAMS_H
