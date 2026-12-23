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

    clock.start();
    animationTimer.setTimerType(Qt::PreciseTimer);
    animationTimer.setInterval(8);
    connect(&animationTimer, &QTimer::timeout, this, &Viewport::advanceCamera);

    if (this->camera.isAnimating()) {
        animationTimer.start();
    }
}

void Viewport::advanceCamera() {
    const qint64 now = clock.nsecsElapsed();
    const double dt = (now - lastTick) * 1e-9;
    lastTick = now;

    if (!animationTimer.isActive()) {
        return;
    }

    camera.update(dt);
    update();

    if (!camera.isAnimating()) {
        animationTimer.stop();
    }
}

bool Viewport::isPanning() const {
    return middleDown || (leftDown && handTool);
}

void Viewport::samplePan(QMouseEvent *event) {
    const quint64 now = event->timestamp();
    while (!panSamples.empty() && now - panSamples.front().time > 50) {
        panSamples.pop_front();
    }
    panSamples.push_back({now, event->position()});
}

void Viewport::finishPan() {
    if (panSamples.size() < 2) {
        panSamples.clear();
        return;
    }

    const auto &first = panSamples.front();
    const auto &last = panSamples.back();
    const double dt = (last.time - first.time) * 0.001;

    if (dt >= 0.008) {
        camera.fling((last.position - first.position) / dt);
        if (camera.isAnimating() && !animationTimer.isActive()) {
            animationTimer.start();
        }
    }
    panSamples.clear();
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
        const bool wasPanning = isPanning();
        handTool = key == Qt::Key_H;
        if (wasPanning != isPanning()) {
            panSamples.clear();
        }
        emit shortcutPressed(key);
    }
}

void Viewport::mousePressEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton && event->button() != Qt::MiddleButton) {
        QWidget::mousePressEvent(event);
        return;
    }

    advanceCamera();
    camera.stopPan();
    const bool wasPanning = isPanning();
    const bool left = event->button() == Qt::LeftButton;
    if (left) {
        leftDown = true;
    }
    else {
        middleDown = true;
    }

    if (!wasPanning) {
        lastMousePosition = event->position();
        panSamples.clear();
        if (isPanning()) {
            samplePan(event);
        }
    }

    if (left) {
        emit leftButtonPressed(event->position());
    }
    else {
        emit middleButtonPressed(event->position());
    }
    event->accept();
}

void Viewport::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton && event->button() != Qt::MiddleButton) {
        QWidget::mouseReleaseEvent(event);
        return;
    }

    const bool wasPanning = isPanning();
    const bool left = event->button() == Qt::LeftButton;
    if (left) {
        leftDown = false;
    }
    else {
        middleDown = false;
    }

    if (wasPanning && !isPanning()) {
        advanceCamera();
        camera.pan(event->position() - lastMousePosition);
        lastMousePosition = event->position();
        samplePan(event);
        finishPan();
        update();
    }

    if (left) {
        emit leftButtonReleased(event->position());
    }
    else {
        emit middleButtonReleased(event->position());
    }
    event->accept();
}

void Viewport::mouseMoveEvent(QMouseEvent *event) {
    const QPointF delta = event->position() - lastMousePosition;
    lastMousePosition = event->position();

    if (isPanning()) {
        advanceCamera();
        samplePan(event);
        camera.pan(delta);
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
    advanceCamera();
    panSamples.clear();
    camera.zoom(steps, anchor);

    if (camera.isAnimating() && !animationTimer.isActive()) {
        animationTimer.start();
    }
    event->accept();
}

void Viewport::focusOutEvent(QFocusEvent *event) {
    advanceCamera();
    camera.stopPan();
    panSamples.clear();
    leftDown = false;
    middleDown = false;
    QWidget::focusOutEvent(event);
}
