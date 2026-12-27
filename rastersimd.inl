// Included once per x86 target in cpurenderer.cpp. Only scalar values cross the ISA boundary.
// Keep the arithmetic in the same order as predicate(), including the half-open triangle rule.
using D = double __attribute__((vector_size(lanes * sizeof(double))));
using M = decltype(D{} == D{});
inline D splat(double v) {
    return D{} + v;
}
inline D absolute(D x) {
    return __builtin_bit_cast(D, __builtin_bit_cast(M, x) & 0x7fffffffffffffffLL);
}
template<class Vec>
inline D positive(Vec x) {
    if constexpr (lanes == 8) {
        return _mm512_max_pd(x, Vec{});
    }
    else if constexpr (lanes == 4) {
        return _mm256_max_pd(x, Vec{});
    }
    else {
        return _mm_max_pd(x, Vec{});
    }
}
template<class Mask>
inline unsigned maskOf(Mask mask) {
    if constexpr (lanes == 8) {
        return unsigned(_mm512_cmpneq_epi64_mask(__builtin_bit_cast(__m512i, mask), _mm512_setzero_si512()));
    }
    else if constexpr (lanes == 4) {
        return unsigned(_mm256_movemask_pd(__builtin_bit_cast(__m256d, mask)));
    }
    else {
        return unsigned(_mm_movemask_pd(__builtin_bit_cast(__m128d, mask)));
    }
}
inline unsigned maskOf(unsigned mask) { return mask; }
// Keep the final comparison in a k-register on AVX-512.
template<class Vec>
inline unsigned insideRadius(Vec d2, double r2) {
    if constexpr (lanes == 8) {
        return _mm512_cmp_pd_mask(d2, Vec{} + r2, _CMP_LE_OQ);
    }
    else {
        return maskOf(d2 <= r2);
    }
}
inline auto vectorTest(const RoundRectPOD &r, Transform t) {
    const V center = t.map({r.center[0], r.center[1]});
    const V half{r.halfExtent[0] * t.scale, r.halfExtent[1] * t.scale};
    const double radius = std::max(0., std::min({half.x, half.y, r.radius * t.scale}));
    const V inner = half - V(radius), axis{r.axisX[0], r.axisX[1]};
    return [=](D px, double py) -> unsigned {
        const D x = px - center.x;
        const double y = py - center.y;
        const D u = positive(absolute(x * axis.x + y * axis.y) - inner.x);
        const D v = positive(absolute(x * axis.y - y * axis.x) - inner.y);
        return half.x > 0 && half.y > 0 ? insideRadius(u * u + v * v, radius * radius) : 0u;
    };
}
inline auto vectorTest(const TrianglePOD &tri, Transform t) {
    const V a = t.map(tri.a);
    V b = t.map(tri.b), c = t.map(tri.c);
    if (V::Cross(b - a, c - a) < 0) {
        std::swap(b, c);
    }
    const bool valid = V::Cross(b - a, c - a) > 0;
    return [=](D px, double py) -> M {
        const auto edge = [=](V p, V q) {
            const V d = q - p;
            const D cross = d.x * (py - p.y) - d.y * (px - p.x);
            return d.y < 0 || (d.y == 0 && d.x > 0) ? cross >= 0. : cross > 0.;
        };
        return valid ? edge(a, b) & edge(b, c) & edge(c, a) : M{};
    };
}
inline auto vectorTest(const ArcPOD &arc, Transform t) {
    const double start = arc.startAngle + std::min(arc.sweepAngle, 0.);
    const double sweep = std::abs(arc.sweepAngle);
    const V a{std::cos(start), std::sin(start)}, b{std::cos(start + sweep), std::sin(start + sweep)};
    const V center = t.map({arc.center[0], arc.center[1]});
    const auto cap = static_cast<CapStyle>(arc.capStyle);
    const double r = arc.radius * t.scale, h = arc.width * t.scale * .5;
    const double inner = std::max(0., r - h), outer = r + h;
    return [=](D px, double py) -> M {
        const D x = px - center.x;
        const double y = py - center.y;
        const D d2 = x * x + y * y;
        const M ring = (d2 >= inner * inner) & (d2 <= outer * outer);
        if (sweep >= 2 * std::numbers::pi) {
            return ring;
        }
        const D u = a.x * y - a.y * x, v = x * b.y - y * b.x;
        const M within = sweep > std::numbers::pi ? (u >= 0.) | (v >= 0.) : (u >= 0.) & (v >= 0.);
        const M body = sweep > 0 ? ring & within : M{};
        if (cap == CapStyle::Flat) {
            return body;
        }
        if (cap == CapStyle::Round) {
            const D ax = x - a.x * r, bx = x - b.x * r;
            const double ay = y - a.y * r, by = y - b.y * r;
            return body | (ax * ax + ay * ay <= h * h) | (bx * bx + by * by <= h * h);
        }
        return body | ((u <= 0.) & (u >= -h) & (absolute(x * a.x + y * a.y - r) <= h))
                    | ((v <= 0.) & (v >= -h) & (absolute(x * b.x + y * b.y - r) <= h));
    };
}
// Each 64-bit mask represents 64 adjacent samples, or 16 pixels of a 4x4 grid.
template<class Shape>
void raster(const Shape &shape, Transform t, SampleSpan box, SampleTarget target) {
    const auto test = vectorTest(shape, t);
    D offsets{}, pixel{}, subpixel{};
    for (int i = 0; i < lanes; ++i) {
        offsets[i] = (i + .5) * box.step;
        pixel[i] = i / 4;
        subpixel[i] = ((i % 4) + .5) * .25;
    }
    const int dy = target.blend ? 4 : 1;
    for (int x = box.left; x < box.right; x += 64) {
        const int n = std::min(64, box.right - x);
        const quint64 valid = ~quint64(0) >> (64 - n);
        // Precompute the columns once. Preserve the scalar rounding order even
        // for fractional canvas offsets and for SSE2 half-cell vectors.
        D columns[64 / lanes];
        for (int i = 0; i < n; i += lanes) {
            if (target.blend) {
                columns[i / lanes] = (splat(box.x0) + (pixel + double((x + i) / 4)))
                                   + (subpixel + ((i % 4) * .25));
            }
            else {
                columns[i / lanes] = splat(box.x0) + (offsets + (x + i) * box.step);
            }
        }
        for (int y = box.top; y < box.bottom; y += dy) {
            quint64 hits[4]{};
            for (int j = 0; j < dy; ++j) {
                const double py = target.blend ? box.y0 - y / 4 - (j + .5) * .25
                                               : box.y0 - (y + .5) * box.step;
                quint64 bits = 0;
                for (int i = 0; i < n; i += lanes) {
                    const D px = columns[i / lanes];
                    bits |= quint64(maskOf(test(px, py))) << i;
                }
                hits[j] = bits & valid;
            }
            target.write(x, y, n, hits);
        }
    }
}
