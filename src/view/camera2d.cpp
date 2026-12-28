#include "camera2d.h"

#include <algorithm>
#include <cmath>

constexpr double minScale = 1e-4;
constexpr double maxScale = 1e6;

static double clampScale(double scale) {
    return std::isnan(scale) ? 1.0 : std::clamp(scale, minScale, maxScale);
}

Camera2D::Camera2D(QPointF position, double scale):
    position(position),
    logScale(std::log(clampScale(scale))) {
}

double Camera2D::scale() const {
    if (logScale.position <= std::log(minScale)) {
        return minScale;
    }
    if (logScale.position >= std::log(maxScale)) {
        return maxScale;
    }
    return std::exp(logScale.position);
}

bool Camera2D::isAnimating() const {
    return !velocity.isNull() || logScale.position != logScale.target || logScale.velocity != 0.0;
}

void Camera2D::pan(QPointF delta) {
    position -= QPointF(delta.x(), -delta.y()) / scale();
}

void Camera2D::fling(QPointF pixelsPerSecond) {
    velocity = pixelsPerSecond;
}

void Camera2D::stopPan() {
    velocity = {};
}

void Camera2D::zoom(double steps, QPointF anchor) {
    zoomToLogScale(logScale.target + std::log(1.2) * steps, anchor);
}

void Camera2D::zoomToLogScale(double target, QPointF anchor) {
    stopPan();
    zoomAnchor = anchor;
    logScale.target = std::clamp(target, std::log(minScale), std::log(maxScale));
}

void Camera2D::update(double dt) {
    const double previous = scale();

    logScale.update(dt);

    if (std::abs(logScale.position - logScale.target) < 1e-7 &&
        std::abs(logScale.velocity) < 1e-6) {
        logScale.position = logScale.target;
        logScale.velocity = 0.0;
    }

    const double current = scale();

    position += QPointF(zoomAnchor.x(), -zoomAnchor.y())
              * (1.0 / previous - 1.0 / current);

    if (!velocity.isNull()) {
        constexpr double damping = 10.0;
        const double decay = std::exp(-damping * dt);
        pan(velocity * ((1.0 - decay) / damping));
        velocity *= decay;

        if (std::hypot(velocity.x(), velocity.y()) < 1.0) {
            stopPan();
        }
    }
}

QTransform Camera2D::worldToView(QPointF center) const {
    const double current = scale();
    QTransform transform;

    transform.translate(center.x(), center.y());
    transform.scale(current, -current);
    transform.translate(-position.x(), -position.y());

    return transform;
}
