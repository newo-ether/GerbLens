#include "imageexport.h"
#include "cpurenderer.h"
#include "rasterisa.h"
#include <QtEndian>
#include <cstring>
#include "openglrenderer.h"
#include "pngwriter.h"

#include <QDataStream>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QSaveFile>
#include <QScopeGuard>
#include <algorithm>
#include <cmath>
#include <exception>

namespace GerbLens {

QSize ExportOptions::pixelSize() const {
    if (dpi < 1 || dpi > 100000) {
        return {};
    }
    const auto extent = area.max - area.min;
    const auto pixels = [this](double mm) {
        const double n = std::ceil(mm * (dpi / 25.4));
        return n >= 1 && n <= 1000000 ? static_cast<int>(n) : 0;
    };
    return {pixels(extent.x), pixels(extent.y)};
}

namespace {
struct RasterLayout {
    int stride;
    int header = 0;
    int rowsPerStrip = 0;
    int strips = 0;
    static constexpr int ifdEnd = 8 + 2 + 12 * 12 + 4;

    RasterLayout(QSize size, const ExportOptions &o) {
        stride = o.monochrome ? (size.width() + 7) / 8 : size.width() * (o.transparent ? 2 : 1);
        if (o.format == ImageFormat::Bmp) {
            stride = (stride + 3) & ~3;
            header = 54 + 4 * (o.monochrome ? 2 : 256);
        }
        else if (o.format == ImageFormat::Tiff) {
            rowsPerStrip = std::clamp(65536 / stride, 1, size.height());
            strips = (size.height() + rowsPerStrip - 1) / rowsPerStrip;
            header = ifdEnd + 8 + (strips > 1 ? 8 * strips : 0);
        }
    }
};

// GPU readback is R8. Extract the high bits and put the leftmost pixel
// in the MSB of its byte, including when reading from the opposite end.
using PackFn = int (*)(uchar *, const uchar *, int, bool, bool);
#if defined(GERBLENS_X86_SIMD)
template<class Word>
inline void storeMask(uchar *dst, Word bits, bool mirror, bool invert) {
    if (!invert) {
        bits = ~bits;
    }
    if (mirror) {
        qToBigEndian<Word>(bits, dst);
    }
    else {
        constexpr Word a = Word(0x5555555555555555ULL), b = Word(0x3333333333333333ULL);
        constexpr Word c = Word(0x0f0f0f0f0f0f0f0fULL);
        bits = ((bits & a) << 1) | ((bits >> 1) & a);
        bits = ((bits & b) << 2) | ((bits >> 2) & b);
        bits = ((bits & c) << 4) | ((bits >> 4) & c);
        qToLittleEndian<Word>(bits, dst);
    }
}
__attribute__((target("sse2")))
int pack16(uchar *dst, const uchar *src, int width, bool mirror, bool invert) {
    int x = 0;
    for (; x + 16 <= width; x += 16) {
        const auto *p = src + (mirror ? width - x - 16 : x);
        const auto v = _mm_loadu_si128(reinterpret_cast<const __m128i *>(p));
        storeMask(dst + x / 8, quint16(_mm_movemask_epi8(v)), mirror, invert);
    }
    return x;
}
__attribute__((target("avx2")))
int pack32(uchar *dst, const uchar *src, int width, bool mirror, bool invert) {
    int x = 0;
    for (; x + 32 <= width; x += 32) {
        const auto *p = src + (mirror ? width - x - 32 : x);
        const auto v = _mm256_loadu_si256(reinterpret_cast<const __m256i *>(p));
        storeMask(dst + x / 8, quint32(_mm256_movemask_epi8(v)), mirror, invert);
    }
    return x;
}
__attribute__((target("avx512f,avx512bw")))
int pack64(uchar *dst, const uchar *src, int width, bool mirror, bool invert) {
    int x = 0;
    for (; x + 64 <= width; x += 64) {
        const auto *p = src + (mirror ? width - x - 64 : x);
        storeMask(dst + x / 8, quint64(_mm512_movepi8_mask(_mm512_loadu_si512(p))), mirror, invert);
    }
    return x;
}
#endif
PackFn selectPack() {
#if defined(GERBLENS_X86_SIMD)
    switch (rasterIsa()) {
    case RasterIsa::Avx512: return __builtin_cpu_supports("avx512bw") ? pack64 : pack32;
    case RasterIsa::Avx2: return pack32;
    case RasterIsa::Sse2: return pack16;
    default: break;
    }
#endif
    return nullptr;
}

class RasterWriter {
public:
    RasterWriter(QIODevice &file, QSize size, const ExportOptions &options):
        file(file),
        size(size),
        o(options),
        layout(size, options),
        png(file),
        row(layout.stride + (o.format == ImageFormat::Png), '\0') {}

    bool begin() {
        if (o.format == ImageFormat::Png) {
            return png.begin(size, o.dpi, o.transparent, o.monochrome);
        }
        QDataStream out(&file);
        out.setByteOrder(QDataStream::LittleEndian);
        const quint32 bytes = quint64(layout.stride) * size.height();
        const quint16 bits = o.monochrome ? 1 : 8;
        if (o.format == ImageFormat::Bmp) {
            const quint32 ppm = qRound(o.dpi / 0.0254);
            const quint32 colors = 1u << bits;
            out << quint16(0x4d42) << quint32(layout.header + bytes) << quint32(0) << quint32(layout.header);
            out << quint32(40) << qint32(size.width()) << qint32(-size.height()) << quint16(1) << bits
                << quint32(0) << bytes << ppm << ppm << colors << quint32(0);
            for (quint32 i = 0; i < colors; ++i) {
                out << quint32((i * 255 / (colors - 1)) * 0x010101u);
            }
        }
        else {
            // Classic TIFF. One strip fits inline; otherwise write two LONG arrays after the DPI.
            const quint32 count = layout.strips;
            const quint32 offsetTable = RasterLayout::ifdEnd + 8;
            const auto tag = [&](quint16 id, quint16 type, quint32 value, quint32 n = 1) {
                out << id << type << n << value;
            };
            out << quint16(0x4949) << quint16(42) << quint32(8) << quint16(12);
            tag(256, 4, size.width());
            tag(257, 4, size.height());
            tag(258, 3, bits);
            tag(259, 3, 1);
            tag(262, 3, 1); // BlackIsZero
            tag(273, 4, count == 1 ? layout.header : offsetTable, count);
            tag(277, 3, 1);
            tag(278, 4, layout.rowsPerStrip);
            tag(279, 4, count == 1 ? bytes : offsetTable + 4 * count, count);
            tag(282, 5, RasterLayout::ifdEnd);
            tag(283, 5, RasterLayout::ifdEnd);
            tag(296, 3, 2);
            out << quint32(0) << quint32(o.dpi) << quint32(1);
            if (count > 1) {
                const quint32 step = layout.rowsPerStrip * layout.stride;
                for (quint32 i = 0; i < count; ++i) {
                    out << quint32(layout.header + i * step);
                }
                for (quint32 i = 0; i < count; ++i) {
                    out << quint32(std::min(step, bytes - i * step));
                }
            }
        }
        return out.status() == QDataStream::Ok && file.pos() == layout.header;
    }

    int rowBytes() const { return layout.stride; }

    bool writePacked(const QByteArray &band, const std::atomic_bool &cancel) {
        if (o.format != ImageFormat::Png) {
            return file.write(band) == band.size();
        }
        for (qsizetype offset = 0; offset < band.size(); offset += layout.stride) {
            std::memcpy(row.data() + 1, band.constData() + offset, layout.stride);
            if (cancel || !png.writeRow(row)) {
                return false;
            }
        }
        return true;
    }

    bool writeRow(const uchar *coverage) {
        const bool isPng = o.format == ImageFormat::Png;
        auto *dst = reinterpret_cast<uchar *>(row.data()) + isPng;
        const int width = size.width();
        const uchar flip = o.invert ? 0 : 255;
        if (o.monochrome) {
            static const auto pack = selectPack();
            const int done = pack ? pack(dst, coverage, width, o.mirror, o.invert) : 0;
            std::fill(dst + done / 8, dst + layout.stride, 0);
            for (int x = done; x < width; ++x) {
                const uchar gray = coverage[o.mirror ? width - 1 - x : x] ^ flip;
                dst[x >> 3] |= (gray >> 7) << (7 - (x & 7));
            }
        }
        else if (o.transparent) {
            for (int x = 0; x < width; ++x) {
                dst[2 * x] = o.invert ? 255 : 0;
                dst[2 * x + 1] = coverage[o.mirror ? width - 1 - x : x];
            }
        }
        else if (o.mirror) {
            for (int x = 0; x < width; ++x) {
                dst[x] = coverage[width - 1 - x] ^ flip;
            }
        }
        else {
            for (int x = 0; x < width; ++x) {
                dst[x] = coverage[x] ^ flip;
            }
        }
        return isPng ? png.writeRow(row) : file.write(row) == row.size();
    }

    bool finish() {
        return o.format == ImageFormat::Png ? png.finish() :
            file.pos() == layout.header + qint64(layout.stride) * size.height();
    }

private:
    QIODevice &file;
    QSize size;
    ExportOptions o;
    RasterLayout layout;
    PngWriter png;
    QByteArray row;
};
} // namespace

QString ExportOptions::validationError() const {
    const auto size = pixelSize();
    if (size.isEmpty()) {
        return "Invalid size. Max 1,000,000 px per side.";
    }
    if (transparent && (format != ImageFormat::Png || monochrome)) {
        return "Transparency requires 8-bit PNG.";
    }
    const RasterLayout layout(size, *this);
    if (format != ImageFormat::Png && quint64(layout.stride) * size.height() + layout.header > 0xffffffffULL) {
        return "Exceeds 4 GiB. Use PNG or reduce DPI.";
    }
    return {};
}

static ExportResult renderBands(const SceneGeometry &scene, const ExportOptions &options,
                                QSize size, int tileSize, RasterWriter &writer,
                                ExportProgress &progress) {
    QOpenGLFunctions_4_5_Core gl;
    OpenGLRenderer renderer;
    if (!gl.initializeOpenGLFunctions() || !renderer.initialize()) {
        return {false, "Could not initialize the OpenGL 4.5 renderer."};
    }
    const auto release = qScopeGuard([&] { renderer.release(); });
    if (!renderer.submit(scene)) {
        return {false, "Could not upload the board geometry."};
    }

    const int width = size.width();
    const int height = size.height();
    constexpr int bandBudget = 64 * 1024 * 1024;
    const int tileWidth = std::min(width, tileSize);
    const int maxRows = std::min({height, tileSize, bandBudget / width});
    using Readback = ExportOptions::Readback;
    bool pipeline = options.readback == Readback::Pbo ||
        (options.readback == Readback::Auto && (width > tileWidth || height > maxRows) && width * maxRows >= 262144);
    // A 4096-row band would serialize a 1200 dpi board into a single wait.
    // Keep transfers short enough to overlap several bands with encoding.
    const int bandHeight = pipeline ? std::min(maxRows, 1024) : maxRows;
    QOpenGLFramebufferObjectFormat format;
    format.setSamples(0);
    format.setInternalTextureFormat(GL_R8);
    QOpenGLFramebufferObject fbo(tileWidth, bandHeight, format);
    if (!fbo.isValid() || !fbo.bind()) {
        return {false, "Could not allocate the export framebuffer."};
    }
    // Two full-width pack buffers. Enqueue N+1 before mapping N, so encoding
    // can run while the GPU renders and transfers the next band.
    const int bytes = width * bandHeight;
    GLuint pbo[2]{};
    GLsync fences[2]{};
    const auto clean = qScopeGuard([&] {
        gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        for (auto fence : fences) {
            if (fence) {
                gl.glDeleteSync(fence);
            }
        }
        gl.glDeleteBuffers(2, pbo);
        gl.glPixelStorei(GL_PACK_ROW_LENGTH, 0);
        gl.glPixelStorei(GL_PACK_ALIGNMENT, 4);
    });
    if (pipeline) {
        gl.glCreateBuffers(2, pbo);
        for (auto id : pbo) {
            gl.glNamedBufferData(id, bytes, nullptr, GL_STREAM_READ);
        }
        if (gl.glGetError() != GL_NO_ERROR) {
            if (options.readback == Readback::Pbo) {
                return {false, "Cannot allocate pixel pack buffers."};
            }
            pipeline = false;
        }
    }
    progress.usedPbo = pipeline;
    QByteArray band(pipeline ? 0 : bytes, Qt::Uninitialized);
    auto *data = reinterpret_cast<uchar *>(band.data());
    gl.glPixelStorei(GL_PACK_ALIGNMENT, 1);
    gl.glPixelStorei(GL_PACK_ROW_LENGTH, width);
    const auto center = options.area.min + (options.area.max - options.area.min) * 0.5;
    RenderParams params{{center.x, center.y}, options.dpi / 25.4, {}};
    params.mask = true;
    params.antialias = options.antialias && !options.monochrome;

    const auto consume = [&](int y, int slot) -> ExportResult {
        const int h = std::min(height - y, bandHeight);
        const uchar *src = data;
        if (pipeline) {
            GLenum wait;
            do {
                if (progress.cancel.load()) {
                    return {};
                }
                wait = gl.glClientWaitSync(fences[slot], GL_SYNC_FLUSH_COMMANDS_BIT, 2000000);
            } while (wait == GL_TIMEOUT_EXPIRED);
            gl.glDeleteSync(fences[slot]);
            fences[slot] = nullptr;
            if (wait == GL_WAIT_FAILED) {
                return {false, "GPU transfer failed."};
            }
            src = static_cast<const uchar *>(gl.glMapNamedBufferRange(pbo[slot], 0, width * h, GL_MAP_READ_BIT));
            if (!src) {
                return {false, "Cannot map export buffer."};
            }
        }
        ExportResult result{true, {}};
        for (int row = 0; row < h; ++row) {
            if (progress.cancel.load()) {
                result = {};
                break;
            }
            if (!writer.writeRow(src + (h - 1 - row) * width)) {
                result = {false, "Could not encode an image scanline."};
                break;
            }
            progress.percent.store((y + row + 1) * 99 / height);
        }
        if (pipeline && !gl.glUnmapNamedBuffer(pbo[slot])) {
            return {false, "Invalid export buffer contents."};
        }
        return result;
    };
    int slot = 0;
    for (int y = 0; y < height; y += bandHeight) {
        const int h = std::min(height - y, bandHeight);
        gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, pipeline ? pbo[slot] : 0);
        for (int x = 0; x < width; x += tileWidth) {
            if (progress.cancel.load()) {
                return {};
            }
            const int w = std::min(width - x, tileWidth);
            params.targetSize = {w, h};
            params.pixelOffset = {x + (w - width) * 0.5, (height - h) * 0.5 - y};
            if (!renderer.render(scene, params)) {
                return {false, "Failed to draw an export tile."};
            }
            // The pack stride places this tile directly in the bottom-up band.
            void *target = pipeline ? reinterpret_cast<void *>(quintptr(x)) : data + x;
            gl.glReadPixels(0, 0, w, h, GL_RED, GL_UNSIGNED_BYTE, target);
            if (gl.glGetError() != GL_NO_ERROR) {
                return {false, "Failed to read the export framebuffer."};
            }
        }
        if (pipeline) {
            fences[slot] = gl.glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
            if (!fences[slot]) {
                return {false, "Could not fence export transfer."};
            }
            gl.glFlush();
            slot ^= 1;
            if (y == 0) {
                continue;
            }
        }
        const auto done = consume(pipeline ? y - bandHeight : y, slot);
        if (!done.saved) {
            return done;
        }
    }
    return pipeline ? consume((height - 1) / bandHeight * bandHeight, slot ^ 1) : ExportResult{true, {}};
}

static ExportResult renderCpuBands(const SceneGeometry &scene, const ExportOptions &o, QSize size,
                                   int tile, RasterWriter &writer, ExportProgress &progress) {
    progress.usedCpu = true;
    const auto center = o.area.min + (o.area.max - o.area.min) * 0.5;
    RenderParams p{{center.x, center.y}, o.dpi / 25.4, {}};
    p.mask = true;
    p.antialias = o.antialias && !o.monochrome;
    const int width = size.width(), height = size.height();
    const int rows = std::min({height, tile, 512, 64 * 1024 * 1024 / width});
    if (o.monochrome) {
        QByteArray packed;
        for (int y = 0; y < height; y += rows) {
            const int h = std::min(rows, height - y);
            p.targetSize = {width, h};
            p.pixelOffset = {0, (height - h) * .5 - y};
            if (progress.cancel) {
                return {};
            }
            if (!CpuRenderer::renderMonoBand(scene, p, o.mirror, o.invert, packed, progress.cancel, writer.rowBytes())) {
                return progress.cancel ? ExportResult{} : ExportResult{false, "CPU bit rasterization failed."};
            }
            if (progress.cancel || !writer.writePacked(packed, progress.cancel)) {
                return progress.cancel ? ExportResult{} : ExportResult{false, "Could not encode a binary band."};
            }
            progress.percent = (y + h) * 99 / height;
        }
        return {true, {}};
    }
    CpuRenderer renderer;
    renderer.submit(scene);
    QByteArray band(rows * width, Qt::Uninitialized);
    for (int y = 0; y < height; y += rows) {
        const int h = std::min(rows, height - y);
        for (int x = 0; x < width; x += tile) {
            const int w = std::min(width - x, tile);
            p.targetSize = {w, h};
            p.pixelOffset = {x + (w - width) * 0.5, (height - h) * 0.5 - y};
            if (progress.cancel) {
                return {};
            }
            if (!renderer.renderTile(scene, p, &progress.cancel)) {
                return progress.cancel ? ExportResult{} : ExportResult{false, "CPU rendering failed."};
            }
            for (int i = 0; i < h; ++i) {
                std::memcpy(band.data() + i * width + x, renderer.image().constScanLine(i), w);
            }
        }
        for (int i = 0; i < h; ++i) {
            if (progress.cancel) {
                return {};
            }
            if (!writer.writeRow(reinterpret_cast<const uchar *>(band.constData()) + i * width)) {
                return {false, "Could not encode an image scanline."};
            }
            progress.percent = (y + i + 1) * 99 / height;
        }
    }
    return {true, {}};
}

ExportResult exportImage(const SceneGeometry &scene, const ExportOptions &options,
                       const QString &path, QOffscreenSurface &surface,
                       ExportProgress &progress, int tileSize) {
    try {
        const auto size = options.pixelSize();
        if (const auto error = options.validationError(); !error.isEmpty()) {
            return {false, error};
        }
        if (tileSize < 1 || tileSize > 4096 || !scene.bounds()) {
            return {false, "Invalid export size or empty board."};
        }
        if (progress.cancel.load()) {
            return {};
        }
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly)) {
            return {false, file.errorString()};
        }
        RasterWriter writer(file, size, options);
        if (!writer.begin()) {
            return {false, "Could not start image encoding."};
        }
        progress.usedPbo = progress.usedCpu = false;
        const auto render = [&]() -> ExportResult {
            if (!options.cpu && surface.isValid() && QOpenGLContext::supportsThreadedOpenGL()) {
                QOpenGLContext context;
                context.setFormat(QSurfaceFormat::defaultFormat());
                if (context.create() && context.makeCurrent(&surface)) {
                    const auto done = qScopeGuard([&] { context.doneCurrent(); });
                    QOpenGLFunctions_4_5_Core probe;
                    if (probe.initializeOpenGLFunctions()) {
                        return renderBands(scene, options, size, tileSize, writer, progress);
                    }
                }
            }
            return renderCpuBands(scene, options, size, tileSize, writer, progress);
        };
        auto result = render();
        if (file.error() != QFileDevice::NoError) {
            return {false, file.errorString()};
        }
        if (!result.saved) {
            return result;
        }
        if (!writer.finish()) {
            return {false, "Could not finish image encoding."};
        }
        if (progress.cancel.load()) {
            return {};
        }
        if (!file.commit()) {
            return {false, file.errorString()};
        }
        progress.percent.store(100);
        return {true, {}};
    }
    catch (const std::exception &error) {
        return {false, QString::fromUtf8(error.what())};
    }
}

} // namespace GerbLens
