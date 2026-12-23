#ifndef VIEWPORT_H
#define VIEWPORT_H

#include "camera2d.h"

#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>

#include <deque>

class Viewport : public QWidget {
    Q_OBJECT

public:
    explicit Viewport(QWidget *parent = nullptr, Camera2D camera = {});

signals:
    void shortcutPressed(Qt::Key key);
    void leftButtonPressed(QPointF position);
    void leftButtonReleased(QPointF position);
    void middleButtonPressed(QPointF position);
    void middleButtonReleased(QPointF position);

protected:
    void paintEvent(QPaintEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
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

    void advanceCamera();
    bool isPanning() const;
    void samplePan(QMouseEvent *event);
    void finishPan();

    Camera2D camera;
    QTimer animationTimer;
    QElapsedTimer clock;
    qint64 lastTick = 0;

    std::deque<PanSample> panSamples;
    QPointF lastMousePosition;
    bool leftDown = false;
    bool middleDown = false;
    bool handTool = false;
};

#endif // VIEWPORT_H
