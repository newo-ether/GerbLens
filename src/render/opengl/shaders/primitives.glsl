// Matches RoundRect in primitives.h. Use in a std430 storage block.
struct RoundRect {
    dvec2 center;
    dvec2 halfExtent;
    dvec2 axisX;
    double radius;
    uint order;
    uint polarity;
};

const uint CAP_ROUND = 0u;
const uint CAP_FLAT = 1u;
const uint CAP_SQUARE = 2u;

const uint ARC_MINOR = 0u;
const uint ARC_MAJOR = 1u;
const uint ARC_FULL = 2u;
const uint ARC_ZERO = 3u;

// Matches ArcGPU in primitives.h (std430). Directions are ordered CCW.
struct Arc {
    dvec2 center;
    vec2 startDirection;
    vec2 endDirection;
    double radius;
    double width;
    uint capStyle;
    uint order;
    uint polarity;
    uint sweepType;
};
