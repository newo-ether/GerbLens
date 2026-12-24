layout(std430, binding = 0) readonly buffer Batch {
    RoundRect shapes[];
};

uniform dvec2 cameraCenter;
uniform double pixelsPerUnit;
uniform vec2 targetSize;

out vec2 localPosition;
flat out vec2 halfExtent;
flat out vec2 axisX;
flat out float radius;

void main() {
    RoundRect shape = shapes[gl_InstanceID];

    halfExtent = vec2(shape.halfExtent * pixelsPerUnit);
    radius = clamp(
        float(shape.radius * pixelsPerUnit),
        0.0,
        min(halfExtent.x, halfExtent.y)
    );

    axisX = vec2(shape.axisX);
    vec2 axisY = vec2(-axisX.y, axisX.x);

    vec2 center = vec2(
        (shape.center - cameraCenter) * pixelsPerUnit
    );

    vec2 corner = vec2(
        gl_VertexID & 1,
        gl_VertexID >> 1
    ) * 2.0 - 1.0;

    localPosition = corner * (halfExtent + 1.0);

    vec2 screen = center + mat2(axisX, axisY) * localPosition;

    gl_Position = vec4(screen * 2.0 / targetSize, 0.0, 1.0);
}
