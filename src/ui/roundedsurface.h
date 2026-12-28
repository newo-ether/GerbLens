#ifndef ROUNDEDSURFACE_H
#define ROUNDEDSURFACE_H

#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

// UI surfaces use only translation and uniform scale. Include the backing store offset.
inline QPainterPath drawRoundedSurface(QPainter &painter, QRectF bounds, double radius,
                                      const QBrush &fill, const QColor &edge) {
    const auto transform = painter.deviceTransform();
    const auto pixels = transform.mapRect(bounds);
    const QRectF snapped(QPointF(std::round(pixels.left()), std::round(pixels.top())),
                         QPointF(std::round(pixels.right()), std::round(pixels.bottom())));
    bounds = transform.inverted().mapRect(snapped);
    const double scale = transform.m11();
    const double width = std::max(1.0, std::round(scale)) / scale;
    radius = std::min({radius, bounds.width() * 0.5, bounds.height() * 0.5});
    QPainterPath outer, inner;
    outer.addRoundedRect(bounds, radius, radius);
    inner.addRoundedRect(bounds.adjusted(width, width, -width, -width), radius - width, radius - width);
    if (fill.isOpaque()) {
        painter.fillPath(outer, edge);
        painter.fillPath(inner, fill);
    }
    else {
        QPainterPath ring = outer;
        ring.setFillRule(Qt::OddEvenFill);
        ring.addPath(inner);
        painter.fillPath(inner, fill);
        painter.fillPath(ring, edge);
    }
    return outer;
}

#endif // ROUNDEDSURFACE_H
