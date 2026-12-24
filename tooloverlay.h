#ifndef TOOLOVERLAY_H
#define TOOLOVERLAY_H

#include "spring.h"
#include <QElapsedTimer>
#include <QLineF>
#include <QTimer>
#include <QWidget>
#include <optional>

class Camera2D;

class ToolOverlay : public QWidget {
public:
    explicit ToolOverlay(const Camera2D &camera, QWidget *parent);

    void begin(QPointF world, bool measure);
    void dragTo(QPointF world);
    void finish();
    void clear();
    std::optional<double> measurement() const;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    enum class Mode { None, Marquee, Ruler };
    void setPressed(bool pressed);
    void advancePress();
    void drawRuler(QPainter &painter, const QLineF &line) const;

    const Camera2D &camera;
    Mode mode = Mode::None;
    QLineF worldLine;
    Spring<double> press{0.0, 31.0};
    QElapsedTimer clock;
    QTimer timer;
};

#endif // TOOLOVERLAY_H
