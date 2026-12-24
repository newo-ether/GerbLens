#ifndef OPENGLRENDERER_H
#define OPENGLRENDERER_H

#include "opengldispatcher.h"
#include "renderer.h"

#include <QOpenGLFunctions_4_5_Core>

namespace GerbLens {

class OpenGLRenderer : public Renderer {
public:
    bool initialize();
    void release();

    void submit(const SceneGeometry &geometry) override;

    bool setRenderTarget(int width,
                         int height,
                         double dpr = 1.0) override;

    void render(const Camera2D &camera) override;

private:
    QOpenGLFunctions_4_5_Core gl;
    OpenGLDispatcher dispatcher{gl};

    int targetWidth = 0;
    int targetHeight = 0;
    double devicePixelRatio = 1.0;
};

} // namespace GerbLens

#endif // OPENGLRENDERER_H
