#include "workbenchmenu.h"
#include "spring.h"

#include <QElapsedTimer>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QTimer>
#include <QVariantAnimation>
#include <algorithm>
#include <cmath>

namespace {
constexpr int fadeDuration = 145;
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

// Qt closes the popup immediately. Only the last painted frame fades away.
class MenuFadeOut : public QWidget {
public:
    MenuFadeOut(QWidget *parent, QPoint position, const QPixmap &frame, double opacity):
        QWidget(parent),
        frame(frame) {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setGeometry(QRect(position, frame.deviceIndependentSize().toSize()));
        fade.setDuration(fadeDuration);
        fade.setStartValue(opacity);
        fade.setEndValue(0.0);
        fade.setEasingCurve(QEasingCurve::InOutSine);
        connect(&fade, &QVariantAnimation::valueChanged, this, [this] { update(); });
        connect(&fade, &QVariantAnimation::finished, this, &QWidget::deleteLater);
        show();
        raise();
        fade.start();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setOpacity(fade.currentValue().toDouble());
        painter.drawPixmap(0, 0, frame);
    }

private:
    QPixmap frame;
    QVariantAnimation fade;
};

class WorkbenchMenu : public QMenu {
public:
    WorkbenchMenu(const QString &title, QMenuBar *bar):
        QMenu(title, bar),
        root(bar->window()),
        hover(this) {
        setWindowFlag(Qt::FramelessWindowHint);
        setWindowFlag(Qt::NoDropShadowWindowHint);
        setAttribute(Qt::WA_TranslucentBackground);
        setMouseTracking(true);
        setFont(bar->font());
        setStyleSheet("QMenu { background: transparent; border: 0; padding: 7px; }"
                      "QMenu::item { padding: 7px 18px 7px 14px; min-width: 166px; }"
                      "QMenu::separator { height: 9px; }");
        fade.setDuration(fadeDuration);
        fade.setStartValue(0.0);
        fade.setEndValue(1.0);
        fade.setEasingCurve(QEasingCurve::InOutSine);
        connect(&fade, &QVariantAnimation::valueChanged, this, [this] { update(); });
        connect(this, &QMenu::aboutToShow, this, [this] {
            if (oldFrame) {
                oldFrame->hide();
                oldFrame->deleteLater();
                oldFrame = nullptr;
            }
            lastFrame = {};
            hover.reset();
            fade.start();
        });
        connect(this, &QMenu::aboutToHide, this, [this] {
            fade.stop();
            hover.reset();
            const double opacity = fade.currentValue().toDouble();
            if (!oldFrame && root->isVisible() && opacity > 0.02 && !lastFrame.isNull()) {
                oldFrame = new MenuFadeOut(root, lastPosition, lastFrame, opacity);
            }
        });
    }

protected:
    void paintEvent(QPaintEvent *) override {
        hover.select(activeAction());
        lastFrame = QPixmap(size() * devicePixelRatioF());
        lastFrame.setDevicePixelRatio(devicePixelRatioF());
        lastFrame.fill(Qt::transparent);
        lastPosition = root->mapFromGlobal(mapToGlobal(QPoint()));
        QPainter surface(&lastFrame);
        surface.setRenderHint(QPainter::Antialiasing);
        surface.setPen(QColor(255, 255, 255, 36));
        surface.setBrush(QColor(49, 50, 55, 253));
        surface.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 14, 14);
        for (auto *action : actions()) {
            drawItem(surface, action);
        }
        surface.end();

        QPainter painter(this);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.fillRect(rect(), Qt::transparent);
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
        painter.setOpacity(fade.currentValue().toDouble());
        painter.drawPixmap(0, 0, lastFrame);
    }

private:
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
        QFont hint = font();
        hint.setPixelSize(12);
        painter.setFont(hint);
        painter.setPen(alpha > 0.45 ? ink : muted);
        painter.drawText(text, Qt::AlignRight | Qt::AlignVCenter, shortcutLabel(action));
    }

    QWidget *root;
    MenuHover hover;
    QVariantAnimation fade;
    QPointer<MenuFadeOut> oldFrame;
    QPixmap lastFrame;
    QPoint lastPosition;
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
}

QMenu *addWorkbenchMenu(QMenuBar *bar, const QString &title) {
    auto *menu = new WorkbenchMenu(title, bar);
    bar->addMenu(menu);
    return menu;
}
