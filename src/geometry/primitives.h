#ifndef PRIMITIVES_H
#define PRIMITIVES_H

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace GerbLens {

class RoundRect;
class Arc;

// Matches RoundRect in shaders/primitives.glsl (std430).
struct alignas(16) RoundRectPOD {
    using ShapeType = RoundRect;

    double center[2];
    double halfExtent[2]; // Outer half extents, including the corner radius.
    double axisX[2];      // Unit vector in world space: (cos(theta), sin(theta)).
    double radius;
    std::uint32_t order;
    std::uint32_t polarity;
};

static_assert(std::is_standard_layout_v<RoundRectPOD>);
static_assert(std::is_trivially_copyable_v<RoundRectPOD>);
static_assert(alignof(RoundRectPOD) == 16);
static_assert(sizeof(RoundRectPOD) == 64);
static_assert(offsetof(RoundRectPOD, center) == 0);
static_assert(offsetof(RoundRectPOD, halfExtent) == 16);
static_assert(offsetof(RoundRectPOD, axisX) == 32);
static_assert(offsetof(RoundRectPOD, radius) == 48);
static_assert(offsetof(RoundRectPOD, order) == 56);
static_assert(offsetof(RoundRectPOD, polarity) == 60);

struct alignas(16) ArcPOD {
    using ShapeType = Arc;

    double center[2];
    double radius;
    double startAngle;
    double sweepAngle;
    double width;
    std::uint32_t capStyle;
    std::uint32_t order;
    std::uint32_t polarity;
    std::uint32_t reserved;
};

static_assert(std::is_standard_layout_v<ArcPOD>);
static_assert(std::is_trivially_copyable_v<ArcPOD>);
static_assert(alignof(ArcPOD) == 16);
static_assert(sizeof(ArcPOD) == 64);
static_assert(offsetof(ArcPOD, center) == 0);
static_assert(offsetof(ArcPOD, radius) == 16);
static_assert(offsetof(ArcPOD, startAngle) == 24);
static_assert(offsetof(ArcPOD, sweepAngle) == 32);
static_assert(offsetof(ArcPOD, width) == 40);
static_assert(offsetof(ArcPOD, capStyle) == 48);
static_assert(offsetof(ArcPOD, order) == 52);
static_assert(offsetof(ArcPOD, polarity) == 56);
static_assert(offsetof(ArcPOD, reserved) == 60);

enum class ArcSweep : std::uint32_t {
    Minor = 0,
    Major = 1,
    Full = 2,
    Zero = 3
};

// Matches Arc in shaders/primitives.glsl (std430). Directions are ordered CCW.
struct alignas(16) ArcGPU {
    double center[2];
    float startDirection[2];
    float endDirection[2];
    double radius;
    double width;
    std::uint32_t capStyle;
    std::uint32_t order;
    std::uint32_t polarity;
    std::uint32_t sweepType;
};

static_assert(std::is_standard_layout_v<ArcGPU>);
static_assert(std::is_trivially_copyable_v<ArcGPU>);
static_assert(alignof(ArcGPU) == 16);
static_assert(sizeof(ArcGPU) == 64);
static_assert(offsetof(ArcGPU, center) == 0);
static_assert(offsetof(ArcGPU, startDirection) == 16);
static_assert(offsetof(ArcGPU, endDirection) == 24);
static_assert(offsetof(ArcGPU, radius) == 32);
static_assert(offsetof(ArcGPU, width) == 40);
static_assert(offsetof(ArcGPU, capStyle) == 48);
static_assert(offsetof(ArcGPU, order) == 52);
static_assert(offsetof(ArcGPU, polarity) == 56);
static_assert(offsetof(ArcGPU, sweepType) == 60);

} // namespace GerbLens

#endif // PRIMITIVES_H
