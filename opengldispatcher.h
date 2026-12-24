#ifndef OPENGLDISPATCHER_H
#define OPENGLDISPATCHER_H

#include "openglbatch.h"
#include "primitives.h"
#include "renderparams.h"

#include <QOpenGLFunctions_4_5_Core>

namespace GerbLens {

struct SceneGeometry;

class OpenGLDispatcher {
public:
    explicit OpenGLDispatcher(QOpenGLFunctions_4_5_Core &gl):
        gl(gl) {}

    bool initialize();
    void release();

    void submit(const SceneGeometry &geometry);

    void draw(const RenderParams &params);

private:
    QOpenGLFunctions_4_5_Core &gl;

    OpenGLBatch<RoundRectPOD> roundRects{gl};
    OpenGLBatch<ArcGPU> arcs{gl};

    GLuint vao = 0;
};

} // namespace GerbLens

#endif // OPENGLDISPATCHER_H
