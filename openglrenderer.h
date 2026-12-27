#ifndef OPENGLRENDERER_H
#define OPENGLRENDERER_H

#include "opengldispatcher.h"
#include "renderer.h"
#include "scenegeometry.h"
#include "visibility.h"

#include <QOpenGLFunctions_4_5_Core>

namespace GerbLens {

struct RenderStats {
    DrawSelection selection = DrawSelection::None;
    std::size_t instances = 0;
    bool reused = false;
    bool indirect = false; // GPU count stays on device; instances is the input count for this path.
};

class OpenGLRenderer : public Renderer {
public:
    bool initialize();
    void release();
    bool submit(const SceneGeometry &geometry) override;
    bool render(const SceneGeometry &geometry, const RenderParams &params) override;
    RenderStats stats() const {
        return lastFrame;
    }

private:
    bool drawBatch(const SceneGeometry &geometry, const RenderParams &params);
    bool composite(const SceneGeometry &scene, const RenderParams &params);
    bool allocate(QSize size);
    void freeTargets();
    QOpenGLFunctions_4_5_Core gl;
    std::vector<std::unique_ptr<OpenGLRenderer>> children;
    std::unique_ptr<QOpenGLShaderProgram> resolve;
    bool bindFeatures(const Layer &layer);
    GLuint featureBuffers[2]{};
    std::shared_ptr<const GerberDocument> featureSource;
    std::vector<std::uint32_t> shownGroups;
    GLuint vao = 0;
    GLuint fbo[2]{};
    GLuint textures[3]{};
    QSize allocated;
    OpenGLDispatcher dispatcher{gl};
    SceneCandidates candidates;
    RenderStats lastFrame;
    const SceneGeometry *submitted = nullptr;
    AABB cachedArea{};
    double cachedScale = 0.0;
    bool cachedIndirect = false;
};

} // namespace GerbLens

#endif // OPENGLRENDERER_H
