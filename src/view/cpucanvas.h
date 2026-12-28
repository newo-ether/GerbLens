#pragma once

#include "cpurenderer.h"
#include "renderparams.h"

#include <QThreadPool>
#include <QWidget>
#include <memory>
#include <optional>

class Camera2D;

class CpuCanvas final : public QWidget {
public:
    CpuCanvas(const Camera2D &camera, const std::shared_ptr<GerbLens::SceneGeometry> &scene, QWidget *parent);
    ~CpuCanvas() override;
    void requestFrame();

protected:
    void paintEvent(QPaintEvent *) override;
    void hideEvent(QHideEvent *event) override;

private:
    struct Frame {
        std::shared_ptr<const GerbLens::SceneGeometry> scene;
        GerbLens::RenderParams params;
        bool matches(const Frame &other) const;
    };
    Frame current() const;
    void schedule(const Frame &frame);
    void finish(bool ok);

    const Camera2D &camera;
    const std::shared_ptr<GerbLens::SceneGeometry> &scene;
    QThreadPool coordinator;
    std::atomic_bool cancelled = false;
    GerbLens::CpuRenderer back;
    QImage front;
    std::optional<Frame> displayed;
    std::optional<Frame> active;
    bool allowMotionCancel = true;
    bool failed = false;
};
