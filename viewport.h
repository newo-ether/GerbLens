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
    void fitBoard();
    void zoomBy(double steps);
    void toggleToolbar();
    void clearOverlay();
    std::optional<QPointF> cursorWorldPosition() const;
    std::optional<double> measurement() const;

signals:
    void statusChanged();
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
    GerbLens::SceneGeometry geometry;
    std::unique_ptr<OpenGLCanvas> canvas;
    ToolOverlay overlay;
    ToolPalette toolPalette;
    QCursor zoomCursor;
    QTimer animationTimer;
    QElapsedTimer clock;
    qint64 lastTick = 0;
    std::deque<PanSample> panSamples;
    QPointF lastMousePosition;
    QPointF zoomAnchor;
    double startLogScale = 0.0;
    ZoomAxis zoomAxis = ZoomAxis::Undecided;
    bool inside = false;
    bool leftDown = false;
    bool middleDown = false;
};

#endif // VIEWPORT_H
