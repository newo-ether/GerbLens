flat in float material;
uniform bool ordered;
flat in dvec2 imageCenter;
flat in float radius;
flat in float halfWidth;
flat in vec2 startDirection;
flat in vec2 endDirection;
flat in uint sweepType;
flat in uint capStyle;

uniform bool antialias;
uniform dvec2 pixelOffset;
uniform vec2 targetSize;

layout(location = 0) out vec4 color;

void main() {
    // Reconstruct the same pixel center regardless of the tile boundaries.
    dvec2 pixel = dvec2(gl_FragCoord.xy - targetSize * 0.5) + pixelOffset;
    vec2 p = vec2(pixel - imageCenter);
    float alpha = antialias
        ? coverage(p, startDirection, endDirection, radius, halfWidth, sweepType, capStyle)
        : float(sdArc(p, startDirection, endDirection, radius, halfWidth, sweepType, capStyle) <= 0.0);
    if (alpha == 0.0) {
        discard;
    }
    color = ordered ? vec4(material) : vec4(1.0, 1.0, 1.0, alpha);
}
