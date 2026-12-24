#include "toolpalette.h"

#include <QGraphicsDropShadowEffect>
#include <QImage>
#include <QPainter>
#include <QToolButton>

#include <cmath>

namespace {
constexpr int buttonSize = 40;
constexpr int iconExtent = 22;
constexpr int padding = 4;

class ToolButton : public QToolButton {
public:
    explicit ToolButton(QWidget *parent):
        QToolButton(parent) {
        setCheckable(true);
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_Hover);

        timer.setTimerType(Qt::PreciseTimer);
        timer.setInterval(8);
        connect(&timer, &QTimer::timeout, this, &ToolButton::advanceIcon);
        connect(this, &QToolButton::pressed, this, &ToolButton::syncIcon);
        connect(this, &QToolButton::released, this, &ToolButton::syncIcon);
    }

protected:
    void paintEvent(QPaintEvent *) override {
        syncIcon();
        const qreal dpr = devicePixelRatioF();
        const int side = qRound(iconExtent * dpr);
        if (source.width() != side * 4 || cachedDpr != dpr) {
            source = icon().pixmap(QSize(side * 4, side * 4), 1.0).toImage();
            cachedDpr = dpr;
            iconImages[0] = scaledIcon(iconExtent);
            iconImages[1] = scaledIcon(iconExtent - 2);
        }

        const QImage image = (extent.position != extent.target || extent.velocity != 0.0)
            ? scaledIcon(extent.position)
            : iconImages[isDown() ? 1 : 0];
        const QSizeF size = image.deviceIndependentSize();
        const QPointF pos((width() - size.width()) / 2.0,
                          (height() - size.height()) / 2.0);
        QPainter painter(this);
        painter.setOpacity(opacity.position);
        painter.drawImage(pos, image);
    }

private:
    void syncIcon() {
        const double size = isDown() ? iconExtent - 2 : iconExtent;
        const double alpha = isChecked() || underMouse() ? 1.0 : 0.8;
        if (source.isNull()) {
            opacity.position = opacity.target = alpha;
        }
        if (size == extent.target && alpha == opacity.target) {
            return;
        }
        if (timer.isActive()) {
            advanceIcon();
        }
        extent.target = size;
        opacity.target = alpha;
        clock.start();
        timer.start();
    }

    void advanceIcon() {
        const double dt = clock.nsecsElapsed() * 1e-9;
        clock.start();
        extent.update(dt);
        opacity.update(dt);

        if (std::abs(extent.position - extent.target) < 0.01 &&
            std::abs(extent.velocity) < 0.5) {
            extent.position = extent.target;
            extent.velocity = 0.0;
        }
        if (std::abs(opacity.position - opacity.target) < 0.001 &&
            std::abs(opacity.velocity) < 0.05) {
            opacity.position = opacity.target;
            opacity.velocity = 0.0;
        }
        if (extent.position == extent.target && extent.velocity == 0.0 &&
            opacity.position == opacity.target && opacity.velocity == 0.0) {
            timer.stop();
        }
        update();
    }

    QImage scaledIcon(double size) const {
        const int side = source.width() / 4;
        const int pressed = qRound((iconExtent - 2) * cachedDpr);
        const double t = (iconExtent - size) / 2.0;
        const double offset = 2.0 * (side - pressed) * t;
        QImage frame = source;
        if (offset > 0.0) {
            frame = QImage(source.size(), QImage::Format_ARGB32_Premultiplied);
            frame.fill(Qt::transparent);
            QPainter painter(&frame);
            painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
            painter.drawImage(QRectF(frame.rect()).adjusted(offset, offset, -offset, -offset), source);
        }
        frame = frame.scaled(side, side, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        frame.setDevicePixelRatio(cachedDpr);
        return frame;
    }

    Spring<double> extent{iconExtent, 32.0};
    Spring<double> opacity{0.8, 32.0};
    QElapsedTimer clock;
    QTimer timer;
    QImage source;
    qreal cachedDpr = 0.0;
    QImage iconImages[2];
};
}

ToolPalette::ToolPalette(QWidget *parent):
    QWidget(parent) {
    setAttribute(Qt::WA_NoMousePropagation);

    const auto addTool = [this](Tool tool, const QString &path, const QString &label) {
        const int id = static_cast<int>(tool);
        auto *button = new ToolButton(this);
        button->setGeometry(padding, padding + id * buttonSize, buttonSize, buttonSize);
        button->setIcon(QIcon(path));
        button->setToolTip(label);
        button->setAccessibleName(label);
        buttons.addButton(button, id);
    };

    addTool(Tool::Cursor, ":/icons/cursor.svg", tr("Cursor (V)"));
    addTool(Tool::Hand, ":/icons/hand.svg", tr("Hand (H)"));
    addTool(Tool::Zoom, ":/icons/zoom.svg", tr("Zoom (Z)"));
    addTool(Tool::Measure, ":/icons/measure.svg", tr("Measure (M)"));
    setFixedSize(buttonSize + 2 * padding, buttons.buttons().size() * buttonSize + 2 * padding);
    setTool(Tool::Cursor);

    auto *shadow = new QGraphicsDropShadowEffect(this);
    shadow->setOffset(0, 4);
    shadow->setBlurRadius(14);
    shadow->setColor(QColor(0, 0, 0, 85));
    setGraphicsEffect(shadow);

    animationTimer.setTimerType(Qt::PreciseTimer);
    animationTimer.setInterval(8);
    connect(&animationTimer, &QTimer::timeout, this, &ToolPalette::advanceSelection);

    connect(&buttons, &QButtonGroup::idToggled, this, [this](int id, bool checked) {
        if (!checked) {
            return;
        }

        if (animationTimer.isActive()) {
            advanceSelection();
        }

        selectionY.target = id * buttonSize;
        clock.start();
        if (!animationTimer.isActive()) {
            animationTimer.start();
        }
        emit toolChanged(static_cast<Tool>(id));
    });
}

ToolPalette::Tool ToolPalette::tool() const {
    return static_cast<Tool>(buttons.checkedId());
}

void ToolPalette::setTool(Tool tool) {
    if (auto *button = buttons.button(static_cast<int>(tool))) {
        button->setChecked(true);
    }
}

void ToolPalette::advanceSelection() {
    const double dt = clock.nsecsElapsed() * 1e-9;
    clock.start();
    selectionY.update(dt);

    if (std::abs(selectionY.position - selectionY.target) < 0.04 &&
        std::abs(selectionY.velocity) < 1.0) {
        selectionY.position = selectionY.target;
        selectionY.velocity = 0.0;
        animationTimer.stop();
    }
    update();
}

void ToolPalette::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    const QRectF body = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const double radius = body.width() / 2.0;
    QLinearGradient background(body.topLeft(), body.bottomRight());
    background.setColorAt(0.0, QColor(59, 59, 62));
    background.setColorAt(0.45, QColor(50, 50, 53));
    background.setColorAt(1.0, QColor(48, 48, 51));
    painter.setPen(QColor(255, 255, 255, 25));
    painter.setBrush(background);
    painter.drawRoundedRect(body, radius, radius);

    const QRectF selection(padding, padding + selectionY.position, buttonSize, buttonSize);
    QLinearGradient blue(selection.topLeft(), selection.bottomLeft());
    blue.setColorAt(0.0, QColor(39, 149, 255));
    blue.setColorAt(1.0, QColor(8, 122, 250));
    painter.setPen(Qt::NoPen);
    painter.setBrush(blue);
    painter.drawEllipse(selection);
}
