#ifndef VIEWPORT_H
#define VIEWPORT_H

#include "camera2d.h"

#include <QWidget>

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
    Camera2D camera;
    QPointF lastMousePosition;
    bool leftDown = false;
    bool middleDown = false;
    bool handTool = false;
};

#endif // VIEWPORT_H
