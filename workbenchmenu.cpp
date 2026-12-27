#include "workbenchmenu.h"
#include "spring.h"
#include "roundedsurface.h"

#include <QElapsedTimer>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QScreen>
#include <QTimer>
#include <QEasingCurve>
#include <algorithm>
#include <cmath>

namespace {

const QColor ink(244, 245, 248);
const QColor muted(181, 185, 194);

QString label(const QAction *action) {
    return action->text().section('\t', 0, 0).remove('&');
}

QString shortcutLabel(const QAction *action) {
    if (!action->shortcut().isEmpty()) {
        return action->shortcut().toString(QKeySequence::NativeText);
    }
    return action->text().section('\t', 1, 1);
}

class MenuHover {
public:
    explicit MenuHover(QWidget *widget):
        widget(widget) {
        timer.setTimerType(Qt::PreciseTimer);
        timer.setInterval(8);
        QObject::connect(&timer, &QTimer::timeout, &timer, [this] { advance(); });
    }

    void reset() {
        timer.stop();
        current = nullptr;
        states.clear();
    }

    void select(QAction *action) {
        if (current == action) {
            return;
        }
        current = action;
        if (action && !states.contains(action)) {
            states.insert(action, Spring<double>(0.0, 34.0));
        }
        for (auto it = states.begin(); it != states.end(); ++it) {
            it.value().target = it.key() == current ? 1.0 : 0.0;
        }
        if (!timer.isActive()) {
            clock.start();
            timer.start();
        }
    }

    double opacity(QAction *action) const {
        return std::clamp(states.value(action).position, 0.0, 1.0);
    }

private:
    void advance() {
        const double dt = clock.nsecsElapsed() * 1e-9;
        clock.start();
        bool moving = false;
        for (auto &spring : states) {
            spring.update(dt);
            if (std::abs(spring.position - spring.target) < 0.001 && std::abs(spring.velocity) < 0.04) {
                spring.position = spring.target;
                spring.velocity = 0.0;
            }
            else {
                moving = true;
            }
        }
        widget->update();
        if (!moving) {
            timer.stop();
        }
    }

    QWidget *widget;
    QAction *current = nullptr;
    QHash<QAction *, Spring<double>> states;
    QElapsedTimer clock;
    QTimer timer;
};

class WorkbenchMenu : public QMenu {
public:
    WorkbenchMenu(const QString &title, QMenuBar *bar):
        QMenu(title, bar),
        hover(this) {
        setWindowFlag(Qt::FramelessWindowHint);
        setWindowFlag(Qt::NoDropShadowWindowHint);
        setAttribute(Qt::WA_TranslucentBackground);
        setMouseTracking(true);
        setFont(bar->font());
        setStyleSheet("QMenu { background: transparent; border: 0; padding: 7px; }"
                      "QMenu::item { padding: 7px 18px 7px 14px; min-width: 166px; }"
                      "QMenu::separator { height: 9px; }");
        connect(this, &QMenu::aboutToShow, this, [this] { hover.reset(); });
    }

    QImage contentImage() const {
        QImage image(size() * devicePixelRatioF(), QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(devicePixelRatioF());
        image.fill(Qt::transparent);
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        drawItems(painter);
        return image;
    }

    void drawSurface(QPainter &painter, const QSizeF &extent, const QImage &content = {}) const {
        painter.setRenderHint(QPainter::Antialiasing);
        const auto outline = drawRoundedSurface(painter, QRectF(QPointF(), extent), 14,
                                                QColor(49, 50, 55, 253), QColor(255, 255, 255, 36));
        painter.setClipPath(outline);
        if (content.isNull()) {
            drawItems(painter);
        }
        else {
            painter.drawImage(QPointF(), content);
        }
    }

protected:
    void paintEvent(QPaintEvent *) override {
        hover.select(activeAction());
        QPainter painter(this);
        drawSurface(painter, size());
    }

private:
    void drawItems(QPainter &painter) const {
        for (auto *action : actions()) {
            drawItem(painter, action);
        }
    }

    void drawItem(QPainter &painter, QAction *action) const {
        const QRectF item = actionGeometry(action);
        if (action->isSeparator()) {
            painter.setPen(QColor(255, 255, 255, 28));
            const double y = item.center().y();
            painter.drawLine(QPointF(item.left() + 10, y), QPointF(item.right() - 10, y));
            return;
        }
        const double alpha = hover.opacity(action);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(25, 131, 255, qRound(246 * alpha)));
        painter.drawRoundedRect(item, 9, 9);
        const QRectF text = item.adjusted(13, 0, -13, 0);
        painter.setFont(font());
        painter.setPen(ink);
        painter.drawText(text, Qt::AlignLeft | Qt::AlignVCenter, label(action));
        if (action->isChecked()) {
            painter.setBrush(alpha > .45 ? ink : QColor(95, 179, 255));
            painter.drawEllipse(QPointF(text.left() - 7, text.center().y()), 2.5, 2.5);
        }
        QFont hint = font();
        hint.setPixelSize(12);
        painter.setFont(hint);
        painter.setPen(alpha > 0.45 ? ink : muted);
        painter.drawText(text, Qt::AlignRight | Qt::AlignVCenter, shortcutLabel(action));
    }

    MenuHover hover;
};

// QMenu keeps the mouse grab and keyboard focus. Only this shared surface moves.
class MenuMotion : public QWidget {
public:
    explicit MenuMotion(QMenuBar *bar):
        QWidget(bar, Qt::ToolTip | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint |
                     Qt::WindowTransparentForInput | Qt::WindowDoesNotAcceptFocus),
        bar(bar) {
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_TranslucentBackground);
        opening.addCubicBezierSegment({0.05, 0.7}, {0.1, 1.0}, {1.0, 1.0});
        timer.setTimerType(Qt::PreciseTimer);
        timer.setInterval(8);
        connect(&timer, &QTimer::timeout, this, [this] { advance(); });
        bar->window()->installEventFilter(this);
        for (auto *action : bar->actions()) {
            if (auto *menu = dynamic_cast<WorkbenchMenu *>(action->menu())) {
                menu->installEventFilter(this);
            }
        }
    }

protected:
    bool eventFilter(QObject *object, QEvent *event) override {
        if (object == bar->window()) {
            if (event->type() == QEvent::Hide || event->type() == QEvent::Move ||
                event->type() == QEvent::WindowStateChange) {
                finish();
            }
            return false;
        }
        auto *menu = static_cast<WorkbenchMenu *>(object);
        if (event->type() == QEvent::Show) {
            open(menu);
        }
        else if (event->type() == QEvent::Hide && menu == current) {
            dismiss();
        }
        return false;
    }

    void paintEvent(QPaintEvent *) override {
        if (!current) {
            return;
        }
        QPainter painter(this);
        const QPointF offset(frame.anchor * (1.0 - frame.scale), 0);
        painter.translate(snapped(frame.bounds.topLeft() + offset) - snapped(pos()));
        painter.scale(frame.scale, frame.scale);
        current->drawSurface(painter, frame.bounds.size(), blended);
    }

private:
    enum class Phase { Closed, Opening, Switching, Open, Closing };
    struct Frame {
        QRectF bounds;
        double opacity = 1.0;
        double scale = 1.0;
        double anchor = 0.0;
    };

    void beginCrossfade(WorkbenchMenu *menu) {
        // A second switch starts from the visible mix, even during a reversal.
        outgoing = blended.isNull() ? current->contentImage() : blended;
        incoming = menu->contentImage();
        const double dpr = incoming.devicePixelRatio();
        const auto extent = frame.bounds.size().expandedTo(menu->size());
        blended = QImage((extent * dpr).toSize(), QImage::Format_ARGB32_Premultiplied);
        blended.setDevicePixelRatio(dpr);
        blendContents(0.0);
    }

    void blendContents(double amount) {
        blended.fill(Qt::transparent);
        QPainter painter(&blended);
        // Add weighted premultiplied pixels so overlapping glyphs retain their brightness.
        painter.setCompositionMode(QPainter::CompositionMode_Plus);
        painter.setOpacity(1.0 - amount);
        painter.drawImage(QPointF(), outgoing);
        painter.setOpacity(amount);
        painter.drawImage(QPointF(), incoming);
    }

    void clearCrossfade() {
        outgoing = {};
        incoming = {};
        blended = {};
    }

    // Snap both windows relative to the same screen, before taking their difference.
    QPointF snapped(QPointF point) const {
        const auto origin = bar->screen()->geometry().topLeft();
        const double dpr = bar->devicePixelRatioF();
        return origin + QPointF(((point - origin) * dpr).toPoint()) / dpr;
    }

    QRect popupArea(const QRect &popup) const {
        const QRect screen = bar->screen()->availableGeometry();
        QRect area = popup;
        for (auto *action : bar->actions()) {
            auto *menu = action->menu();
            if (!menu || !action->isVisible()) {
                continue;
            }
            const QRect item = bar->actionGeometry(action);
            const QSize size = menu->sizeHint();
            const QPoint below = bar->mapToGlobal(item.bottomLeft() + QPoint(0, 1));
            QRect bounds(below, size);
            if (bounds.right() > screen.right()) {
                bounds.moveRight(screen.right());
            }
            if (bounds.bottom() > screen.bottom()) {
                bounds.moveBottom(below.y() - item.height() - 1);
            }
            area |= bounds;
        }
        return area.adjusted(-2, -2, 2, 2);
    }

    void open(WorkbenchMenu *menu) {
        const bool fresh = phase == Phase::Closed || !current;
        if (!fresh && (current != menu || !blended.isNull())) {
            beginCrossfade(menu);
        }
        current = menu;
        // At Show, the native handle can still map to the previous popup position.
        const QPoint origin = menu->geometry().topLeft();
        const QPoint center = bar->mapToGlobal(bar->actionGeometry(menu->menuAction()).center());
        const QRect popup(origin, menu->size());
        // Keep one native surface in place across a sweep, including reversals.
        if (fresh) {
            setGeometry(popupArea(popup));
        }
        else if (!geometry().contains(popup)) {
            setGeometry(geometry().united(popup));
        }
        target = {QRectF(snapped(origin), menu->size()), 1.0, 1.0,
                  double(std::clamp(center.x() - origin.x(), 0, menu->width()))};
        if (fresh) {
            frame = target;
            frame.bounds.setHeight(std::min(18, menu->height()));
            frame.scale = 0.94;
            frame.opacity = 0;
        }
        // A fully transparent layered window is click-through on Windows.
        menu->setWindowOpacity(1.0 / 255.0);
        start(fresh ? Phase::Opening : Phase::Switching, fresh ? 260 : 135);
    }

    void dismiss() {
        if (!bar->isVisible() || frame.opacity <= 0.0) {
            finish();
            return;
        }
        target = frame;
        target.opacity = 0;
        target.scale = std::min(0.97, frame.scale);
        start(Phase::Closing, std::max(35, qRound(140 * frame.opacity)));
    }

    void start(Phase next, int milliseconds) {
        // A hide/show pair in one event turn reuses the last displayed frame.
        phase = next;
        from = frame;
        duration = milliseconds;
        setWindowOpacity(frame.opacity);
        if (!isVisible()) {
            show();
            raise();
        }
        update();
        clock.start();
        timer.start();
    }

    void advance() {
        const double t = std::min(1.0, clock.nsecsElapsed() * 1e-6 / duration);
        if (!current || t >= 1.0) {
            if (current && current->isVisible() && phase != Phase::Closing) {
                timer.stop();
                frame = target;
                clearCrossfade();
                phase = Phase::Open;
                current->setWindowOpacity(1.0);
                hide();
            }
            else {
                finish();
            }
            return;
        }
        if (phase == Phase::Switching && !blended.isNull()) {
            blendContents(t * t * (3.0 - 2.0 * t));
        }
        const double p = phase == Phase::Opening ? opening.valueForProgress(t) : 1 - std::pow(1 - t, 3);
        auto mix = [p](auto a, auto b) { return a + (b - a) * p; };
        frame.bounds = QRectF(mix(from.bounds.topLeft(), target.bounds.topLeft()),
                              mix(from.bounds.size(), target.bounds.size()));
        frame.anchor = mix(from.anchor, target.anchor);
        frame.scale = mix(from.scale, target.scale);
        frame.opacity = phase == Phase::Opening ? std::min(1.0, p / 0.35) : mix(from.opacity, target.opacity);
        setWindowOpacity(frame.opacity);
        update();
    }

    void finish() {
        timer.stop();
        if (current && current->isVisible()) {
            current->setWindowOpacity(1.0);
        }
        hide();
        current = nullptr;
        clearCrossfade();
        phase = Phase::Closed;
    }

    QMenuBar *bar;
    QPointer<WorkbenchMenu> current;
    Phase phase = Phase::Closed;
    Frame from, target, frame;
    QImage outgoing, incoming, blended;
    QElapsedTimer clock;
    QTimer timer;
    QEasingCurve opening{QEasingCurve::BezierSpline};
    int duration = 0;
};

class MenuBarStyle : public QObject {
public:
    explicit MenuBarStyle(QMenuBar *bar):
        QObject(bar),
        bar(bar),
        hover(bar) {
        bar->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject *, QEvent *event) override {
        switch (event->type()) {
        case QEvent::Paint:
            drawBar();
            return true;
        case QEvent::MouseMove:
            hover.select(bar->actionAt(static_cast<QMouseEvent *>(event)->position().toPoint()));
            break;
        case QEvent::Leave:
            hover.select(openMenu());
            break;
        default: break;
        }
        return false;
    }

private:
    QAction *openMenu() const {
        auto *action = bar->activeAction();
        return action && action->menu() && action->menu()->isVisible() ? action : nullptr;
    }

    void drawBar() {
        if (!bar->underMouse()) {
            hover.select(openMenu());
        }
        QPainter painter(bar);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.fillRect(bar->rect(), QColor(24, 26, 30));
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(46, 47, 51));
        painter.drawRoundedRect(QRectF(0, -15, bar->width(), bar->height() + 15), 15, 15);
        for (auto *action : bar->actions()) {
            QRectF item = bar->actionGeometry(action);
            item.setHeight(29);
            item.moveCenter({item.center().x(), bar->height() * 0.5});
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(255, 255, 255, qRound(32 * hover.opacity(action))));
            painter.drawRoundedRect(item, 14.5, 14.5);
            painter.setPen(ink);
            painter.drawText(item, Qt::AlignCenter, label(action));
        }
    }

    QMenuBar *bar;
    MenuHover hover;
};
}

void setupMenuBar(QMenuBar *bar) {
    bar->setNativeMenuBar(false);
    bar->setMouseTracking(true);
    bar->setFixedHeight(42);
    bar->setStyleSheet("QMenuBar { padding: 5px 9px; spacing: 2px; background: transparent; }"
                       "QMenuBar::item { padding: 5px 15px; background: transparent; }");
    new MenuBarStyle(bar);
    new MenuMotion(bar);
}

QMenu *addWorkbenchMenu(QMenuBar *bar, const QString &title) {
    auto *menu = new WorkbenchMenu(title, bar);
    bar->addMenu(menu);
    return menu;
}
