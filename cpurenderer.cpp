#include "cpurenderer.h"
#include "capstyle.h"
#include "renderparams.h"
#include "scenegeometry.h"
#include <QSemaphore>
#include <QtEndian>
#include <array>
#include <type_traits>
#include <bit>
#include "rasterisa.h"
#include <QThreadPool>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <numbers>
#include <vector>

namespace GerbLens {
namespace {
using V = Vector2Dd;
constexpr int side = 64;

// Work in pixel space relative to the full image center. This makes the
// sample locations independent of the size of the current export tile.
struct Transform {
    V origin;
    double scale;
    V map(V p) const {
        return (p - origin) * scale;
    }
};

auto predicate(const RoundRectPOD &r, Transform t) {
    const V center = t.map({r.center[0], r.center[1]});
    const V axis{r.axisX[0], r.axisX[1]};
    const V half{r.halfExtent[0] * t.scale, r.halfExtent[1] * t.scale};
    const double radius = std::max(0., std::min({half.x, half.y, r.radius * t.scale}));
    const V inner = half - V(radius);
    return [=](V p) {
        const V d = p - center;
        const double dx = std::max(0., std::abs(V::Dot(d, axis)) - inner.x);
        const double dy = std::max(0., std::abs(V::Cross(axis, d)) - inner.y);
        return half.x > 0 && half.y > 0 && dx * dx + dy * dy <= radius * radius;
    };
}

auto predicate(const ArcPOD &arc, Transform t) {
    const double start = arc.startAngle + std::min(arc.sweepAngle, 0.);
    const double sweep = std::abs(arc.sweepAngle);
    const V a{std::cos(start), std::sin(start)};
    const V b{std::cos(start + sweep), std::sin(start + sweep)};
    const V center = t.map({arc.center[0], arc.center[1]});
    const auto cap = static_cast<CapStyle>(arc.capStyle);
    const double r = arc.radius * t.scale, h = arc.width * t.scale * .5;
    const double inner = std::max(0., r - h), outer = r + h;
    return [=](V p) {
        const V d = p - center;
        const double d2 = V::LengthSquared(d);
        const double u = V::Cross(a, d), v = V::Cross(d, b);
        const bool full = sweep >= 2 * std::numbers::pi;
        const bool within = sweep > std::numbers::pi ? u >= 0 || v >= 0 : u >= 0 && v >= 0;
        if (full || (sweep > 0 && within)) {
            if (d2 >= inner * inner && d2 <= outer * outer) {
                return true;
            }
        }
        if (full || cap == CapStyle::Flat) {
            return false;
        }
        if (cap == CapStyle::Round) {
            return V::LengthSquared(d - a * r) <= h * h || V::LengthSquared(d - b * r) <= h * h;
        }
        return (u <= 0 && u >= -h && std::abs(V::Dot(d, a) - r) <= h) ||
               (v <= 0 && v >= -h && std::abs(V::Dot(d, b) - r) <= h);
    };
}

auto predicate(const TrianglePOD &tri, Transform t) {
    const V a = t.map(tri.a);
    V b = t.map(tri.b), c = t.map(tri.c);
    if (V::Cross(b - a, c - a) < 0) {
        std::swap(b, c);
    }
    const bool valid = V::Cross(b - a, c - a) > 0;
    return [=](V p) {
        const auto edge = [p](V x, V y) {
            const V d = y - x;
            const double cross = V::Cross(d, p - x);
            return cross > 0 || (cross == 0 && (d.y < 0 || (d.y == 0 && d.x > 0)));
        };
        return valid && edge(a, b) && edge(b, c) && edge(c, a);
    };
}

using BitRows = std::array<quint64, side>;
static_assert(side == 64);
inline void applyMask(quint64 &row, quint64 mask, bool dark) {
    row = dark ? row | mask : row & ~mask;
}
struct SampleSpan {
    int left, right, top, bottom;
    double x0, y0, step;
};
struct SampleTarget {
    BitRows *binary;
    QRgb *blend;
    quint32 *depth;
    int pitch;
    quint32 key;
    void write(int x, int y, int n, const quint64 *hits) const {
        if (binary) {
            applyMask((*binary)[y], hits[0] << x, key & 1u);
        }
        else if (blend) {
            auto *row = blend + y / 4 * pitch + x / 4;
            // Sum 4x4 coverage for 16 pixels in parallel. Each pair fits
            // in a nibble; widen to bytes before the final addition (0..16).
            const auto counts = [](quint64 v) {
                v -= (v >> 1) & 0x5555555555555555ULL;
                return (v & 0x3333333333333333ULL) + ((v >> 2) & 0x3333333333333333ULL);
            };
            constexpr quint64 low = 0x0f0f0f0f0f0f0f0fULL;
            const quint64 a = counts(hits[0]) + counts(hits[1]);
            const quint64 b = counts(hits[2]) + counts(hits[3]);
            const quint64 even = (a & low) + (b & low);
            const quint64 odd = ((a >> 4) & low) + ((b >> 4) & low);
            for (int i = 0; i < n / 4; ++i) {
                auto &dst = row[i];
                const int count = ((i & 1 ? odd : even) >> ((i / 2) * 8)) & 255;
                if (count == 16) {
                    dst = qRgb(255, 255, 255);
                }
                else if (count && qRed(dst) != 255) {
                    const int alpha = (count * 255 + 7) / 16;
                    const auto mix = [alpha](int c) { return alpha + (c * (255 - alpha) + 127) / 255; };
                    dst = qRgb(mix(qRed(dst)), mix(qGreen(dst)), mix(qBlue(dst)));
                }
            }
        }
        else {
            auto *row = depth + y * pitch + x;
            for (quint64 bits = hits[0]; bits; bits &= bits - 1) {
                auto &z = row[std::countr_zero(bits)];
                z = std::max(z, key);
            }
        }
    }
};
#if defined(GERBLENS_X86_SIMD)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#pragma GCC target ("sse2")
namespace sse2 {
constexpr int lanes = 2;
#include "rastersimd.inl"
}
#pragma GCC target ("avx2")
namespace avx2 {
constexpr int lanes = 4;
#include "rastersimd.inl"
}
#pragma GCC target ("avx512f")
namespace avx512 {
constexpr int lanes = 8;
#include "rastersimd.inl"
}
#pragma GCC pop_options
#endif

template<class Shape>
auto selectRaster() {
    using Kernel = void (*)(const Shape &, Transform, SampleSpan, SampleTarget);
    static const Kernel fn = []() -> Kernel {
#if defined(GERBLENS_X86_SIMD)
        switch (rasterIsa()) {
        case RasterIsa::Avx512: return avx512::raster<Shape>;
        case RasterIsa::Avx2: return avx2::raster<Shape>;
        case RasterIsa::Sse2: return sse2::raster<Shape>;
        default: break;
        }
#endif
        return nullptr;
    }();
    return fn;
}
struct Scratch {
    SceneCandidates ids;
    std::vector<quint32> depth;
    std::vector<QRgb> color;
};

QRgb over(QRgb dst, QRgb src, int opacity) {
    const auto mix = [&](int d, int s) { return (d * (100 - opacity) + s * opacity + 50) / 100; };
    return qRgb(mix(qRed(dst), qRed(src)), mix(qGreen(dst), qGreen(src)), mix(qBlue(dst), qBlue(src)));
}

void drawBlock(const SceneGeometry &scene, const RenderParams &p, int left, int top,
               uchar *bits, qsizetype stride, Scratch &s, const std::atomic_bool *cancel) {
    const int factor = p.antialias ? 4 : 1;
    const int w = std::min(side, p.targetSize.width() - left) * factor;
    const int h = std::min(side, p.targetSize.height() - top) * factor;
    const Transform t{{p.cameraCenter.x(), p.cameraCenter.y()}, p.pixelsPerUnit};
    const double x0 = p.pixelOffset.x() - p.targetSize.width() * .5 + left;
    const double y0 = p.pixelOffset.y() + p.targetSize.height() * .5 - top;
    const AABB area{t.origin + V{x0 - 1, y0 - h / factor - 1} / t.scale,
                    t.origin + V{x0 + w / factor + 1, y0 + 1} / t.scale};
    const auto background = p.mask ? qRgb(0, 0, 0) : qRgb(24, 26, 30);
    // Match the GL fast path. Simple dark-only scenes blend per-primitive
    // coverage, whereas ordered scenes resolve after all layers are composed.
    const auto *focus = p.mask ? nullptr : scene.focusedLayer();
    const SceneGeometry *simple = &scene;
    if (!scene.layers.empty()) {
        const auto &l = scene.layers.front();
        simple = scene.layers.size() == 1 && !focus && l.groups.empty() && l.visible && l.opacity &&
            (p.mask || (l.opacity == 100 && l.color == QColor(Qt::white))) ? l.geometry.get() : nullptr;
    }
    const bool blend = factor == 4 && simple && !simple->hasClear && simple->triangles.shapes().empty();
    const int pitch = w / factor;
    s.color.assign(blend ? pitch * (h / factor) : w * h, background);
    const auto leaf = [&](const SceneGeometry &g, QRgb tint, int opacity,
                          const Layer *layer = nullptr, unsigned code = 0) {
        g.query(area, s.ids);
        if (s.ids.roundRects.empty() && s.ids.arcs.empty() && s.ids.triangles.empty()) {
            return;
        }
        if (blend) {
            std::sort(s.ids.roundRects.begin(), s.ids.roundRects.end());
            std::sort(s.ids.arcs.begin(), s.ids.arcs.end());
        }
        else {
            s.depth.assign(w * h, 0);
        }
        const auto batch = [&](const auto &source, const auto &indices) {
            const auto boxes = source.bvh().bounds();
            for (auto i : indices) {
                if (cancel && cancel->load(std::memory_order_relaxed)) {
                    return;
                }
                const auto &shape = source.shapes()[i];
                if (layer && (code || !layer->groups.empty()) && !layer->includes(shape.order, code)) {
                    continue;
                }
                const V lo = t.map(boxes[i].min), hi = t.map(boxes[i].max);
                const auto limit = [factor](double x, int end) {
                    return int(std::clamp(x * factor, 0., double(end)));
                };
                const int xMin = limit(lo.x - x0, w), xMax = limit(hi.x - x0 + 1, w);
                const int yMin = limit(y0 - hi.y, h), yMax = limit(y0 - lo.y + 1, h);
                const quint32 key = ((shape.order + 1) << 1) | (code ? 1u : shape.polarity);
                if (const auto fn = selectRaster<std::remove_cvref_t<decltype(shape)>>()) {
                    SampleSpan box{xMin, xMax, yMin, yMax, x0, y0, 1. / factor};
                    if (blend) {
                        // Coverage blending visits complete 4x4 cells at the edges.
                        box.left &= ~3;
                        box.top &= ~3;
                        box.right = (box.right + 3) & ~3;
                        box.bottom = (box.bottom + 3) & ~3;
                    }
                    fn(shape, t, box, {nullptr, blend ? s.color.data() : nullptr, s.depth.data(), blend ? pitch : w, key});
                    continue;
                }
                const auto test = predicate(shape, t);
                if (blend) {
                    for (int y = yMin / 4; y * 4 < yMax; ++y) {
                        for (int x = xMin / 4; x * 4 < xMax; ++x) {
                            auto &dst = s.color[y * pitch + x];
                            if (qRed(dst) == 255) {
                                continue;
                            }
                            int hits = 0;
                            for (int j = 0; j < 4; ++j) {
                                for (int k = 0; k < 4; ++k) {
                                    hits += test({x0 + x + (k + .5) * .25, y0 - y - (j + .5) * .25});
                                }
                            }
                            if (hits) {
                                const int alpha = (hits * 255 + 7) / 16;
                                const auto mix = [alpha](int c) { return alpha + (c * (255 - alpha) + 127) / 255; };
                                dst = qRgb(mix(qRed(dst)), mix(qGreen(dst)), mix(qBlue(dst)));
                            }
                        }
                    }
                    continue;
                }
                for (int y = yMin; y < yMax; ++y) {
                    const double py = y0 - (y + .5) / factor;
                    for (int x = xMin; x < xMax; ++x) {
                        auto &z = s.depth[y * w + x];
                        if (key > z && test({x0 + (x + .5) / factor, py})) {
                            z = key;
                        }
                    }
                }
            }
        };
        batch(g.roundRects, s.ids.roundRects);
        batch(g.arcs, s.ids.arcs);
        batch(g.triangles, s.ids.triangles);
        if (blend) {
            return;
        }
        for (int i = 0; i < w * h; ++i) {
            if (s.depth[i] & 1u) {
                s.color[i] = p.mask ? qRgb(255, 255, 255) : over(s.color[i], tint, opacity);
            }
        }
    };
    if (scene.layers.empty()) {
        leaf(scene, qRgb(255, 255, 255), 100);
    }
    for (const auto &layer : scene.layers) {
        if (cancel && cancel->load(std::memory_order_relaxed)) {
            return;
        }
        if (layer.visible && layer.opacity > 0) {
            leaf(*layer.geometry, layer.color.rgb(), focus ? layer.dimOpacity() : layer.opacity, &layer);
        }
    }
    if (focus) {
        leaf(*focus->geometry, Layer::accent, 100, focus, focus->focusCode);
    }
    const int step = blend ? 1 : factor;
    const int samples = step * step;
    for (int y = 0; y < h / factor; ++y) {
        auto *row = bits + (top + y) * stride;
        for (int x = 0; x < pitch; ++x) {
            int red = (samples - 1) / 2, green = red, blue = red;
            for (int j = 0; j < step; ++j) {
                for (int k = 0; k < step; ++k) {
                    const auto c = s.color[(y * step + j) * pitch * step + x * step + k];
                    red += qRed(c);
                    green += qGreen(c);
                    blue += qBlue(c);
                }
            }
            if (p.mask) {
                row[left + x] = red / samples;
            }
            else {
                reinterpret_cast<QRgb *>(row)[left + x] = qRgb(red / samples, green / samples, blue / samples);
            }
        }
    }
}
// Local bit i denotes the sample at x + i. No per-pixel color or depth buffer.
struct BitOp {
    quint32 key;
    enum Kind { Rect, Arc, Triangle } kind;
    size_t index;
};
struct BitScratch {
    SceneCandidates ids;
    std::vector<BitOp> ops;
};
void drawMonoBlock(const SceneGeometry &scene, const RenderParams &p, int left, int top,
                   bool mirror, bool invert, uchar *dst, int stride, BitScratch &s,
                   const std::atomic_bool &cancel) {
    const int width = p.targetSize.width();
    const int w = std::min(side, width - left), h = std::min(side, p.targetSize.height() - top);
    const Transform t{{p.cameraCenter.x(), p.cameraCenter.y()}, p.pixelsPerUnit};
    const double x0 = p.pixelOffset.x() - width * .5 + (mirror ? width - left - w : left);
    const double y0 = p.pixelOffset.y() + p.targetSize.height() * .5 - top;
    const AABB area{t.origin + V{x0 - 1, y0 - h - 1} / t.scale,
                    t.origin + V{x0 + w + 1, y0 + 1} / t.scale};
    BitRows merged{};
    const auto leaf = [&](const SceneGeometry &g, const Layer *layer) {
        g.query(area, s.ids);
        if (s.ids.roundRects.empty() && s.ids.arcs.empty() && s.ids.triangles.empty()) {
            return;
        }
        // A clear operation only affects earlier marks on this layer.
        BitRows local;
        if (g.hasClear) {
            local.fill(0);
        }
        auto &rows = g.hasClear ? local : merged;
        const auto paint = [&](const auto &batch, size_t i) {
            const auto &shape = batch.shapes()[i];
            const auto &bounds = batch.bvh().bounds()[i];
            const V lo = t.map(bounds.min), hi = t.map(bounds.max);
            const auto clip = [](double x, int n) { return int(std::clamp(x, 0., double(n))); };
            const int l = clip(lo.x - x0, w), r = clip(hi.x - x0 + 1, w);
            const int a = clip(y0 - hi.y, h), b = clip(y0 - lo.y + 1, h);
            if (l >= r || a >= b) {
                return;
            }
            if (const auto fn = selectRaster<std::remove_cvref_t<decltype(shape)>>()) {
                fn(shape, t, {l, r, a, b, x0, y0, 1.}, {&rows, nullptr, nullptr, 0, shape.polarity});
                return;
            }
            const auto test = predicate(shape, t);
            for (int y = a; y < b; ++y) {
                quint64 mask = 0;
                const double py = y0 - (y + .5);
                for (int x = l; x < r; ++x) {
                    mask |= quint64(test({x0 + (x + .5), py})) << x;
                }
                applyMask(rows[y], mask, shape.polarity);
            }
        };
        s.ops.clear();
        const auto collect = [&](const auto &batch, const auto &ids, BitOp::Kind kind) {
            for (auto i : ids) {
                if (cancel.load(std::memory_order_relaxed)) {
                    return;
                }
                const auto &shape = batch.shapes()[i];
                if (layer && !layer->groups.empty() && !layer->includes(shape.order, 0)) {
                    continue;
                }
                if (g.hasClear) {
                    s.ops.push_back({((shape.order + 1) << 1) | shape.polarity, kind, i});
                }
                else {
                    paint(batch, i);
                }
            }
        };
        collect(g.roundRects, s.ids.roundRects, BitOp::Rect);
        collect(g.arcs, s.ids.arcs, BitOp::Arc);
        collect(g.triangles, s.ids.triangles, BitOp::Triangle);
        if (g.hasClear) {
            std::sort(s.ops.begin(), s.ops.end(), [](const auto &a, const auto &b) { return a.key < b.key; });
            for (const auto &op : s.ops) {
                if (cancel.load(std::memory_order_relaxed)) {
                    return;
                }
                switch (op.kind) {
                case BitOp::Rect: paint(g.roundRects, op.index); break;
                case BitOp::Arc: paint(g.arcs, op.index); break;
                case BitOp::Triangle: paint(g.triangles, op.index); break;
                }
            }
            for (int y = 0; y < h; ++y) {
                merged[y] |= local[y];
            }
        }
    };
    if (scene.layers.empty()) {
        leaf(scene, nullptr);
    }
    for (const auto &layer : scene.layers) {
        if (layer.visible && layer.opacity > 0) {
            leaf(*layer.geometry, &layer);
        }
    }
    const quint64 valid = ~quint64(0) >> (64 - w);
    for (int y = 0; y < h; ++y) {
        auto *out = dst + (top + y) * stride + left / 8;
        quint64 v = (invert ? merged[y] : ~merged[y]) & valid;
        if (mirror) {
            v = qToBigEndian<quint64>(v << (64 - w));
        }
        else {
            // The first sample in each byte is the most significant bit on disk.
            v = ((v & 0x5555555555555555ULL) << 1) | ((v >> 1) & 0x5555555555555555ULL);
            v = ((v & 0x3333333333333333ULL) << 2) | ((v >> 2) & 0x3333333333333333ULL);
            v = ((v & 0x0f0f0f0f0f0f0f0fULL) << 4) | ((v >> 4) & 0x0f0f0f0f0f0f0f0fULL);
            v = qToLittleEndian<quint64>(v);
        }
        const int bytes = std::min(8, stride - left / 8);
        if (bytes == 8) {
            std::memcpy(out, &v, 8);
        }
        else {
            std::memcpy(out, &v, bytes);
        }
    }
}
QThreadPool &rasterPool() {
    static QThreadPool pool;
    return pool;
}
template<class Storage, class Draw>
bool runBlocks(int blocks, int step, const std::atomic_bool *cancel, Draw draw);
} // namespace

bool CpuRenderer::renderTile(const SceneGeometry &scene, const RenderParams &p, const std::atomic_bool *cancel) {
    if (&scene != submitted || p.targetSize.isEmpty() || !(p.pixelsPerUnit > 0) || !std::isfinite(p.pixelsPerUnit)) {
        return false;
    }
    const auto format = p.mask ? QImage::Format_Grayscale8 : QImage::Format_RGB32;
    if (output.size() != p.targetSize || output.format() != format) {
        output = QImage(p.targetSize, format);
    }
    if (output.isNull()) {
        return false;
    }
    auto *bits = output.bits();
    const auto stride = output.bytesPerLine();
    const int cols = (output.width() + side - 1) / side;
    const int blocks = cols * ((output.height() + side - 1) / side);
    return runBlocks<Scratch>(blocks, 1, cancel, [&](int id, Scratch &scratch) {
        drawBlock(scene, p, (id % cols) * side, (id / cols) * side, bits, stride, scratch, cancel);
    });
}
bool CpuRenderer::renderMonoBand(const SceneGeometry &scene, const RenderParams &p,
                                 bool mirror, bool invert, QByteArray &band, const std::atomic_bool &cancel,
                                 int rowBytes) {
    if (p.targetSize.isEmpty() || p.antialias || !p.mask || !(p.pixelsPerUnit > 0) || !std::isfinite(p.pixelsPerUnit)) {
        return false;
    }
    const int width = p.targetSize.width(), height = p.targetSize.height();
    const int cols = (width - 1) / side + 1;
    const int stride = rowBytes ? rowBytes : cols * 8;
    if (stride < (width - 1) / 8 + 1 || stride > cols * 8 || qint64(stride) * height > INT_MAX) {
        return false;
    }
    const int blocks = cols * ((height - 1) / side + 1);
    band.resize(qsizetype(stride) * p.targetSize.height());
    auto *dst = reinterpret_cast<uchar *>(band.data());
    return runBlocks<BitScratch>(blocks, 4, &cancel, [&](int id, BitScratch &scratch) {
        drawMonoBlock(scene, p, (id % cols) * side, (id / cols) * side, mirror, invert, dst, stride, scratch, cancel);
    });
}
namespace {
template<class Storage, class Draw>
bool runBlocks(int blocks, int step, const std::atomic_bool *cancel, Draw draw) {
    std::atomic_int cursor = 0;
    std::atomic_bool failed = false;
    auto work = [&] {
        try {
            Storage scratch;
            while (!failed && !(cancel && cancel->load())) {
                const int id = cursor.fetch_add(step, std::memory_order_relaxed);
                if (id >= blocks) {
                    break;
                }
                for (int i = id; i < std::min(id + step, blocks); ++i) {
                    draw(i, scratch);
                }
            }
        }
        catch (...) {
            failed = true;
        }
    };
    auto &pool = rasterPool();
    // The last release can still be returning when acquire wakes up.
    auto done = std::make_shared<QSemaphore>();
    const int workers = std::clamp(pool.maxThreadCount(), 1, std::min((blocks + step - 1) / step, 24));
    int started = 0;
    try {
        for (; started < workers - 1; ++started) {
            pool.start([&, done] {
                work();
                done->release();
            });
        }
    }
    catch (...) {
        failed = true;
    }
    work();
    done->acquire(started);
    return !failed && !(cancel && cancel->load());
}
} // namespace
} // namespace GerbLens
