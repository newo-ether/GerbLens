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
    // Tile center relative to the full image center, in pixels with Y up.
    QPointF pixelOffset{};
    bool mask = false;
    bool antialias = true;
    bool cull = true;
    bool reuseVisibility = false;
    bool ordered = false;
    enum class Culling { Auto, Cpu, Compute };
    Culling culling = Culling::Auto;
    bool interactive = false;
    // Internal composite pass uniforms. The caller's export settings stay unchanged.
    bool filterGroups = false;
    unsigned highlight = 0;

    // For a valid target, padding is measured in physical pixels per edge.
    AABB worldBounds(double padding = 0.0) const {
        Q_ASSERT(pixelsPerUnit > 0.0 && !targetSize.isEmpty() && padding >= 0.0);
        const auto tileCenter = cameraCenter + pixelOffset / pixelsPerUnit;
        const Vector2Dd center{tileCenter.x(), tileCenter.y()};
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
