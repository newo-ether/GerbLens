#include "openglrenderer.h"

#include "camera2d.h"

#include <QOpenGLContext>
#include <QtLogging>

#include <cmath>

namespace GerbLens {

bool OpenGLRenderer::initialize() {
    if (!QOpenGLContext::currentContext()) {
        return false;
    }

    return gl.initializeOpenGLFunctions() &&
           dispatcher.initialize();
}

void OpenGLRenderer::release() {
    dispatcher.release();
}

void OpenGLRenderer::submit(const SceneGeometry &geometry) {
    dispatcher.submit(geometry);
}

bool OpenGLRenderer::setRenderTarget(int width,
                                     int height,
                                     double dpr) {
    if (width <= 0 || height <= 0 ||
        !std::isfinite(dpr) || dpr <= 0.0) {
        return false;
    }

    targetWidth = width;
    targetHeight = height;
    devicePixelRatio = dpr;

    return true;
}

void OpenGLRenderer::render(const Camera2D &camera) {
    if (targetWidth <= 0 || targetHeight <= 0) {
        return;
    }

    gl.glViewport(0, 0, targetWidth, targetHeight);

    gl.glClearColor(
        24.0f / 255.0f,
        26.0f / 255.0f,
        30.0f / 255.0f,
        1.0f
    );
    gl.glClear(GL_COLOR_BUFFER_BIT);

    gl.glDisable(GL_DEPTH_TEST);
    gl.glDisable(GL_CULL_FACE);

    gl.glEnable(GL_BLEND);
    gl.glBlendFuncSeparate(
        GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,
        GL_ONE, GL_ONE_MINUS_SRC_ALPHA
    );

    dispatcher.draw({
        camera.center(),
        camera.scale() * devicePixelRatio,
        {targetWidth, targetHeight}
    });

    gl.glDisable(GL_BLEND);
}

} // namespace GerbLens
