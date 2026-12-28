#ifndef IMAGEEXPORT_H
#define IMAGEEXPORT_H

#include "aabb.h"

#include <QSize>
#include <QString>
#include <atomic>

class QOffscreenSurface;

namespace GerbLens {

struct SceneGeometry;

enum class ImageFormat { Png, Tiff, Bmp };

struct ExportOptions {
    AABB area{};
    int dpi = 1200;
    bool antialias = true;
    bool transparent = false;
    bool invert = false;
    bool mirror = false;

    ImageFormat format = ImageFormat::Png;
    bool monochrome = false;
    bool cpu = false;
    enum class Readback { Auto, Direct, Pbo };
    Readback readback = Readback::Auto;

    QSize pixelSize() const;
    QString validationError() const;
};

struct ExportProgress {
    std::atomic_bool cancel = false;
    std::atomic_int percent = 0;
    bool usedPbo = false;
    bool usedCpu = false;
};

struct ExportResult {
    bool saved = false;
    QString error;
};

// The GUI owns the surface. The calling thread owns the context and file.
ExportResult exportImage(const SceneGeometry &scene, const ExportOptions &options,
                         const QString &path, QOffscreenSurface &surface,
                         ExportProgress &progress, int tileSize = 4096);

inline ExportResult exportPng(const SceneGeometry &scene, ExportOptions options,
                              const QString &path, QOffscreenSurface &surface,
                              ExportProgress &progress, int tileSize = 4096) {
    options.format = ImageFormat::Png;
    return exportImage(scene, options, path, surface, progress, tileSize);
}

} // namespace GerbLens

#endif // IMAGEEXPORT_H
