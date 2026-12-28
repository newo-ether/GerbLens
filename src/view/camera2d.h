#ifndef CAMERA2D_H
#define CAMERA2D_H

#include "spring.h"

#include <QPointF>
#include <QTransform>

class Camera2D {
public:
    Camera2D() = default;
    explicit Camera2D(QPointF position, double scale = 1.0);

    QPointF center() const {
        return position;
    }

    double scale() const;
    bool isAnimating() const;

    void pan(QPointF delta);
    void fling(QPointF pixelsPerSecond);
    void stopPan();
    void zoom(double steps, QPointF anchor);
    void zoomToLogScale(double target, QPointF anchor);
    void update(double dt);

    QTransform worldToView(QPointF center) const;

private:
    QPointF position;
    QPointF velocity;

    Spring<double> logScale;
    QPointF zoomAnchor;
};

#endif // CAMERA2D_H
