#ifndef RENDERER_H
#define RENDERER_H

#include "shape.h"

#include <memory>
#include <vector>

class Camera2D;

namespace GerbLens {

using ShapeList = std::vector<std::unique_ptr<Shape>>;

class Renderer {
public:
    virtual ~Renderer() = default;

    virtual void submit(const ShapeList &shapes) = 0;

    virtual bool setRenderTarget(int width,
                                 int height,
                                 double dpr = 1.0) = 0;

    virtual void render(const Camera2D &camera) = 0;
};

} // namespace GerbLens

#endif // RENDERER_H
