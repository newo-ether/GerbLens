#ifndef OPENGLDISPATCHER_H
#define OPENGLDISPATCHER_H

#include "openglbatch.h"
#include "primitives.h"
#include "renderer.h"

#include <QOpenGLFunctions_4_5_Core>

namespace GerbLens {

class OpenGLDispatcher {
public:
    explicit OpenGLDispatcher(QOpenGLFunctions_4_5_Core &gl):
        gl(gl) {}

    bool initialize();
    void release();

    void submit(const ShapeList &shapes);

    void draw(const RenderParams &params);

private:
    QOpenGLFunctions_4_5_Core &gl;

    OpenGLBatch<RoundRectPOD> roundRects{gl};

    GLuint vao = 0;
};

} // namespace GerbLens

#endif // OPENGLDISPATCHER_H
