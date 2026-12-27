#ifndef RENDERER_H
#define RENDERER_H

namespace GerbLens {

struct SceneGeometry;
struct RenderParams;

class Renderer {
public:
    virtual ~Renderer() = default;
    virtual bool submit(const SceneGeometry &geometry) = 0;
    virtual bool render(const SceneGeometry &geometry, const RenderParams &params) = 0;
};

} // namespace GerbLens

#endif // RENDERER_H
