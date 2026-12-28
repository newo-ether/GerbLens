#include "windowcontrols.h"

#include <QWKWidgets/widgetwindowagent.h>
#include <QAbstractButton>
#include <QDialog>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenuBar>
#include <QPainter>
#include <QMouseEvent>
#include <QWindow>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <dwmapi.h>
#endif

namespace {
using Role = QWK::WindowAgentBase;
constexpr int buttonWidth = 46;
constexpr int titleRadius = 15;

class CaptionButton : public QAbstractButton {
public:
    CaptionButton(Role::SystemButton role, QWidget *parent):
        QAbstractButton(parent),
        role(role) {
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_Hover);
        setFixedSize(buttonWidth, parent->height());
    }

protected:
    bool eventFilter(QObject *object, QEvent *event) override {
        if (event->type() == QEvent::WindowStateChange && object == window()) {
            setAccessibleName(window()->isMaximized() ? tr("Restore") : tr("Maximize"));
            update();
        }
        return QAbstractButton::eventFilter(object, event);
    }

    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        if (underMouse() || isDown()) {
            const QColor background = role == Role::Close ? QColor(203, 44, 55) : QColor(255, 255, 255, 26);
            painter.setOpacity(isDown() ? 0.7 : 1.0);
            if (qobject_cast<QDialog *>(window())) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(background);
                painter.drawRoundedRect(QRectF(rect()).adjusted(-titleRadius, -titleRadius, 0, 0),
                                        titleRadius, titleRadius);
            }
            else {
                painter.fillRect(rect(), background);
            }
            painter.setOpacity(1.0);
        }
        painter.setPen(QPen(QColor(244, 245, 248), 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.translate(QRectF(rect()).center());
        if (role == Role::Minimize) {
            painter.drawLine(QPointF(-5, 0), QPointF(5, 0));
        }
        else if (role == Role::Close) {
            painter.drawLine(QPointF(-5, -5), QPointF(5, 5));
            painter.drawLine(QPointF(-5, 5), QPointF(5, -5));
        }
        else if (window()->isMaximized()) {
            painter.drawRoundedRect(QRectF(-5, -2.5, 7.5, 7.5), 1, 1);
            const QPointF back[] = {{-2.5, -2.5}, {-2.5, -5}, {5, -5}, {5, 2.5}, {2.5, 2.5}};
            painter.drawPolyline(back, 5);
        }
        else {
            painter.drawRoundedRect(QRectF(-5, -5, 10, 10), 1.5, 1.5);
        }
    }

private:
    Role::SystemButton role;
};

class DialogTitleBar : public QWidget {
public:
    using QWidget::QWidget;

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(46, 47, 51));
        painter.drawRoundedRect(QRectF(rect()).adjusted(0, -titleRadius, 0, 0),
                                titleRadius, titleRadius);
    }

    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton) {
            if (auto *handle = window()->windowHandle(); handle && handle->startSystemMove()) {
                event->accept();
                return;
            }
        }
        QWidget::mousePressEvent(event);
    }
};

// Only the empty part of the existing QMenuBar is a non-client drag target.
class DragArea : public QWidget {
public:
    DragArea(QMenuBar *bar, QWK::WidgetWindowAgent *agent):
        QWidget(bar),
        bar(bar) {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        agent->setTitleBar(this);
        auto *window = bar->window();
        auto button = [&](Role::SystemButton role, const QString &name) {
            auto *item = new CaptionButton(role, bar);
            item->setAccessibleName(name);
            buttons.append(item);
            agent->setSystemButton(role, item);
            return item;
        };
        auto *minimize = button(Role::Minimize, tr("Minimize"));
        auto *maximize = button(Role::Maximize, tr("Maximize"));
        auto *close = button(Role::Close, tr("Close"));
        connect(minimize, &QAbstractButton::clicked, window, &QWidget::showMinimized);
        connect(maximize, &QAbstractButton::clicked, window, [window] {
            window->isMaximized() ? window->showNormal() : window->showMaximized();
        });
        connect(close, &QAbstractButton::clicked, window, &QWidget::close);
        window->installEventFilter(maximize);
        bar->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject *, QEvent *event) override {
        switch (event->type()) {
        case QEvent::Show:
        case QEvent::Resize:
        case QEvent::LayoutRequest: {
            int left = 0;
            for (auto *action : bar->actions()) {
                left = qMax(left, bar->actionGeometry(action).right() + 1);
            }
            int x = bar->width() - buttons.size() * buttonWidth;
            setGeometry(left, 0, qMax(0, x - left), bar->height());
            for (auto *button : buttons) {
                button->move(x, 0);
                x += buttonWidth;
            }
            break;
        }
        default: break;
        }
        return false;
    }

private:
    QMenuBar *bar;
    QList<CaptionButton *> buttons;
};
}

void setupWindowControls(QMenuBar *bar, QWK::WidgetWindowAgent *agent) {
    new DragArea(bar, agent);
}

WorkbenchDialog::WorkbenchDialog(QWidget *parent):
    QDialog(parent) {
#ifdef Q_OS_WIN
    // Keep a captioned window for DWM, but draw the entire client area ourselves.
    setWindowFlags(Qt::Dialog | Qt::CustomizeWindowHint | Qt::WindowTitleHint);
#else
    setWindowFlag(Qt::FramelessWindowHint);
#endif
}

#ifdef Q_OS_WIN
bool WorkbenchDialog::nativeEvent(const QByteArray &type, void *message, qintptr *result) {
    const auto *msg = static_cast<MSG *>(message);
    if (msg->message == WM_NCCALCSIZE && msg->wParam) {
        *result = 0;
        return true;
    }
    return QDialog::nativeEvent(type, message, result);
}

void WorkbenchDialog::showEvent(QShowEvent *event) {
    QDialog::showEvent(event);
    const auto hwnd = reinterpret_cast<HWND>(winId());
    // This MinGW SDK predates the Windows 11 attribute names.
    constexpr DWORD darkMode = 20;
    constexpr DWORD cornerPreference = 33;
    const BOOL dark = TRUE;
    const DWORD round = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd, darkMode, &dark, sizeof(dark));
    DwmSetWindowAttribute(hwnd, cornerPreference, &round, sizeof(round));
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOSIZE | SWP_NOMOVE |
                 SWP_NOZORDER | SWP_NOACTIVATE);
}
#endif

QWidget *createDialogTitleBar(QDialog *dialog) {
    auto *bar = new DialogTitleBar(dialog);
    bar->setFixedHeight(42);
    auto *layout = new QHBoxLayout(bar);
    layout->setContentsMargins(18, 0, 0, 0);
    auto *title = new QLabel(dialog->windowTitle(), bar);
    title->setAttribute(Qt::WA_TransparentForMouseEvents);
    title->setTextFormat(Qt::PlainText);
    QObject::connect(dialog, &QWidget::windowTitleChanged, title, &QLabel::setText);
    layout->addWidget(title, 1);
    auto *close = new CaptionButton(Role::Close, bar);
    close->setAccessibleName(QDialog::tr("Close"));
    QObject::connect(close, &QAbstractButton::clicked, dialog, &QDialog::reject);
    layout->addWidget(close);
    return bar;
}
