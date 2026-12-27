#ifndef VIEWPORT_H
#define VIEWPORT_H

#include "camera2d.h"
#include "scenegeometry.h"
#include "tooloverlay.h"
#include "toolpalette.h"

#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>
#include <deque>
#include <memory>
#include <optional>

class OpenGLCanvas;

class Viewport : public QWidget {
    Q_OBJECT
public:
    explicit Viewport(QWidget *parent = nullptr, Camera2D camera = {});
    ~Viewport() override;

    ToolPalette::Tool tool() const;
    void setTool(ToolPalette::Tool tool);
    void setScene(GerbLens::SceneGeometry scene);
    const GerbLens::SceneGeometry &scene() const {
        return *geometry;
    }
    GerbLens::AABB viewBounds() const;
    std::optional<GerbLens::AABB> selection() const {
        return selected;
    }
    void setLayers(std::vector<GerbLens::Layer> layers, bool fit);
    void fitBoard();
    bool usesCpu() const;
    void setCpu(bool enabled);
    void zoomBy(double steps);
    void toggleToolbar();
    void clearOverlay();
    std::optional<QPointF> cursorWorldPosition() const;
    std::optional<double> measurement() const;

signals:
    void statusChanged();
    void cpuChanged(bool enabled);
    void inspected(QString text);
    void featureLocated(int row, unsigned code);
    void shortcutPressed(Qt::Key key);
    void leftButtonPressed(QPointF position);
    void leftButtonReleased(QPointF position);
    void middleButtonPressed(QPointF position);
    void middleButtonReleased(QPointF position);

protected:
    bool eventFilter(QObject *object, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;

private:
    struct PanSample {
        quint64 time;
        QPointF position;
    };
    enum class ZoomAxis { Undecided, Horizontal, Vertical };

    QPointF worldAt(QPointF point) const;
    void updateCursor();
    void refreshView();
    void advanceCamera();
    void animateCamera();
    bool isPanning() const;
    void samplePan(QMouseEvent *event);
    void finishPan();
    void beginDrag(QPointF position);
    void dragTo(QPointF position);
    void cancelGesture();

    Camera2D camera;
    std::shared_ptr<GerbLens::SceneGeometry> geometry;
    std::unique_ptr<QWidget> canvas;
    OpenGLCanvas *gpu = nullptr;
    void replaceGeometry(GerbLens::SceneGeometry scene, bool upload);
    ToolOverlay overlay;
    ToolPalette toolPalette;
    QCursor zoomCursor;
    QTimer animationTimer;
    QElapsedTimer clock;
    qint64 lastTick = 0;
    std::deque<PanSample> panSamples;
    QPointF lastMousePosition;
    std::optional<GerbLens::AABB> selected;
    QPointF dragOrigin;
    QPointF measureAt(QPointF point) const;
    QPointF zoomAnchor;
    double startLogScale = 0.0;
    ZoomAxis zoomAxis = ZoomAxis::Undecided;
    bool inside = false;
    bool leftDown = false;
    bool middleDown = false;
};

#endif // VIEWPORT_H
