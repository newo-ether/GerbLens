#include "viewport.h"
#include "inspection.h"
#include <QApplication>
#include "examplescene.h"
#include "openglcanvas.h"
#include "cpucanvas.h"
#include <QOpenGLContext>
#include <QPointer>
#include "renderparams.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace {
using Tool = ToolPalette::Tool;

QCursor makeZoomCursor(double dpr) {
    QPixmap image(QSize(28, 28) * dpr);
    image.setDevicePixelRatio(dpr);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    for (bool inner : {false, true}) {
        const QColor color = inner ? QColor(250, 252, 255) : QColor(14, 16, 22);
        painter.setPen(QPen(color, inner ? 1.8 : 4.0, Qt::SolidLine, Qt::RoundCap));
        painter.drawEllipse(QPointF(10.5, 10.5), 7.5, 7.5);
        painter.drawLine(QPointF(16, 16), QPointF(24, 24));
    }
    painter.end();
    return QCursor(image, 10, 10);
}
}

Viewport::Viewport(QWidget *parent, Camera2D camera):
    QWidget(parent),
    camera(camera),
    geometry(std::make_shared<GerbLens::SceneGeometry>(GerbLens::createExampleScene())),
    overlay(this->camera, this),
    toolPalette(this),
    zoomCursor(makeZoomCursor(devicePixelRatioF())) {
    setCpu(QCoreApplication::arguments().contains("--cpu") || qEnvironmentVariableIntValue("GERBLENS_CPU") != 0);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setMinimumSize(toolPalette.width() + 32, toolPalette.height() + 32);
    toolPalette.setCursor(Qt::ArrowCursor);
    toolPalette.installEventFilter(this);
    connect(&toolPalette, &ToolPalette::toolChanged, this, [this] {
        if (middleDown) {
            leftDown = false;
            updateCursor();
        }
        else {
            cancelGesture();
        }
        emit statusChanged();
    });
    updateCursor();

    clock.start();
    animationTimer.setTimerType(Qt::PreciseTimer);
    animationTimer.setInterval(8);
    connect(&animationTimer, &QTimer::timeout, this, &Viewport::advanceCamera);
    animateCamera();
}

Viewport::~Viewport() = default;

bool Viewport::usesCpu() const {
    return !gpu;
}

void Viewport::setCpu(bool enabled) {
    if (canvas && usesCpu() == enabled) {
        return;
    }
    if (!enabled) {
        QOpenGLContext probe;
        probe.setFormat(QSurfaceFormat::defaultFormat());
        enabled = !probe.create() || probe.isOpenGLES() || probe.format().version() < qMakePair(4, 5);
    }
    gpu = nullptr;
    if (enabled) {
        canvas = std::make_unique<CpuCanvas>(camera, geometry, this);
    }
    else {
        auto widget = std::make_unique<OpenGLCanvas>(camera, *geometry, this);
        gpu = widget.get();
        gpu->onFailure = [this, guard = QPointer<OpenGLCanvas>(gpu)] {
            QTimer::singleShot(0, this, [this, guard] {
                if (guard && gpu == guard.data()) {
                    setCpu(true);
                }
            });
        };
        canvas = std::move(widget);
    }
    canvas->lower();
    canvas->setGeometry(rect());
    canvas->show();
    emit cpuChanged(enabled);
    refreshView();
}

void Viewport::replaceGeometry(GerbLens::SceneGeometry scene, bool upload) {
    if (gpu) {
        // OpenGL keeps the address of the submitted root even on style edits.
        *geometry = std::move(scene);
        if (upload) {
            gpu->requestGeometryUpload();
        }
    }
    else {
        // Published CPU snapshots are immutable until the canvas joins its worker.
        geometry = std::make_shared<GerbLens::SceneGeometry>(std::move(scene));
    }
}

Tool Viewport::tool() const {
    return toolPalette.tool();
}

void Viewport::setTool(Tool tool) {
    toolPalette.setTool(tool);
    setFocus();
}

void Viewport::setScene(GerbLens::SceneGeometry scene) {
    selected.reset();
    replaceGeometry(std::move(scene), true);
    overlay.clear();
    fitBoard();
    setFocus();
}

void Viewport::setLayers(std::vector<GerbLens::Layer> layers, bool fit) {
    auto scene = GerbLens::SceneGeometry::fromShapes({});
    scene.layers = std::move(layers);
    if (fit) {
        setScene(std::move(scene));
        return;
    }
    bool same = geometry->layers.size() == scene.layers.size();
    for (std::size_t i = 0; same && i < scene.layers.size(); ++i) {
        same = geometry->layers[i].geometry == scene.layers[i].geometry;
    }
    replaceGeometry(std::move(scene), !same);
    refreshView();
}

QPointF Viewport::measureAt(QPointF point) const {
    const auto p = worldAt(point);
    return QApplication::keyboardModifiers().testFlag(Qt::AltModifier)
        ? p : GerbLens::snapAt(*geometry, p, 9.0 / camera.scale());
}

GerbLens::AABB Viewport::viewBounds() const {
    const auto dpr = canvas->devicePixelRatioF();
    return GerbLens::RenderParams{camera.center(), camera.scale() * dpr,
                                  canvas->size() * dpr}.worldBounds();
}

void Viewport::fitBoard() {
    cancelGesture();
    animationTimer.stop();
    const auto box = geometry->bounds();
    if (!box) {
        camera = Camera2D();
        refreshView();
        return;
    }

    const auto center = (box->min + box->max) * 0.5;
    const auto size = box->max - box->min;
    const double left = toolPalette.isHidden() ? 0.0 : toolPalette.x() + toolPalette.width();
    const double availableWidth = std::max(1.0, width() - left - 80.0);
    const double availableHeight = std::max(1.0, height() - 72.0);
    const double scale = std::min(availableWidth / std::max(size.x, 1e-9),
                                  availableHeight / std::max(size.y, 1e-9));
    camera = Camera2D({center.x, center.y}, scale);
    camera.pan({left * 0.5, 0.0});
    refreshView();
}

void Viewport::zoomBy(double steps) {
    if (leftDown && !isPanning()) {
        return;
    }
    advanceCamera();
    panSamples.clear();
    camera.zoom(steps, {});
    animateCamera();
}

void Viewport::toggleToolbar() {
    toolPalette.setVisible(!toolPalette.isVisible());
    emit statusChanged();
}

void Viewport::clearOverlay() {
    selected.reset();
    emit featureLocated(-1, 0);
    emit inspected({});
    cancelGesture();
    overlay.clear();
    emit statusChanged();
}

QPointF Viewport::worldAt(QPointF point) const {
    return camera.worldToView(QRectF(rect()).center()).inverted().map(point);
}

std::optional<QPointF> Viewport::cursorWorldPosition() const {
    if (!inside || (toolPalette.isVisible() && toolPalette.geometry().contains(lastMousePosition.toPoint()))) {
        return std::nullopt;
    }
    return worldAt(lastMousePosition);
}

std::optional<double> Viewport::measurement() const {
    return overlay.measurement();
}

void Viewport::updateCursor() {
    if (isPanning()) {
        setCursor(Qt::ClosedHandCursor);
        return;
    }
    switch (tool()) {
    case Tool::Cursor: setCursor(Qt::ArrowCursor); break;
    case Tool::Hand: setCursor(Qt::OpenHandCursor); break;
    case Tool::Zoom: setCursor(zoomCursor); break;
    case Tool::Measure: setCursor(Qt::CrossCursor); break;
    }
}

void Viewport::refreshView() {
    if (gpu) {
        gpu->update();
    }
    else {
        static_cast<CpuCanvas *>(canvas.get())->requestFrame();
    }
    overlay.update();
    emit statusChanged();
}

void Viewport::advanceCamera() {
    const qint64 now = clock.nsecsElapsed();
    const double dt = (now - lastTick) * 1e-9;
    lastTick = now;
    if (!animationTimer.isActive()) {
        return;
    }
    camera.update(dt);
    refreshView();
    if (!camera.isAnimating()) {
        animationTimer.stop();
    }
}

void Viewport::animateCamera() {
    if (camera.isAnimating() && !animationTimer.isActive()) {
        lastTick = clock.nsecsElapsed();
        animationTimer.start();
    }
}

bool Viewport::isPanning() const {
    return middleDown || (leftDown && tool() == Tool::Hand);
}

void Viewport::samplePan(QMouseEvent *event) {
    const quint64 now = event->timestamp();
    while (!panSamples.empty() && now - panSamples.front().time > 50) {
        panSamples.pop_front();
    }
    panSamples.push_back({now, event->position()});
}

void Viewport::finishPan() {
    if (panSamples.size() >= 2) {
        const auto &first = panSamples.front();
        const auto &last = panSamples.back();
        const double dt = (last.time - first.time) * 0.001;
        if (dt >= 0.008) {
            camera.fling((last.position - first.position) / dt);
            animateCamera();
        }
    }
    panSamples.clear();
}

void Viewport::beginDrag(QPointF position) {
    // Freeze any unfinished zoom before choosing the new world-space anchor.
    if (camera.isAnimating()) {
        camera = Camera2D(camera.center(), camera.scale());
    }
    animationTimer.stop();
    if (tool() == Tool::Zoom) {
        zoomAnchor = position;
        startLogScale = std::log(camera.scale());
        zoomAxis = ZoomAxis::Undecided;
    }
    else {
        dragOrigin = position;
        selected.reset();
        const bool measure = tool() == Tool::Measure;
        overlay.begin(measure ? measureAt(position) : worldAt(position), measure);
    }
}

void Viewport::dragTo(QPointF position) {
    if (tool() != Tool::Zoom) {
        overlay.dragTo(tool() == Tool::Measure ? measureAt(position) : worldAt(position));
        return;
    }
    const QPointF delta = position - zoomAnchor;
    if (zoomAxis == ZoomAxis::Undecided) {
        const double dx = std::abs(delta.x());
        const double dy = std::abs(delta.y());
        if (std::max(dx, dy) < 2.0) {
            return;
        }
        zoomAxis = dx >= dy ? ZoomAxis::Horizontal : ZoomAxis::Vertical;
    }
    const double distance = zoomAxis == ZoomAxis::Horizontal ? delta.x() : -delta.y();
    const double target = startLogScale + distance * std::numbers::ln2 / 160.0;
    advanceCamera();
    camera.zoomToLogScale(target, zoomAnchor - QRectF(rect()).center());
    animateCamera();
}

void Viewport::cancelGesture() {
    leftDown = false;
    middleDown = false;
    panSamples.clear();
    if (!selected) {
        overlay.finish();
    }
    updateCursor();
}

bool Viewport::eventFilter(QObject *object, QEvent *event) {
    if (object == &toolPalette && (event->type() == QEvent::Enter || event->type() == QEvent::Leave)) {
        if (!leftDown && !middleDown) {
            lastMousePosition = mapFromGlobal(QCursor::pos());
            inside = event->type() == QEvent::Leave && QRectF(rect()).contains(lastMousePosition);
            emit statusChanged();
        }
    }
    return QWidget::eventFilter(object, event);
}

void Viewport::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    canvas->setGeometry(rect());
    overlay.setGeometry(rect());
    toolPalette.move(16, (height() - toolPalette.height()) / 2);
    emit statusChanged();
}

void Viewport::keyPressEvent(QKeyEvent *event) {
    const auto key = static_cast<Qt::Key>(event->key());
    if (event->modifiers() != Qt::NoModifier) {
        QWidget::keyPressEvent(event);
        return;
    }
    Tool next;
    switch (key) {
    case Qt::Key_V: next = Tool::Cursor; break;
    case Qt::Key_H: next = Tool::Hand; break;
    case Qt::Key_Z: next = Tool::Zoom; break;
    case Qt::Key_M: next = Tool::Measure; break;
    default:
        QWidget::keyPressEvent(event);
        return;
    }
    event->accept();
    if (!event->isAutoRepeat()) {
        setTool(next);
        emit shortcutPressed(key);
    }
}

void Viewport::enterEvent(QEnterEvent *event) {
    if (!leftDown && !middleDown) {
        lastMousePosition = event->position();
    }
    inside = true;
    emit statusChanged();
    QWidget::enterEvent(event);
}

void Viewport::leaveEvent(QEvent *event) {
    inside = false;
    emit statusChanged();
    QWidget::leaveEvent(event);
}

void Viewport::mousePressEvent(QMouseEvent *event) {
    const bool left = event->button() == Qt::LeftButton;
    if (!left && event->button() != Qt::MiddleButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    setFocus();
    advanceCamera();
    camera.stopPan();
    const bool wasPanning = isPanning();
    lastMousePosition = event->position();
    inside = QRectF(rect()).contains(lastMousePosition);
    if (left) {
        leftDown = !middleDown || tool() == Tool::Hand;
        emit leftButtonPressed(lastMousePosition);
    }
    else {
        if (leftDown && !wasPanning) {
            cancelGesture();
        }
        middleDown = true;
        emit middleButtonPressed(lastMousePosition);
    }
    if (!wasPanning) {
        panSamples.clear();
        if (isPanning()) {
            samplePan(event);
        }
        else {
            beginDrag(lastMousePosition);
        }
    }
    updateCursor();
    emit statusChanged();
    event->accept();
}

void Viewport::mouseReleaseEvent(QMouseEvent *event) {
    const bool left = event->button() == Qt::LeftButton;
    if (!left && event->button() != Qt::MiddleButton) {
        QWidget::mouseReleaseEvent(event);
        return;
    }
    const bool wasPanning = isPanning();
    const bool finishDrag = left && leftDown && !wasPanning;
    const QPointF delta = event->position() - lastMousePosition;
    lastMousePosition = event->position();
    inside = QRectF(rect()).contains(lastMousePosition);
    if (left) {
        leftDown = false;
    }
    else {
        middleDown = false;
    }
    if (wasPanning && !isPanning()) {
        advanceCamera();
        camera.pan(delta);
        samplePan(event);
        finishPan();
        refreshView();
    }
    else if (finishDrag) {
        dragTo(lastMousePosition);
        if (tool() == Tool::Cursor) {
            const auto r = QRectF(worldAt(dragOrigin), worldAt(lastMousePosition)).normalized();
            if (r.width() * camera.scale() >= 3 && r.height() * camera.scale() >= 3) {
                selected = GerbLens::AABB{{r.left(), r.top()}, {r.right(), r.bottom()}};
                emit featureLocated(-1, 0);
                emit inspected({});
            }
            else {
                GerbLens::FeatureLocation hit;
                const auto text = GerbLens::inspectAt(*geometry, worldAt(lastMousePosition), &hit);
                emit featureLocated(hit.row, hit.code);
                emit inspected(text);
            }
        }
        if (!selected) {
            overlay.finish();
        }
    }
    updateCursor();
    emit statusChanged();
    if (left) {
        emit leftButtonReleased(lastMousePosition);
    }
    else {
        emit middleButtonReleased(lastMousePosition);
    }
    event->accept();
}

void Viewport::mouseMoveEvent(QMouseEvent *event) {
    const QPointF delta = event->position() - lastMousePosition;
    lastMousePosition = event->position();
    inside = QRectF(rect()).contains(lastMousePosition);
    if (isPanning()) {
        advanceCamera();
        samplePan(event);
        camera.pan(delta);
        refreshView();
        return;
    }
    if (leftDown) {
        dragTo(lastMousePosition);
    }
    emit statusChanged();
}

void Viewport::wheelEvent(QWheelEvent *event) {
    const double steps = event->angleDelta().y() / 120.0;
    if (steps == 0.0) {
        event->ignore();
        return;
    }
    event->accept();
    if (leftDown && !isPanning()) {
        return;
    }
    lastMousePosition = event->position();
    inside = QRectF(rect()).contains(lastMousePosition);
    advanceCamera();
    panSamples.clear();
    camera.zoom(steps, lastMousePosition - QRectF(rect()).center());
    animateCamera();
    emit statusChanged();
}

void Viewport::focusOutEvent(QFocusEvent *event) {
    advanceCamera();
    camera.stopPan();
    cancelGesture();
    emit statusChanged();
    QWidget::focusOutEvent(event);
}
