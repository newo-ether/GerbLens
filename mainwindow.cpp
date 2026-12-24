#include "mainwindow.h"
#include "./ui_mainwindow.h"
#include "workbenchmenu.h"
#include "windowcontrols.h"
#include <QWKWidgets/widgetwindowagent.h>

#include <QApplication>
#include <QMenu>
#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QPainter>
#include <QScreen>
#include <algorithm>
#include <cmath>

namespace {
using Tool = ToolPalette::Tool;

QString toolName(Tool tool) {
    switch (tool) {
    case Tool::Cursor: return "Select";
    case Tool::Hand: return "Hand";
    case Tool::Zoom: return "Zoom";
    case Tool::Measure: return "Measure";
    }
    return {};
}

QString coordinate(double value) {
    if (std::abs(value) < 0.0005) {
        value = 0.0;
    }
    const QString text = QString::number(value, 'f', 3);
    return text.size() <= 11 ? text : QString::number(value, 'e', 3);
}
}

MainWindow::MainWindow(QWidget *parent):
    QMainWindow(parent),
    ui(new Ui::MainWindow) {
    auto *agent = new QWK::WidgetWindowAgent(this);
    const bool customFrame = agent->setup(this);
    ui->setupUi(this);
    QPalette colors = palette();
    colors.setColor(QPalette::Window, QColor(24, 26, 30));
    setPalette(colors);
    setAutoFillBackground(true);
    createMenus();
    setupMenuBar(ui->menubar);
    if (customFrame) {
        agent->setWindowAttribute(QStringLiteral("dark-mode"), true);
        setupWindowControls(ui->menubar, agent);
    }

    ui->statusbar->setSizeGripEnabled(false);
    ui->statusbar->setFixedHeight(35);
    ui->statusbar->setStyleSheet("QStatusBar { background: transparent; border: 0; }");
    ui->statusbar->installEventFilter(this);
    connect(ui->centralwidget, &Viewport::statusChanged, ui->statusbar, qOverload<>(&QWidget::update));

    const QSize available = screen()->availableGeometry().size();
    setMinimumSize(452, 320);
    resize(std::min(1104, available.width() - 68), std::min(756, available.height() - 106));
}

MainWindow::~MainWindow() {
    ui->statusbar->removeEventFilter(this);
    delete ui;
}

void MainWindow::showEvent(QShowEvent *event) {
    QMainWindow::showEvent(event);
    if (firstShow) {
        firstShow = false;
        ui->centralwidget->fitBoard();
        ui->centralwidget->setFocus();
    }
}

void MainWindow::createMenus() {
    auto *bar = ui->menubar;
    auto *view = ui->centralwidget;
    auto *file = addWorkbenchMenu(bar, tr("&File"));
    file->addAction(tr("Reset example"), view, [view] {
        view->clearOverlay();
        view->fitBoard();
    });
    file->addSeparator();
    file->addAction(tr("Close window\tAlt+F4"), this, &QWidget::close);

    auto *display = addWorkbenchMenu(bar, tr("&View"));
    display->addAction(tr("Fit board"), Qt::Key_F, view, &Viewport::fitBoard);
    auto *zoomIn = display->addAction(tr("Zoom in"), view, [view] { view->zoomBy(1); });
    zoomIn->setShortcuts({QKeySequence(Qt::Key_Plus), QKeySequence(Qt::Key_Equal)});
    display->addAction(tr("Zoom out"), Qt::Key_Minus, view, [view] { view->zoomBy(-1); });
    display->addSeparator();
    display->addAction(tr("Toggle toolbar"), Qt::Key_T, view, &Viewport::toggleToolbar);

    auto *tools = addWorkbenchMenu(bar, tr("&Tools"));
    // The viewport handles these four keys and emits shortcutPressed exactly once.
    const auto addTool = [tools, view](Tool tool, const QString &key) {
        tools->addAction(toolName(tool) + '\t' + key, view, [view, tool] { view->setTool(tool); });
    };
    addTool(Tool::Cursor, "V");
    addTool(Tool::Hand, "H");
    addTool(Tool::Zoom, "Z");
    addTool(Tool::Measure, "M");
    tools->addSeparator();
    tools->addAction(tr("Clear overlay"), Qt::Key_Escape, view, &Viewport::clearOverlay);

    auto *help = addWorkbenchMenu(bar, tr("&Help"));
    help->addAction(tr("Controls"), Qt::Key_F1, this, &MainWindow::showControls);
}

void MainWindow::showControls() {
    WorkbenchDialog dialog(this);
    dialog.setWindowTitle(tr("GerbLens controls"));
    QPalette colors = palette();
    colors.setColor(QPalette::WindowText, QColor(244, 245, 248));
    dialog.setPalette(colors);
    auto *title = createDialogTitleBar(&dialog);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setSizeConstraint(QLayout::SetFixedSize);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(title);
    auto *body = new QVBoxLayout;
    body->setContentsMargins(22, 20, 22, 18);
    body->setSpacing(18);
    layout->addLayout(body);
    auto *help = new QLabel(&dialog);
    help->setTextFormat(Qt::PlainText);
    help->setText(tr("V    Drag a marquee\n"
                      "H    Pan, or hold the middle mouse button\n"
                      "Z    Zoom in by dragging right or up\n"
                      "     Zoom out by dragging left or down\n"
                      "M    Drag to measure in millimetres\n\n"
                      "F    Fit board\n"
                      "T    Toggle toolbar\n"
                      "Esc  Clear overlay"));
    body->addWidget(help);
    auto *ok = new QPushButton(tr("OK"), &dialog);
    ok->setDefault(true);
    ok->setStyleSheet("QPushButton { background: #197FF5; color: white; border: none;"
                      " border-radius: 14px; min-width: 80px; min-height: 28px; }"
                      "QPushButton:hover { background: #2993FF; }"
                      "QPushButton:pressed { background: #1268CA; }");
    connect(ok, &QPushButton::clicked, &dialog, &QDialog::accept);
    body->addWidget(ok, 0, Qt::AlignRight);
    dialog.exec();
}

bool MainWindow::eventFilter(QObject *object, QEvent *event) {
    if (object == ui->statusbar && event->type() == QEvent::Paint) {
        drawStatus();
        return true;
    }
    return QMainWindow::eventFilter(object, event);
}

void MainWindow::drawStatus() {
    auto *status = ui->statusbar;
    const auto *view = ui->centralwidget;
    const auto point = view->cursorWorldPosition();
    const int h = status->height();
    const QColor ink(244, 245, 248);
    const QColor muted(181, 185, 194);
    QPainter painter(status);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(status->rect(), QColor(24, 26, 30));
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(46, 47, 51));
    painter.drawRoundedRect(QRectF(0, 0, status->width(), h + 15), 15, 15);

    QFont text = status->font();
    text.setPixelSize(13);
    painter.setFont(text);
    painter.setPen(muted);
    painter.drawText(QRectF(18, 0, 85, h), Qt::AlignVCenter | Qt::AlignLeft, toolName(view->tool()));
    const double cell = QFontMetricsF(text).horizontalAdvance('0');
    double right = status->width() - 16.0;
    painter.drawText(QRectF(right - cell * 2, 0, cell * 2 + 1, h), Qt::AlignCenter, "mm");
    right -= cell * 2 + 15;
    const double span = 11 * cell + 1;
    for (bool y : {true, false}) {
        const QString value = point ? coordinate(y ? point->y() : point->x()) : QString("...");
        painter.setPen(ink);
        painter.drawText(QRectF(right - span, 0, span, h), Qt::AlignVCenter | Qt::AlignRight, value);
        right -= span + 5;
        painter.setPen(QColor(133, 190, 255));
        painter.drawText(QRectF(right - 14, 0, 14, h), Qt::AlignCenter, y ? "Y" : "X");
        right -= 35;
    }
    if (const auto length = view->measurement(); length && status->width() > 540) {
        text.setPixelSize(12);
        painter.setFont(text);
        painter.setPen(ink);
        painter.drawText(QRectF(105, 0, right - 105, h), Qt::AlignVCenter | Qt::AlignLeft,
                         QString::number(*length, 'f', 3) + " mm");
    }
}
