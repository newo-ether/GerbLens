layout(std430, binding = 0) readonly buffer Batch {
    Arc shapes[];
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

flat out float radius;
flat out float halfWidth;
flat out vec2 startDirection;
flat out vec2 endDirection;
flat out uint sweepType;
flat out uint capStyle;

void main() {
    uint id = indexed ? visibleIndices[gl_InstanceID] : uint(gl_InstanceID);
    Arc shape = shapes[id];

    imageCenter = (shape.center - cameraCenter) * pixelsPerUnit;
    vec2 center = vec2(imageCenter - pixelOffset);

    radius = float(shape.radius * pixelsPerUnit);
    halfWidth = float(shape.width * pixelsPerUnit * 0.5);

    startDirection = shape.startDirection;
    endDirection = shape.endDirection;

    sweepType = shape.sweepType;
    capStyle = shape.capStyle;

    float outer = radius + halfWidth;

    vec2 boxMin = vec2(-outer);
    vec2 boxMax = vec2(outer);

    if (sweepType != ARC_FULL) {
        float inner = max(0.0, radius - halfWidth);

        vec2 a = startDirection;
        vec2 b = endDirection;

        vec2 outerA = a * outer;
        vec2 outerB = b * outer;
        vec2 innerA = a * inner;
        vec2 innerB = b * inner;

        boxMin = min(min(outerA, outerB), min(innerA, innerB));
        boxMax = max(max(outerA, outerB), max(innerA, innerB));

        vec4 fromStart = vec4(-a.y, a.x, a.y, -a.x);
        vec4 toEnd = vec4(b.y, -b.x, -b.y, b.x);

        bvec4 includeAxis = bvec4(false);

        if (sweepType == ARC_MINOR) {
            includeAxis = greaterThan(
                min(fromStart, toEnd), vec4(0.0)
            );
        }
        else if (sweepType == ARC_MAJOR) {
            includeAxis = greaterThanEqual(
                max(fromStart, toEnd), vec4(0.0)
            );
        }

        boxMax = mix(boxMax, vec2(outer), includeAxis.xy);
        boxMin = mix(boxMin, vec2(-outer), includeAxis.zw);

        if (capStyle == CAP_ROUND) {
            vec2 start = a * radius;
            vec2 end = b * radius;

            boxMin = min(boxMin, min(start, end) - halfWidth);
            boxMax = max(boxMax, max(start, end) + halfWidth);
        }
        else if (capStyle == CAP_SQUARE) {
            vec2 from = vec2(a.y, -a.x) * halfWidth;
            vec2 to = vec2(-b.y, b.x) * halfWidth;

            float capInner = radius - halfWidth;

            vec2 capInnerA = a * capInner;
            vec2 capInnerB = b * capInner;

            vec2 minA = min(outerA, capInnerA);
            vec2 maxA = max(outerA, capInnerA);
            vec2 minB = min(outerB, capInnerB);
            vec2 maxB = max(outerB, capInnerB);

            boxMin = min(boxMin, minA + min(from, vec2(0.0)));
            boxMax = max(boxMax, maxA + max(from, vec2(0.0)));

            boxMin = min(boxMin, minB + min(to, vec2(0.0)));
            boxMax = max(boxMax, maxB + max(to, vec2(0.0)));
        }
    }

    boxMin -= 1.0;
    boxMax += 1.0;

    bvec2 corner = bvec2(
        gl_VertexID & 1,
        gl_VertexID >> 1
    );

    vec2 localPosition = mix(boxMin, boxMax, corner);

    vec2 screen = center + localPosition;

    if (excluded(shape.order)) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        return;
    }
    material = highlight != 0u ? 1.0 : float(shape.polarity);
    gl_Position = vec4(screen * 2.0 / targetSize, float(shape.order + 1u) / 8388608.0 - 1.0, 1.0);
}
