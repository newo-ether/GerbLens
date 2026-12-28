#ifndef RASTERISA_H
#define RASTERISA_H

#include <QByteArray>
#include <QtGlobal>

#if defined(__x86_64__) && defined(__GNUC__) && !defined(__clang__)
#define GERBLENS_X86_SIMD 1
#include <immintrin.h>
#endif

namespace GerbLens {

enum class RasterIsa { Scalar, Sse2, Avx2, Avx512 };

// GCC's x86 runtime checks the OS-enabled vector state as well as CPUID.
// The optional diagnostic ceiling can only remove capabilities, never add any.
inline RasterIsa rasterIsa() {
    static const auto isa = [] {
#if defined(GERBLENS_X86_SIMD)
        const auto cap = qgetenv("GERBLENS_SIMD").toLower();
        if (cap == "scalar") {
            return RasterIsa::Scalar;
        }
        if (cap != "sse2" && __builtin_cpu_supports("avx2")) {
            if (cap != "avx2" && __builtin_cpu_supports("avx512f")) {
                return RasterIsa::Avx512;
            }
            return RasterIsa::Avx2;
        }
        return RasterIsa::Sse2;
#else
        return RasterIsa::Scalar;
#endif
    }();
    return isa;
}

inline const char *rasterIsaName() {
    switch (rasterIsa()) {
    case RasterIsa::Avx512: return "AVX-512F";
    case RasterIsa::Avx2: return "AVX2";
    case RasterIsa::Sse2: return "SSE2";
    default: return "scalar";
    }
}

} // namespace GerbLens
#endif
