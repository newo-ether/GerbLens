// GerbLensBench [board.gbr]   (requires desktop OpenGL 4.5)
// Frame timings include submission and glFinish, but no swap, readback or UI.
// Export timings include context creation, upload, encoding and atomic save.
#include "cpurenderer.h"
#include "rasterisa.h"
#include "geometrybuilder.h"
#include "gerberparser.h"
#include "imageexport.h"
#include "openglrenderer.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QScopeGuard>
#include <QTemporaryFile>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>

#undef main
namespace GerbLens {
namespace {
using Samples = std::vector<double>;
using Cull = RenderParams::Culling;
using Pack = ExportOptions::Readback;

void check(bool ok, const char *message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}

double timed(auto run) {
    QElapsedTimer t;
    t.start();
    run();
    return t.nsecsElapsed() * 1e-6;
}

double percentile(Samples samples, double p = .5) {
    std::sort(samples.begin(), samples.end());
    return samples[std::size_t(std::ceil(samples.size() * p)) - 1];
}

QByteArray grid(int count) {
    QByteArray data("%FSLAX36Y36*%%MOMM*%%ADD10C,0.063*%D10*");
    const int columns = int(std::ceil(std::sqrt(count)));
    for (int i = 0; i < count; ++i) {
        data += 'X' + QByteArray::number(i % columns * 100000) + 'Y' +
                QByteArray::number(i / columns * 100000) + "D03*\n";
    }
    return data + "M02*";
}

SceneGeometry load(const QByteArray &source) {
    GerberDocument doc;
    ShapeList shapes;
    auto scene = SceneGeometry::fromShapes({});
    const double parse = timed([&] { doc = parseGerber({source.constData(), std::size_t(source.size())}); });
    const double build = timed([&] { shapes = buildGeometry(doc); });
    const double index = timed([&] { scene = SceneGeometry::fromShapes(shapes); });
    std::shared_ptr<const BVH> centers;
    const double snap = timed([&] { centers = Layer::indexCenters(&doc); });
    check(scene.bounds().has_value(), "empty board");
    std::cout << "ops=" << doc.operations().size() << " ms parse=" << parse << " shapes=" << build
              << " scene+BVH=" << index << " centers=" << snap << std::endl;
    return scene;
}

void compare(const QImage &ref, const QImage &result) {
    check(ref.size() == result.size(), "CPU size mismatch");
    qint64 changed = 0, total = 0, binary = 0, large = 0;
    int peak = 0;
    for (int y = 0; y < ref.height(); ++y) {
        for (int x = 0; x < ref.width(); ++x) {
            const int a = qRed(ref.pixel(x, y)), b = qRed(result.pixel(x, y));
            changed += a != b;
            large += std::abs(a - b) > 1;
            peak = std::max(peak, std::abs(a - b));
            binary += (a >= 128) != (b >= 128);
            total += std::abs(a - b);
        }
    }
    const int n = ref.width() * ref.height();
    std::cout << " CPU vs GL diff=" << changed << '/' << n << " threshold128=" << binary
              << " MAE=" << double(total) / n << " delta>1=" << large
              << " peak=" << peak << std::endl;
}

void frames(QOffscreenSurface &surface, const SceneGeometry &scene) {
    QOpenGLContext context;
    context.setFormat(surface.format());
    check(context.create() && context.makeCurrent(&surface), "context creation");
    QOpenGLFunctions_4_5_Core gl;
    check(gl.initializeOpenGLFunctions(), "requires OpenGL 4.5");
    std::cout << gl.glGetString(GL_RENDERER) << " GL " << gl.glGetString(GL_VERSION) << std::endl;
    const QSize size(1024, 768);
    QOpenGLFramebufferObject fbo(size);
    check(fbo.bind(), "fbo bind");
    OpenGLRenderer gpu;
    check(gpu.initialize(), "renderer init");
    auto cleanup = qScopeGuard([&] { gpu.release(); });
    check(gpu.submit(scene), "submit");
    const auto box = *scene.bounds();
    const auto d = box.max - box.min, center = box.min + d * .5;
    const double fit = std::min(size.width() / d.x, size.height() / d.y);
    RenderParams p{{center.x, center.y}, fit, size};
    p.mask = true;
    p.interactive = true;
    check(gpu.render(scene, p), "reference draw");
    const auto image = fbo.toImage();
    CpuRenderer cpu;
    cpu.submit(scene);
    check(cpu.render(scene, p), "CPU warmup");
    compare(image, cpu.image());
    Samples software;
    for (int i = 0; i < 7; ++i) {
        software.push_back(timed([&] { check(cpu.render(scene, p), "CPU frame"); }));
    }
    std::cout << " CPU fit AA ms p50=" << percentile(software) << std::endl;
    p.mask = false;
    for (double zoom : {2., 6., 20.}) {
        p.pixelsPerUnit = fit * zoom;
        const auto camera = [&](int i) {
            p.cameraCenter = {center.x + std::sin(i * .037) * d.x * .18,
                              center.y + std::cos(i * .042) * d.y * .16};
        };
        const auto draw = [&](int mode) {
            p.cull = mode != 0;
            p.culling = mode == 1 ? Cull::Cpu : mode == 2 ? Cull::Compute : Cull::Auto;
            check(gpu.render(scene, p), "GL draw");
            if (mode == 2) {
                check(gpu.stats().indirect, "compute did not run");
            }
        };
        for (int mode : {1, 2, 3}) {
            for (int i : {0, 1, 2, 12, 13, 14}) {
                camera(i);
                p.reuseVisibility = true;
                draw(mode);
                const auto test = fbo.toImage();
                draw(0);
                check(test == fbo.toImage(), "culled pixels differ from full draw");
            }
        }
        std::cout << " zoom=" << int(zoom) << " exact=18/18";
        for (bool cache : {false, true}) {
            p.reuseVisibility = cache;
            for (int mode = 0; mode < 4; ++mode) {
                if ((cache && !mode) || (!cache && mode == 3)) {
                    continue;
                }
                Samples samples;
                int hits = 0, indirect = 0;
                for (int i = -10; i < 120; ++i) {
                    camera(i);
                    const auto ms = timed([&] { draw(mode); gl.glFinish(); });
                    if (i >= 0) {
                        samples.push_back(ms);
                        hits += gpu.stats().reused;
                        indirect += gpu.stats().indirect;
                    }
                }
                constexpr const char *labels[] = {"full", "BVH", "CS", "auto"};
                std::cout << ' ' << labels[mode] << (cache ? "+cache" : "") << '='
                          << percentile(samples) * 1000 << '/' << percentile(samples, .99) * 1000;
                if (cache) {
                    std::cout << "(reuse=" << hits << ",CS=" << indirect << ')';
                }
            }
        }
        std::cout << " us p50/p99" << std::endl;
    }
    check(gl.glGetError() == GL_NO_ERROR, "GL error");
}

void exports(QOffscreenSurface &surface, const SceneGeometry &scene) {
    QTemporaryFile file(QDir::tempPath() + "/GerbLensBench-XXXXXX");
    check(file.open(), "temporary file");
    const auto path = file.fileName();
    check(file.remove(), "release temporary path");
    auto cleanup = qScopeGuard([&] { QFile::remove(path); });
    const auto read = [&] {
        QFile f(path);
        check(f.open(QIODevice::ReadOnly) && f.size() > 0, "read result");
        return f.readAll();
    };
    ExportOptions options{*scene.bounds()};
    const auto d = options.area.max - options.area.min;
    const auto save = [&](Pack mode, int tile, bool cpu = false) {
        options.readback = mode;
        options.cpu = cpu;
        ExportProgress progress;
        const double duration = timed([&] {
            const auto r = exportImage(scene, options, path, surface, progress, tile);
            check(r.saved && progress.percent == 100, qPrintable(r.error));
        });
        check(progress.usedCpu == cpu && progress.usedPbo == (!cpu && mode == Pack::Pbo), "fallback");
        return duration;
    };
    options.dpi = std::clamp(int(25400 / std::max(d.x, d.y)), 1, 100000);
    check(options.pixelSize().width() <= 4096 && options.pixelSize().height() <= 4096, "large test extent");
    for (auto format : {ImageFormat::Bmp, ImageFormat::Tiff, ImageFormat::Png}) {
        options.format = format;
        for (bool mono : {false, true}) {
            options.monochrome = mono;
            options.invert = options.mirror = mono;
            save(Pack::Direct, 157);
            const auto ref = read();
            save(Pack::Pbo, 157);
            check(read() == ref, "PBO output mismatch");
            save(Pack::Direct, 157, true);
            const auto tiled = read();
            save(Pack::Direct, 4096, true);
            check(read() == tiled, "CPU tile mismatch");
            if (mono) {
                options.antialias = false;
                save(Pack::Direct, 157);
                check(read() == ref, "binary GPU output changed with AA flag");
                save(Pack::Direct, 157, true);
                check(read() == tiled, "binary CPU output changed with AA flag");
                options.antialias = true;
            }
        }
    }
    // The grayscale CPU path uses independent depth storage. Check packed
    // scanlines against it, including MSB order, trailing bits and BMP padding.
    options.format = ImageFormat::Bmp;
    options.antialias = options.monochrome = options.mirror = options.invert = false;
    save(Pack::Direct, 157, true);
    const auto gray = read();
    const auto size = options.pixelSize();
    const int w = size.width(), h = size.height();
    const int srcStride = (w + 3) & ~3, dstStride = ((w + 31) / 32) * 4;
    check(gray.size() == 1078 + srcStride * h, "8-bit BMP length");
    options.monochrome = true;
    for (int flags = 0; flags < 4; ++flags) {
        options.invert = flags & 1;
        options.mirror = flags & 2;
        save(Pack::Direct, 157, true);
        const auto mono = read();
        check(mono.size() == 62 + dstStride * h, "1-bit BMP length");
        for (int y = 0; y < h; ++y) {
            const auto *src = gray.constData() + 1078 + y * srcStride;
            const auto *dst = mono.constData() + 62 + y * dstStride;
            for (int x = 0; x < dstStride * 8; ++x) {
                const bool expected = x < w && ((uchar(src[options.mirror ? w - 1 - x : x]) >= 128) != options.invert);
                check(bool(uchar(dst[x / 8]) & (128 >> (x % 8))) == expected, "packed CPU pixel mismatch");
            }
        }
    }
    options.antialias = true;
    std::cout << " BMP/TIFF/PNG direct=PBO, CPU tiles match, binary AA off, 1-bit BMP matches CPU gray" << std::endl;
    options.monochrome = options.invert = options.mirror = false;
    for (int dpi : {1200, 2400}) {
        options.dpi = dpi;
        const auto size = options.pixelSize();
        if (size.isEmpty() || qint64(size.width()) * size.height() > 100000000) {
            continue;
        }
        for (auto format : {ImageFormat::Bmp, ImageFormat::Png}) {
            options.format = format;
            Samples direct, pbo;
            for (int i = -1; i < 8; ++i) {
                for (int k = 0; k < 2; ++k) {
                    const bool pipe = bool((i + k) & 1);
                    const auto ms = save(pipe ? Pack::Pbo : Pack::Direct, 4096);
                    if (i >= 0) {
                        (pipe ? pbo : direct).push_back(ms);
                    }
                    if (i == -1 && k == 0) {
                        const auto ref = read();
                        save(Pack::Direct, 4096);
                        check(ref == read(), "large readback mismatch");
                    }
                }
            }
            if (dpi == 1200 && format == ImageFormat::Png) {
                const QImage ref(path);
                const double ms = save(Pack::Direct, 4096, true);
                const QImage result(path);
                check(!ref.isNull() && !result.isNull(), "decode CPU/GPU exports");
                std::cout << " CPU 1200 dpi PNG ms single=" << ms;
                compare(ref, result);
            }
            std::cout << ' ' << size.width() << 'x' << size.height() << (format == ImageFormat::Png ? " PNG" : " BMP")
                      << " ms p50 direct=" << percentile(direct) << " PBO=" << percentile(pbo) << std::endl;
        }
    }
}
} // namespace
} // namespace GerbLens

int main(int argc, char **argv) {
    using namespace GerbLens;
    QSurfaceFormat format;
    format.setVersion(4, 5);
    format.setProfile(QSurfaceFormat::CoreProfile);
    QSurfaceFormat::setDefaultFormat(format);
    QGuiApplication app(argc, argv);
    QOffscreenSurface surface;
    surface.setFormat(format);
    surface.create();
    std::cout << std::fixed << std::setprecision(3);
    std::cout << "CPU raster ISA: " << rasterIsaName() << std::endl;
    try {
        check(surface.isValid(), "invalid offscreen surface");
        if (argc > 1) {
            QFile f(app.arguments().at(1));
            check(f.open(QIODevice::ReadOnly), "board path");
            const auto scene = load(f.readAll());
            frames(surface, scene);
            exports(surface, scene);
        }
        else {
            for (int count : {10000, 100000, 1000000}) {
                const auto scene = load(grid(count));
                frames(surface, scene);
            }
            const auto mixed = load("%FSLAX36Y36*%%MOMM*%%ADD10C,2X1*%%ADD11C,0.5*%"
                "D10*X2.0Y2.0D03*D11*G75*X8.0Y5.0D02*G03X8.0Y5.0I-2.0D01*G01*"
                "G36*X0Y0D02*X10.0Y0D01*X0Y10.0D01*X0Y0D01*G37*%LPC*%X5.0Y3.0D03*M02*");
            frames(surface, mixed);
            exports(surface, mixed);
        }
    }
    catch (const std::exception &error) {
        std::cerr << "FAIL " << error.what() << std::endl;
        return 1;
    }
    return 0;
}
