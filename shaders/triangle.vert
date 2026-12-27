struct Triangle {
    dvec2 a, b, c;
    uint order, polarity;
    uvec2 padding;
};
layout(std430, binding = 0) readonly buffer Batch { Triangle shapes[]; };
layout(std430, binding = 1) readonly buffer Visible { uint visibleIndices[]; };
uniform bool indexed;
uniform dvec2 pixelOffset;
uniform dvec2 cameraCenter;
uniform double pixelsPerUnit;
uniform vec2 targetSize;
flat out float material;

void main() {
    uint id = indexed ? visibleIndices[gl_InstanceID] : uint(gl_InstanceID);
    Triangle t = shapes[id];
    dvec2 p = gl_VertexID == 0 ? t.a : gl_VertexID == 1 ? t.b : t.c;
    vec2 screen = vec2((p - cameraCenter) * pixelsPerUnit - pixelOffset);
    if (excluded(t.order)) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        return;
    }
    material = highlight != 0u ? 1.0 : float(t.polarity);
    gl_Position = vec4(screen * 2.0 / targetSize, float(t.order + 1u) / 8388608.0 - 1.0, 1.0);
}
