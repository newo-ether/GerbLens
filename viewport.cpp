#include "viewport.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>

Viewport::Viewport(QWidget *parent, Camera2D camera):
    QWidget(parent),
    camera(camera) {
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
}

void Viewport::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setWorldTransform(camera.worldToView(QRectF(rect()).center()));

    const QPointF a(-80.0, -30.0);
    const QPointF b(80.0, 30.0);
    const QColor copper = palette().windowText().color();

    painter.setPen(QPen(copper, 8.0));
    painter.drawLine(a, b);

    painter.setPen(Qt::NoPen);
    painter.setBrush(copper);
    painter.drawEllipse(a, 16.0, 16.0);
    painter.drawEllipse(b, 16.0, 16.0);
}

void Viewport::keyPressEvent(QKeyEvent *event) {
    const auto key = static_cast<Qt::Key>(event->key());
    const bool isToolKey = key == Qt::Key_V || key == Qt::Key_H ||
                           key == Qt::Key_Z || key == Qt::Key_M;

    if (!isToolKey || event->modifiers() != Qt::NoModifier) {
        QWidget::keyPressEvent(event);
        return;
    }

    event->accept();
    if (!event->isAutoRepeat()) {
        handTool = key == Qt::Key_H;
        emit shortcutPressed(key);
    }
}

void Viewport::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        leftDown = true;
        lastMousePosition = event->position();
        emit leftButtonPressed(event->position());
    }
    else if (event->button() == Qt::MiddleButton) {
        middleDown = true;
        lastMousePosition = event->position();
        emit middleButtonPressed(event->position());
    }
    else {
        QWidget::mousePressEvent(event);
        return;
    }
    event->accept();
}

void Viewport::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        leftDown = false;
        emit leftButtonReleased(event->position());
    }
    else if (event->button() == Qt::MiddleButton) {
        middleDown = false;
        emit middleButtonReleased(event->position());
    }
    else {
        QWidget::mouseReleaseEvent(event);
        return;
    }
    event->accept();
}

void Viewport::mouseMoveEvent(QMouseEvent *event) {
    const QPointF delta = event->position() - lastMousePosition;
    lastMousePosition = event->position();

    if (middleDown || (leftDown && handTool)) {
        camera.update(delta);
        update();
    }
}

void Viewport::wheelEvent(QWheelEvent *event) {
    const double steps = event->angleDelta().y() / 120.0;
    if (steps == 0.0) {
        event->ignore();
        return;
    }

    const QPointF anchor = event->position() - QRectF(rect()).center();
    camera.update({}, steps, anchor);
    update();
    event->accept();
}

void Viewport::focusOutEvent(QFocusEvent *event) {
    leftDown = false;
    middleDown = false;
    QWidget::focusOutEvent(event);
}
