#ifndef RENDERPARAMS_H
#define RENDERPARAMS_H

#include <QPointF>
#include <QSize>

namespace GerbLens {

struct RenderParams {
    QPointF cameraCenter;
    double pixelsPerUnit;
    QSize targetSize;
};

} // namespace GerbLens

#endif // RENDERPARAMS_H
