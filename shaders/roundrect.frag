in vec2 localPosition;
flat in vec2 halfExtent;
flat in vec2 axisX;
flat in float radius;

layout(location = 0) out vec4 color;

void main() {
    if (any(lessThanEqual(halfExtent, vec2(0.0)))) {
        discard;
    }

    float alpha = coverage(
        localPosition,
        halfExtent,
        radius,
        axisX
    );

    color = vec4(1.0, 1.0, 1.0, alpha);
}
