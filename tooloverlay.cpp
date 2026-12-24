#include "tooloverlay.h"
#include "camera2d.h"

#include <QPainter>
#include <algorithm>
#include <cmath>

ToolOverlay::ToolOverlay(const Camera2D &camera, QWidget *parent):
    QWidget(parent),
    camera(camera) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    timer.setTimerType(Qt::PreciseTimer);
    timer.setInterval(8);
    connect(&timer, &QTimer::timeout, this, &ToolOverlay::advancePress);
}

void ToolOverlay::begin(QPointF world, bool measure) {
    mode = measure ? Mode::Ruler : Mode::Marquee;
    worldLine = QLineF(world, world);
    setPressed(measure);
    update();
}

void ToolOverlay::dragTo(QPointF world) {
    worldLine.setP2(world);
    update();
}

void ToolOverlay::finish() {
    if (mode == Mode::Marquee) {
        clear();
    }
    else {
        setPressed(false);
    }
}

void ToolOverlay::clear() {
    mode = Mode::None;
    timer.stop();
    press = Spring<double>(0.0, 31.0);
    update();
}

std::optional<double> ToolOverlay::measurement() const {
    if (mode == Mode::Ruler) {
        return worldLine.length();
    }
    return std::nullopt;
}

void ToolOverlay::setPressed(bool pressed) {
    const double target = pressed ? 1.0 : 0.0;
    if (press.target == target) {
        return;
    }
    press.target = target;
    clock.start();
    timer.start();
}

void ToolOverlay::advancePress() {
    press.update(clock.nsecsElapsed() * 1e-9);
    clock.start();
    if (std::abs(press.position - press.target) < 0.001 && std::abs(press.velocity) < 0.04) {
        press.position = press.target;
        press.velocity = 0.0;
        timer.stop();
    }
    update();
}

void ToolOverlay::paintEvent(QPaintEvent *) {
    if (mode == Mode::None) {
        return;
    }
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const auto transform = camera.worldToView(QRectF(rect()).center());
    const QLineF line = transform.map(worldLine);
    if (mode == Mode::Ruler) {
        drawRuler(painter, line);
        return;
    }

    QPen pen(QColor(100, 183, 255), 1.6, Qt::CustomDashLine, Qt::RoundCap, Qt::RoundJoin);
    pen.setDashPattern({3.2, 3.1});
    painter.setPen(pen);
    painter.setBrush(QColor(53, 151, 255, 32));
    painter.drawRoundedRect(QRectF(line.p1(), line.p2()).normalized(), 3, 3);
}

void ToolOverlay::drawRuler(QPainter &painter, const QLineF &line) const {
    const double t = std::clamp(press.position, 0.0, 1.0);
    const double radius = 3.7 + 2.25 * t;
    const double stroke = 1.65 + 1.35 * t;
    painter.setPen(QPen(QColor(13, 22, 36, 185), stroke + 2, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(line);
    painter.setPen(QPen(QColor(73, 173, 255), stroke, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(line);
    painter.setPen(QPen(QColor(250, 252, 255), 1.5));
    painter.setBrush(QColor(34, 137, 255));
    for (const auto &point : {line.p1(), line.p2()}) {
        painter.drawEllipse(point, radius, radius);
    }

    QFont labelFont = font();
    labelFont.setPixelSize(13);
    labelFont.setWeight(QFont::DemiBold);
    painter.setFont(labelFont);
    const QString label = QString::number(worldLine.length(), 'f', 3) + " mm";
    const double w = QFontMetricsF(labelFont).horizontalAdvance(label) + 24;
    const double x = std::clamp(line.center().x() - w / 2, 4.0, std::max(4.0, width() - w - 4));
    const double y = std::clamp(line.center().y() - 42, 4.0, std::max(4.0, height() - 34.0));
    const QRectF badge(x, y, w, 28);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(12, 107, 217, 249));
    painter.drawRoundedRect(badge, 9, 9);
    painter.setPen(Qt::white);
    painter.drawText(badge, Qt::AlignCenter, label);
}
