#include "cpucanvas.h"
#include "camera2d.h"
#include "scenegeometry.h"

#include <QPainter>

CpuCanvas::CpuCanvas(const Camera2D &camera, const std::shared_ptr<GerbLens::SceneGeometry> &scene, QWidget *parent):
    QWidget(parent),
    camera(camera),
    scene(scene) {
    setObjectName("cpuCanvas");
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_OpaquePaintEvent);
    // Never occupy a raster worker while waiting for the other blocks.
    coordinator.setMaxThreadCount(1);
}

CpuCanvas::~CpuCanvas() {
    cancelled = true;
    coordinator.waitForDone();
}

bool CpuCanvas::Frame::matches(const Frame &other) const {
    return scene == other.scene && params.targetSize == other.params.targetSize &&
           params.cameraCenter.x() == other.params.cameraCenter.x() &&
           params.cameraCenter.y() == other.params.cameraCenter.y() &&
           params.pixelsPerUnit == other.params.pixelsPerUnit;
}

CpuCanvas::Frame CpuCanvas::current() const {
    const double dpr = devicePixelRatioF();
    return {scene, {camera.center(), camera.scale() * dpr, size() * dpr}};
}

void CpuCanvas::requestFrame() {
    schedule(current());
    update();
}

void CpuCanvas::schedule(const Frame &frame) {
    if (displayed && displayed->scene != frame.scene) {
        displayed.reset();
    }
    if (!isVisible() || frame.params.targetSize.isEmpty()) {
        cancelled = true;
        return;
    }
    if (active) {
        // The GUI state itself is the single pending request. Let every second
        // camera job finish so continuous motion still gets fresh pixels.
        if (active->scene != frame.scene || active->params.targetSize != frame.params.targetSize ||
            (allowMotionCancel && !active->matches(frame))) {
            cancelled = true;
        }
        return;
    }
    if (displayed && displayed->matches(frame)) {
        return;
    }
    active = frame;
    cancelled = false;
    coordinator.start([this, frame] {
        bool ok = false;
        try {
            if (!cancelled && back.submit(*frame.scene)) {
                ok = back.renderTile(*frame.scene, frame.params, &cancelled);
            }
        }
        catch (...) {
            ok = false;
        }
        QMetaObject::invokeMethod(this, [this, ok] { finish(ok); }, Qt::QueuedConnection);
    });
}

void CpuCanvas::finish(bool ok) {
    const auto latest = current();
    allowMotionCancel = !cancelled;
    if (!cancelled && isVisible() && active->scene == latest.scene &&
        active->params.targetSize == latest.params.targetSize && (ok || active->matches(latest))) {
        if (ok) {
            back.swapImage(front);
        }
        failed = !ok;
        displayed = *active;
        update();
    }
    active.reset();
    schedule(latest);
}

void CpuCanvas::hideEvent(QHideEvent *event) {
    cancelled = true;
    QWidget::hideEvent(event);
}

void CpuCanvas::paintEvent(QPaintEvent *) {
    const auto frame = current();
    schedule(frame); // Also covers exposure, resize and screen DPI changes.
    QPainter painter(this);
    painter.fillRect(rect(), QColor(24, 26, 30));
    if (!displayed) {
        return;
    }
    if (failed) {
        painter.setPen(Qt::white);
        painter.drawText(rect(), Qt::AlignCenter, tr("CPU rendering failed"));
        return;
    }
    const double dpr = devicePixelRatioF();
    painter.scale(1.0 / dpr, 1.0 / dpr);
    if (!displayed->matches(frame)) {
        const auto &p = frame.params;
        const auto &old = displayed->params;
        const auto delta = (old.cameraCenter - p.cameraCenter) * p.pixelsPerUnit;
        painter.translate(p.targetSize.width() * .5 + delta.x(), p.targetSize.height() * .5 - delta.y());
        const double ratio = p.pixelsPerUnit / old.pixelsPerUnit;
        painter.scale(ratio, ratio);
        painter.translate(-front.width() * .5, -front.height() * .5);
    }
    painter.drawImage(QPoint(0, 0), front);
}
