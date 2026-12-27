#ifndef CPURENDERER_H
#define CPURENDERER_H

#include "renderer.h"
#include <QImage>
#include <atomic>

namespace GerbLens {
class CpuRenderer final : public Renderer {
public:
    bool submit(const SceneGeometry &geometry) override {
        submitted = &geometry;
        return true;
    }
    bool render(const SceneGeometry &geometry, const RenderParams &params) override {
        return renderTile(geometry, params, nullptr);
    }
    bool renderTile(const SceneGeometry &geometry, const RenderParams &params, const std::atomic_bool *cancel);
    // Blocks own disjoint bytes. Only the last block writes any scanline padding.
    static bool renderMonoBand(const SceneGeometry &scene, const RenderParams &params,
                               bool mirror, bool invert, QByteArray &band, const std::atomic_bool &cancel,
                               int rowBytes = 0);
    void swapImage(QImage &other) {
        output.swap(other);
    }
    const QImage &image() const {
        return output;
    }
private:
    const SceneGeometry *submitted = nullptr;
    QImage output;
};
} // namespace GerbLens
#endif
