#include "exportdialog.h"
#include "imageexport.h"
#include "scenegeometry.h"
#include "windowcontrols.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileInfo>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QMessageBox>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>
#include <memory>

namespace {

class ExportDialog : public WorkbenchDialog {
public:
    explicit ExportDialog(QWidget *parent):
        WorkbenchDialog(parent) {}

    void reject() override {
        if (running) {
            progress.cancel.store(true);
            setWindowTitle(tr("Cancelling export..."));
            return;
        }
        WorkbenchDialog::reject();
    }

    GerbLens::ExportProgress progress;
    bool running = false;
};

} // namespace

void showExportDialog(QWidget *parent, const GerbLens::SceneGeometry &scene,
                      GerbLens::AABB view, const QString &name,
                      std::optional<GerbLens::AABB> selection, bool cpuDefault) {
    using GerbLens::ImageFormat;
    const auto board = scene.bounds();
    if (!board) {
        QMessageBox::information(parent, QObject::tr("Export image"), QObject::tr("Show at least one layer first."));
        return;
    }
    ExportDialog dialog(parent);
    dialog.setWindowTitle(QObject::tr("Export image"));
    QPalette palette = parent->palette();
    palette.setColor(QPalette::WindowText, QColor(244, 245, 248));
    palette.setColor(QPalette::Text, QColor(244, 245, 248));
    palette.setColor(QPalette::Base, QColor(46, 47, 51));
    dialog.setPalette(palette);
    dialog.setStyleSheet(
        "QComboBox {background:#2e2f33;color:white;border:1px solid #44464d;border-radius:7px;padding:6px 9px;}"
        "QComboBox QAbstractItemView {background:#2e2f33;color:white;selection-background-color:#197ff5;}"
        "QCheckBox:disabled,QRadioButton:disabled { color:#737783; }"
        "QPushButton { background: #34363d; color: white; border: none;"
        " border-radius: 15px; min-width: 98px; min-height: 30px; }"
        "QPushButton:hover { background: #464952; }"
        "QPushButton#save { background: #197ff5; }"
        "QPushButton#save:hover { background: #2993ff; }"
        "QPushButton#save:disabled { background: #34363d; color: #90949c; }"
        "QProgressBar { background: #34363d; border: none; border-radius: 4px; }"
        "QProgressBar::chunk { background: #197ff5; border-radius: 4px; }");
    auto *layout = new QVBoxLayout(&dialog);
    layout->setSizeConstraint(QLayout::SetFixedSize);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(createDialogTitleBar(&dialog));
    auto *body = new QVBoxLayout;
    body->setContentsMargins(22, 18, 22, 18);
    body->setSpacing(16);
    layout->addLayout(body);

    auto *settings = new QWidget(&dialog);
    auto *form = new QFormLayout(settings);
    form->setContentsMargins(0, 0, 0, 0);
    form->setVerticalSpacing(14);
    form->setHorizontalSpacing(22);
    auto *scope = new QHBoxLayout;
    auto *full = new QRadioButton(QObject::tr("Entire board"));
    auto *current = new QRadioButton(QObject::tr("Current view"));
    full->setChecked(true);
    scope->addWidget(full);
    scope->addSpacing(12);
    scope->addWidget(current);
    auto *marquee = new QRadioButton(QObject::tr("Selection"));
    marquee->setEnabled(selection.has_value());
    scope->addSpacing(12);
    scope->addWidget(marquee);
    form->addRow(QObject::tr("Area"), scope);
    if (selection) {
        marquee->setChecked(true);
    }
    auto *formats = new QHBoxLayout;
    auto *format = new QComboBox;
    format->addItems({"PNG", "TIFF", "BMP"});
    auto *depth = new QComboBox;
    depth->addItems({QObject::tr("8-bit grayscale"), QObject::tr("1-bit black / white")});
    formats->addWidget(format, 1);
    formats->addWidget(depth, 2);
    form->addRow(QObject::tr("Format"), formats);
    auto *dpi = new QSpinBox;
    dpi->setRange(1, 100000);
    dpi->setValue(1200);
    dpi->setSuffix(" dpi");
    dpi->setMinimumHeight(30);
    dpi->setButtonSymbols(QAbstractSpinBox::NoButtons);
    dpi->setStyleSheet("QSpinBox { background: #2e2f33; color: white; padding-left: 9px;"
                       " border: 1px solid #44464d; border-radius: 7px; }"
                       "QSpinBox:focus { border-color: #197ff5; }");
    form->addRow(QObject::tr("Resolution"), dpi);
    auto *size = new QLabel;
    size->setStyleSheet("color: #85beff;");
    form->addRow(QObject::tr("Output"), size);
    auto *aa = new QCheckBox(QObject::tr("Antialias edges"));
    auto *alpha = new QCheckBox(QObject::tr("Transparent background"));
    auto *invert = new QCheckBox(QObject::tr("White ink"));
    auto *mirror = new QCheckBox(QObject::tr("Mirror horizontally"));
    aa->setChecked(true);
    auto *cpu = new QCheckBox(QObject::tr("Use CPU renderer"));
    cpu->setObjectName("cpuExport");
    cpu->setChecked(cpuDefault);
    auto *checks = new QVBoxLayout;
    checks->setSpacing(10);
    for (auto *box : {aa, alpha, invert, mirror, cpu}) {
        checks->addWidget(box);
    }
    form->addRow(QObject::tr("Options"), checks);
    if (scene.layers.size() > 1) {
        auto *note = new QLabel(QObject::tr("Visible layers are merged as a mask.\nDisplay colors and opacity are ignored."));
        note->setStyleSheet("color:#a8acb6;");
        form->addRow(QString(), note);
    }
    body->addWidget(settings);
    auto *bar = new QProgressBar;
    bar->setFixedHeight(8);
    bar->setTextVisible(false);
    bar->setRange(0, 100);
    bar->setValue(0);
    body->addWidget(bar);
    bar->hide();
    auto *buttons = new QHBoxLayout;
    auto *cancel = new QPushButton(QObject::tr("Cancel"));
    auto *save = new QPushButton(QObject::tr("Export..."));
    save->setObjectName("save");
    save->setDefault(true);
    buttons->addStretch();
    buttons->addWidget(cancel);
    buttons->addWidget(save);
    body->addLayout(buttons);
    QObject::connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);

    GerbLens::ExportOptions options;
    const auto update = [&] {
        options.area = marquee->isChecked() && selection ? *selection : current->isChecked() ? view : *board;
        options.format = static_cast<ImageFormat>(format->currentIndex());
        options.monochrome = depth->currentIndex() == 1;
        aa->setEnabled(!options.monochrome);
        alpha->setEnabled(!options.monochrome && options.format == ImageFormat::Png);
        if (!alpha->isEnabled()) {
            alpha->setChecked(false);
        }
        if (!aa->isEnabled()) {
            aa->setChecked(false);
        }
        options.dpi = dpi->value();
        const auto pixels = options.pixelSize();
        const auto mm = options.area.max - options.area.min;
        const auto error = options.validationError();
        size->setText(!error.isEmpty() ? error :
            QStringLiteral("%1 x %2 px\n%3 x %4 mm").arg(pixels.width()).arg(pixels.height())
                .arg(mm.x, 0, 'f', 3).arg(mm.y, 0, 'f', 3));
        save->setEnabled(error.isEmpty());
    };
    for (auto *radio : {full, current, marquee}) {
        QObject::connect(radio, &QRadioButton::toggled, &dialog, update);
    }
    QObject::connect(format, &QComboBox::currentIndexChanged, &dialog, update);
    QObject::connect(depth, &QComboBox::currentIndexChanged, &dialog, update);
    QObject::connect(dpi, &QSpinBox::valueChanged, &dialog, update);
    update();

    QOffscreenSurface surface;
    QTimer timer;
    GerbLens::ExportResult result;
    std::unique_ptr<QThread> worker;
    QObject::connect(&timer, &QTimer::timeout, &dialog, [&] {
        const int percent = dialog.progress.percent.load();
        bar->setValue(percent);
        if (!dialog.progress.cancel.load()) {
            dialog.setWindowTitle(QObject::tr("Exporting   %1%").arg(percent));
        }
    });
    QObject::connect(save, &QPushButton::clicked, &dialog, [&] {
        const auto suffix = format->currentText().toLower();
        const QString filter = options.format == ImageFormat::Tiff ? "TIFF image (*.tiff *.tif)" :
            QObject::tr("%1 image (*.%2)").arg(format->currentText(), suffix);
        QFileDialog picker(&dialog, QObject::tr("Save image"), {}, filter);
        picker.setAcceptMode(QFileDialog::AcceptSave);
        picker.setDefaultSuffix(suffix);
        picker.selectFile(QFileInfo(name).completeBaseName() + "." + suffix);
        if (picker.exec() != QDialog::Accepted) {
            return;
        }
        const auto path = picker.selectedFiles().first();
        const auto ext = QFileInfo(path).suffix().toLower();
        if (ext != suffix && !(suffix == "tiff" && ext == "tif")) {
            QMessageBox::warning(&dialog, QObject::tr("Export image"), QObject::tr("Choose a .%1 file.").arg(suffix));
            return;
        }
        options.cpu = cpu->isChecked() || !QOpenGLContext::supportsThreadedOpenGL();
        if (!options.cpu) {
            surface.setFormat(QSurfaceFormat::defaultFormat());
            surface.create();
            options.cpu = !surface.isValid();
        }
        options.antialias = aa->isChecked();
        options.transparent = alpha->isChecked();
        options.invert = invert->isChecked();
        options.mirror = mirror->isChecked();
        settings->setEnabled(false);
        save->setEnabled(false);
        save->hide();
        bar->show();
        dialog.running = true;
        auto &progress = dialog.progress;
        worker.reset(QThread::create([&, path, options] {
            result = GerbLens::exportImage(scene, options, path, surface, progress);
        }));
        QObject::connect(worker.get(), &QThread::finished, &dialog, &QDialog::accept,
                         Qt::QueuedConnection);
        timer.start(75);
        worker->start();
    });
    // Modality keeps the scene immutable. Also join on application shutdown.
    dialog.exec();
    if (worker) {
        dialog.progress.cancel.store(true);
        worker->wait();
        if (!result.error.isEmpty()) {
            QMessageBox::warning(parent, QObject::tr("Export image"), result.error);
        }
    }
}
