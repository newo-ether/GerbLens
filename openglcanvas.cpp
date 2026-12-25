#include "openglcanvas.h"

#include <QOpenGLContext>
#include <QtLogging>

OpenGLCanvas::OpenGLCanvas(const Camera2D &camera,
                           const GerbLens::SceneGeometry &geometry,
                           QWidget *parent):
    QOpenGLWidget(parent),
    camera(camera),
    geometry(geometry) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
}

OpenGLCanvas::~OpenGLCanvas() {
    cleanup();
}

void OpenGLCanvas::requestGeometryUpload() {
    geometryDirty = true;
    update();
}

void OpenGLCanvas::initializeGL() {
    renderer.emplace();

    if (!renderer->initialize()) {
        renderer.reset();
        qWarning("Failed to initialize OpenGL renderer.");
        return;
    }

    connect(context(), &QOpenGLContext::aboutToBeDestroyed,
            this, &OpenGLCanvas::cleanup);
    geometryDirty = true;
}

void OpenGLCanvas::cleanup() {
    if (!renderer) {
        return;
    }

    auto *ctx = context();

    if (ctx) {
        disconnect(ctx, &QOpenGLContext::aboutToBeDestroyed,
                   this, &OpenGLCanvas::cleanup);

        makeCurrent();
    }

    if (!ctx || QOpenGLContext::currentContext() != ctx) {
        qWarning("Cannot make the canvas context current for cleanup.");
        renderer.reset();
        return;
    }

    renderer->release();
    renderer.reset();

    doneCurrent();
}

void OpenGLCanvas::paintGL() {
    if (!renderer) {
        return;
    }

    const double dpr = devicePixelRatioF();
    const QSize targetSize = size() * dpr;

    if (!renderer->setRenderTarget(targetSize.width(),
                                   targetSize.height(),
                                   dpr)) {
        return;
    }

    if (geometryDirty) {
        renderer->submit(geometry);
        geometryDirty = false;
    }

    renderer->render(camera);
}
