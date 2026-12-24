#include "mainwindow.h"
#include "./ui_mainwindow.h"
#include "workbenchmenu.h"

#include <QApplication>
#include <QMenu>
#include <QMessageBox>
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
    ui->setupUi(this);
    QPalette colors = palette();
    colors.setColor(QPalette::Window, QColor(24, 26, 30));
    setPalette(colors);
    setAutoFillBackground(true);
    createMenus();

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
    setupMenuBar(bar);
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
    QMessageBox dialog(this);
    dialog.setOption(QMessageBox::Option::DontUseNativeDialog);
    dialog.setPalette(QApplication::palette());
    dialog.setFont(font());
    dialog.setWindowTitle(tr("GerbLens controls"));
    dialog.setTextFormat(Qt::PlainText);
    dialog.setText(tr("V    Drag a marquee\n"
                      "H    Pan, or hold the middle mouse button\n"
                      "Z    Zoom in by dragging right or up\n"
                      "     Zoom out by dragging left or down\n"
                      "M    Drag to measure in millimetres\n\n"
                      "F    Fit board\n"
                      "T    Toggle toolbar\n"
                      "Esc  Clear overlay"));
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
