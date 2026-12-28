flat in float material;
uniform bool ordered;
flat in dvec2 imageCenter;
flat in vec2 halfExtent;
flat in vec2 axisX;
flat in float radius;

uniform bool antialias;
uniform dvec2 pixelOffset;
uniform vec2 targetSize;

layout(location = 0) out vec4 color;

void main() {
    if (any(lessThanEqual(halfExtent, vec2(0.0)))) {
        discard;
    }
    dvec2 pixel = dvec2(gl_FragCoord.xy - targetSize * 0.5) + pixelOffset;
    vec2 delta = vec2(pixel - imageCenter);
    vec2 p = vec2(dot(delta, axisX), dot(delta, vec2(-axisX.y, axisX.x)));
    float alpha = antialias
        ? coverage(p, halfExtent, radius, axisX)
        : float(sdRoundRect(p, halfExtent, radius) <= 0.0);
    if (alpha == 0.0) {
        discard;
    }
    color = ordered ? vec4(material) : vec4(1.0, 1.0, 1.0, alpha);
}
