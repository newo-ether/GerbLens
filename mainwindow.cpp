#include "mainwindow.h"
#include "loadcancel.h"
#include <QThread>
#include <QTimer>
#include "./ui_mainwindow.h"
#include "examplescene.h"
#include "exportdialog.h"
#include "geometrybuilder.h"
#include "gerberparser.h"
#include "layerpanel.h"
#include <QLayout>
#include <memory>
#include "scenegeometry.h"
#include "workbenchmenu.h"
#include "windowcontrols.h"
#include <QWKWidgets/widgetwindowagent.h>

#include <QApplication>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QKeySequence>
#include <QMessageBox>
#include <QMenu>
#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QPainter>
#include <QScreen>
#include <algorithm>
#include <cmath>
#include <exception>
#include <string_view>

struct LoadResult {
    std::vector<GerbLens::Layer> stack;
    std::atomic_bool cancelled = false;
    std::atomic_int phase = 0;
    int files = 0;
    QString name;
    QString error;
};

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
    layers = new LayerPanel(ui->centralwidget, this);
    addDockWidget(Qt::RightDockWidgetArea, layers);
    resizeDocks({layers}, {300}, Qt::Horizontal);
    setStyleSheet("QMainWindow::separator {width:6px;background:#181a1e}"
                  "QMainWindow::separator:hover {background:#3972aa}");
    connect(layers, &LayerPanel::addRequested, this, [this] { openGerber(true); });
    connect(layers, &LayerPanel::layersChanged, this, &MainWindow::updateLayerTitle);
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
    cancelLoad = new QPushButton(tr("Cancel load"), ui->statusbar);
    cancelLoad->setObjectName("cancelLoad");
    cancelLoad->setStyleSheet("QPushButton { color:#85beff; background:transparent; padding:4px 14px; }");
    ui->statusbar->addPermanentWidget(cancelLoad);
    cancelLoad->hide();
    connect(cancelLoad, &QPushButton::clicked, this, [this] {
        if (pending) {
            pending->cancelled = true;
            cancelLoad->setEnabled(false);
            ui->statusbar->update();
        }
    });
    connect(ui->centralwidget, &Viewport::statusChanged, ui->statusbar, qOverload<>(&QWidget::update));

    const QSize available = screen()->availableGeometry().size();
    setMinimumSize(452, 320);
    resize(std::min(1104, available.width() - 68), std::min(756, available.height() - 106));
}

MainWindow::~MainWindow() {
    if (loader) {
        pending->cancelled = true;
        loader->wait();
    }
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
    file->addAction(tr("&Open..."), QKeySequence::Open, this, [this] { openGerber(); });
    file->addAction(tr("&Add layers..."), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O),
                    this, [this] { openGerber(true); });
    file->addAction(tr("&Export image..."), QKeySequence(Qt::CTRL | Qt::Key_E), this, [this, view] {
        showExportDialog(this, view->scene(), view->viewBounds(), exportName, view->selection(), view->usesCpu());
    });
    file->addAction(tr("Reset example"), this, [this, view] {
        layers->show();
        layout()->activate();
        exportName = QStringLiteral("GerbLens.png");
        view->setScene(GerbLens::createExampleScene());
        layers->refresh();
        setWindowTitle(QStringLiteral("GerbLens"));
    });
    fileActions = file->actions();
    file->addSeparator();
    file->addAction(tr("Close window\tAlt+F4"), this, &QWidget::close);

    auto *display = addWorkbenchMenu(bar, tr("&View"));
    display->addAction(tr("Fit board"), Qt::Key_F, view, &Viewport::fitBoard);
    auto *zoomIn = display->addAction(tr("Zoom in"), view, [view] { view->zoomBy(1); });
    zoomIn->setShortcuts({QKeySequence(Qt::Key_Plus), QKeySequence(Qt::Key_Equal)});
    display->addAction(tr("Zoom out"), Qt::Key_Minus, view, [view] { view->zoomBy(-1); });
    display->addSeparator();
    display->addAction(tr("Toggle toolbar"), Qt::Key_T, view, &Viewport::toggleToolbar);

    auto *viewer = layers->toggleViewAction();
    viewer->setObjectName("layerViewer");
    viewer->setShortcut(Qt::Key_L);
    display->addAction(viewer);
    auto *cpu = display->addAction(tr("Use CPU renderer"));
    cpu->setObjectName("cpuRenderer");
    cpu->setCheckable(true);
    cpu->setChecked(view->usesCpu());
    connect(cpu, &QAction::triggered, view, &Viewport::setCpu);
    connect(view, &Viewport::cpuChanged, cpu, &QAction::setChecked);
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

void MainWindow::updateLayerTitle() {
    const auto &stack = ui->centralwidget->scene().layers;
    const QString name = stack.size() == 1 ? stack.front().name : tr("%1 layers").arg(stack.size());
    exportName = stack.size() == 1 ? QFileInfo(name).completeBaseName() + ".png" : "GerbLens.png";
    setWindowTitle(stack.empty() ? QStringLiteral("GerbLens") : name + " | GerbLens");
}

void MainWindow::openGerber(bool append) {
    if (loader) {
        return;
    }
    const auto paths = QFileDialog::getOpenFileNames(
        this, append ? tr("Add layers") : tr("Open Gerber"), {},
        tr("Gerber files (*.gbr *.ger *.gerb *.grb *.pho *.gtl *.gbl *.gto *.gbo "
           "*.gts *.gbs *.gtp *.gbp *.gko *.gm1);;All files (*)"));
    startLoad(paths, append);
}

void MainWindow::setLoading(bool active) {
    for (auto *action : fileActions) {
        action->setEnabled(!active);
    }
    layers->setEnabled(!active);
    cancelLoad->setEnabled(active);
    cancelLoad->setVisible(active);
    ui->statusbar->update();
}

static void readLayers(LoadResult &result, const QStringList &paths) {
    using namespace GerbLens;
    LoadScope scope(result.cancelled);
    auto &stack = result.stack;
    auto &name = result.name;
    const auto reportError = [&](const QString &reason) {
        result.error = reason;
        stack.clear();
    };
    try {
        constexpr QRgb tints[] = {0xffffff, 0x40baff, 0xff9963, 0x74e4b0, 0xe999ff, 0xffda6d};
        for (const auto &path : paths) {
            LoadScope::checkpoint();
            name = QFileInfo(path).fileName();
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly)) {
                reportError(file.errorString());
                return;
            }
            QByteArray bytes;
            while (!file.atEnd()) {
                LoadScope::checkpoint();
                auto chunk = file.read(1024 * 1024);
                if (chunk.isEmpty()) {
                    break;
                }
                bytes += chunk;
            }
            ++result.phase;
            if (file.error() != QFileDevice::NoError) {
                reportError(file.errorString());
                return;
            }
            const std::string_view source(bytes.constData(), static_cast<std::size_t>(bytes.size()));
            auto document = std::make_shared<GerberDocument>(parseGerber(source));
            ++result.phase;
            const auto shapes = buildGeometry(*document);
            ++result.phase;
            if (shapes.empty()) {
                reportError(QObject::tr("The file contains no drawable geometry."));
                return;
            }
            auto geometry = std::make_shared<SceneGeometry>(SceneGeometry::fromShapes(shapes));
            const auto tint = QColor::fromRgb(tints[stack.size() % std::size(tints)]);
            stack.push_back({name, geometry, document, tint, stack.empty() ? 100 : 75});
            ++result.phase;
        }
    }
    catch (const std::exception &error) {
        reportError(QString::fromUtf8(error.what()));
    }
    if (result.cancelled) {
        stack.clear();
    }
}

void MainWindow::startLoad(QStringList paths, bool append) {
    if (loader || paths.isEmpty()) {
        return;
    }
    pending = std::make_shared<LoadResult>();
    pending->files = paths.size();
    if (append) {
        pending->stack = layers->stackForAppend();
    }
    loader = QThread::create([job = pending, paths = std::move(paths)] {
        readLayers(*job, paths);
    });
    loader->setParent(this);
    auto *timer = new QTimer(loader);
    connect(timer, &QTimer::timeout, ui->statusbar, qOverload<>(&QWidget::update));
    connect(loader, &QThread::finished, this, [this, timer] {
        timer->stop();
        loader->wait();
        loader->deleteLater();
        loader = nullptr;
        auto job = std::move(pending);
        setLoading(false);
        if (job->cancelled) {
            return;
        }
        if (!job->error.isEmpty()) {
            QMessageBox message(QMessageBox::Warning, tr("Open Gerber"), {}, QMessageBox::Ok, this);
            message.setTextFormat(Qt::PlainText);
            message.setText(tr("Could not open %1.\n\n%2").arg(job->name, job->error));
            message.exec();
            return;
        }
        layers->show();
        layout()->activate();
        ui->centralwidget->setLayers(std::move(job->stack), true);
        layers->refresh();
        updateLayerTitle();
    }, Qt::QueuedConnection);
    setLoading(true);
    timer->start(60);
    loader->start();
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
    help->setText(tr("Ctrl+O  Open one or more Gerber files\n"
                      "Ctrl+Shift+O  Add layers\n"
                      "Ctrl+E  Export PNG, TIFF or BMP\n\n"
                      "L    Toggle Layers\n"
                      "V    Click to inspect, drag to select an export area\n"
                      "H    Pan, or hold the middle mouse button\n"
                      "Z    Zoom in by dragging right or up\n"
                      "     Zoom out by dragging left or down\n"
                      "M    Measure in mm, hold Alt to bypass snapping\n\n"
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
    if (pending) {
        const int phase = pending->phase;
        const QStringList labels{tr("Reading"), tr("Parsing"), tr("Geometry"), tr("Indexing")};
        const auto stage = phase == pending->files * 4 ? tr("Finishing") : labels[phase % 4];
        const auto label = pending->cancelled ? tr("Cancelling...") :
            tr("%1    %2 / %3").arg(stage).arg(std::min(phase / 4 + 1, pending->files)).arg(pending->files);
        painter.drawText(QRectF(18, 0, status->width() - 145, h), Qt::AlignVCenter | Qt::AlignLeft, label);
        painter.fillRect(QRectF(0, h - 2, status->width() * (phase / (4.0 * pending->files)), 2), QColor(133, 190, 255));
        return;
    }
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
