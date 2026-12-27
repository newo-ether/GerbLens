layout(std430, binding = 0) readonly buffer Batch {
    RoundRect shapes[];
};

layout(std430, binding = 1) readonly buffer Visible {
    uint visibleIndices[];
};

uniform bool indexed;
uniform dvec2 pixelOffset;
uniform dvec2 cameraCenter;
uniform double pixelsPerUnit;
uniform vec2 targetSize;

flat out float material;
flat out dvec2 imageCenter;
flat out vec2 halfExtent;
flat out vec2 axisX;
flat out float radius;

void main() {
    uint id = indexed ? visibleIndices[gl_InstanceID] : uint(gl_InstanceID);
    RoundRect shape = shapes[id];

    halfExtent = vec2(shape.halfExtent * pixelsPerUnit);
    radius = clamp(
        float(shape.radius * pixelsPerUnit),
        0.0,
        min(halfExtent.x, halfExtent.y)
    );

    axisX = vec2(shape.axisX);
    vec2 axisY = vec2(-axisX.y, axisX.x);

    imageCenter = (shape.center - cameraCenter) * pixelsPerUnit;
    vec2 center = vec2(imageCenter - pixelOffset);

    vec2 corner = vec2(
        gl_VertexID & 1,
        gl_VertexID >> 1
    ) * 2.0 - 1.0;

    vec2 localPosition = corner * (halfExtent + 1.0);

    vec2 screen = center + mat2(axisX, axisY) * localPosition;

    if (excluded(shape.order)) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        return;
    }
    material = highlight != 0u ? 1.0 : float(shape.polarity);
    gl_Position = vec4(screen * 2.0 / targetSize, float(shape.order + 1u) / 8388608.0 - 1.0, 1.0);
}
