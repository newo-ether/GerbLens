#ifndef PRIMITIVES_H
#define PRIMITIVES_H

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace GerbLens {

class RoundRect;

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

} // namespace GerbLens

#endif // PRIMITIVES_H
