// Matches RoundRect in primitives.h. Use in a std430 storage block.
struct RoundRect {
    dvec2 center;
    dvec2 halfExtent;
    dvec2 axisX;
    double radius;
    uint order;
    uint polarity;
};
