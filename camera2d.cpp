#include "camera2d.h"

#include <algorithm>
#include <cmath>

static double clampScale(double scale) {
    return std::isnan(scale) ? 1.0 : std::clamp(scale, 1e-4, 1e6);
}

Camera2D::Camera2D(QPointF position, double scale):
    position(position),
    scale(clampScale(scale)) {
}

void Camera2D::update(QPointF delta, double zoomSteps, QPointF anchor) {
    position -= QPointF(delta.x(), -delta.y()) / scale;

    if (zoomSteps == 0.0) {
        return;
    }

    const double next = clampScale(scale * std::pow(1.2, zoomSteps));

    position += QPointF(anchor.x(), -anchor.y()) * (1.0 / scale - 1.0 / next);
    scale = next;
}

QTransform Camera2D::worldToView(QPointF center) const {
    QTransform transform;

    transform.translate(center.x(), center.y());
    transform.scale(scale, -scale);
    transform.translate(-position.x(), -position.y());

    return transform;
}
