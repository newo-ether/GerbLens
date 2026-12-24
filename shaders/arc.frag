in vec2 localPosition;

flat in float radius;
flat in float halfWidth;
flat in vec2 startDirection;
flat in vec2 endDirection;
flat in uint sweepType;
flat in uint capStyle;

layout(location = 0) out vec4 color;

void main() {
    float alpha = coverage(
        localPosition,
        startDirection,
        endDirection,
        radius,
        halfWidth,
        sweepType,
        capStyle
    );

    color = vec4(1.0, 1.0, 1.0, alpha);
}
