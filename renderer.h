#ifndef RENDERER_H
#define RENDERER_H

class Camera2D;

namespace GerbLens {

struct SceneGeometry;

class Renderer {
public:
    virtual ~Renderer() = default;

    virtual void submit(const SceneGeometry &geometry) = 0;

    virtual bool setRenderTarget(int width,
                                 int height,
                                 double dpr = 1.0) = 0;

    virtual void render(const Camera2D &camera) = 0;
};

} // namespace GerbLens

#endif // RENDERER_H
