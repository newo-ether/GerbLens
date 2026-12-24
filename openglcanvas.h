#ifndef OPENGLCANVAS_H
#define OPENGLCANVAS_H

#include "openglrenderer.h"

#include <QOpenGLWidget>

#include <optional>

class Camera2D;

class OpenGLCanvas : public QOpenGLWidget {
public:
    explicit OpenGLCanvas(const Camera2D &camera,
                          const GerbLens::SceneGeometry &geometry,
                          QWidget *parent = nullptr);

    ~OpenGLCanvas() override;

protected:
    void initializeGL() override;
    void paintGL() override;

private:
    void cleanup();

    const Camera2D &camera;
    const GerbLens::SceneGeometry &geometry;
    std::optional<GerbLens::OpenGLRenderer> renderer;
};

#endif // OPENGLCANVAS_H
