#ifndef CAMERA2D_H
#define CAMERA2D_H

#include <QPointF>
#include <QTransform>

class Camera2D {
public:
    Camera2D() = default;
    explicit Camera2D(QPointF position, double scale = 1.0);

    void update(QPointF delta, double zoomSteps = 0.0, QPointF anchor = {});
    QTransform worldToView(QPointF center) const;

private:
    QPointF position;
    double scale = 1.0;
};

#endif // CAMERA2D_H
