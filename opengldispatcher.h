#ifndef OPENGLDISPATCHER_H
#define OPENGLDISPATCHER_H

#include "openglbatch.h"
#include "shape.h"
#include "renderparams.h"

#include <QOpenGLFunctions_4_5_Core>

namespace GerbLens {

struct SceneGeometry;
struct SceneCandidates;

class OpenGLDispatcher {
public:
    explicit OpenGLDispatcher(QOpenGLFunctions_4_5_Core &gl):
        gl(gl) {}

    bool initialize();
    void release();

    bool submit(const SceneGeometry &geometry);
    bool enableCompute();
    bool drawIndirect(const RenderParams &params, const SceneGeometry &scene, AABB area, bool reuse);
    bool draw(const RenderParams &params, const SceneCandidates *subset, bool reuseIndices);

private:
    QOpenGLFunctions_4_5_Core &gl;

    OpenGLBatch<RoundRectPOD> roundRects{gl};
    OpenGLBatch<ArcGPU> arcs{gl};

    OpenGLBatch<TrianglePOD> triangles{gl};
    std::unique_ptr<QOpenGLShaderProgram> compute;
    bool computeFailed = false;
    GLuint vao = 0;
};

} // namespace GerbLens

#endif // OPENGLDISPATCHER_H
