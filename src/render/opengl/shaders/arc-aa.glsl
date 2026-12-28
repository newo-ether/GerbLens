float radialSegmentDistanceSquared(
    vec2 p,
    vec2 direction,
    float inner,
    float outer
) {
    float t = clamp(dot(p, direction), inner, outer);

    vec2 delta = p - direction * t;

    return dot(delta, delta);
}

bool insideArcSweep(
    vec2 p,
    vec2 a,
    vec2 b,
    uint sweepType
) {
    if (all(equal(a, b))) {
        return sweepType == ARC_MAJOR;
    }

    float fromStart = -dot(p, vec2(a.y, -a.x));
    float toEnd = -dot(p, vec2(-b.y, b.x));

    return sweepType == ARC_MINOR
        ? fromStart > 0.0 && toEnd > 0.0
        : fromStart >= 0.0 || toEnd >= 0.0;
}

float sdFlatArc(
    vec2 p,
    vec2 a,
    vec2 b,
    float inner,
    float outer,
    uint sweepType
) {
    bool insideSweep = insideArcSweep(p, a, b, sweepType);

    float distanceA = radialSegmentDistanceSquared(
        p, a, inner, outer
    );

    float distanceB = radialSegmentDistanceSquared(
        p, b, inner, outer
    );

    float endDistance = sqrt(min(distanceA, distanceB));

    if (!insideSweep) {
        return endDistance;
    }

    float r = length(p);
    float radialDistance = max(inner - r, r - outer);

    return max(radialDistance, -endDistance);
}

float sdRoundArc(
    vec2 p,
    vec2 a,
    vec2 b,
    float radius,
    float halfWidth,
    uint sweepType
) {
    if (insideArcSweep(p, a, b, sweepType)) {
        return abs(length(p) - radius) - halfWidth;
    }

    vec2 deltaA = p - a * radius;
    vec2 deltaB = p - b * radius;

    float distanceA = dot(deltaA, deltaA);
    float distanceB = dot(deltaB, deltaB);

    return sqrt(min(distanceA, distanceB)) - halfWidth;
}

float sdSquareCap(
    vec2 p,
    vec2 direction,
    vec2 tangent,
    float radius,
    float halfWidth
) {
    vec2 delta = p - direction * radius;

    vec2 local = vec2(
        dot(delta, direction),
        dot(p, tangent)
    );

    float h = halfWidth * 0.5;

    local.y -= h;

    vec2 q = abs(local) - vec2(halfWidth, h);

    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0);
}

float sdSquareArc(
    vec2 p,
    vec2 a,
    vec2 b,
    float radius,
    float halfWidth,
    uint sweepType
) {
    float inner = max(0.0, radius - halfWidth);
    float outer = radius + halfWidth;

    float body = sdFlatArc(
        p, a, b, inner, outer, sweepType
    );

    vec2 from = vec2(a.y, -a.x);
    vec2 to = vec2(-b.y, b.x);

    float startCap = sdSquareCap(
        p, a, from, radius, halfWidth
    );

    float endCap = sdSquareCap(
        p, b, to, radius, halfWidth
    );

    return min(body, min(startCap, endCap));
}

float sdFullArc(
    vec2 p,
    float radius,
    float halfWidth
) {
    float r = length(p);

    if (halfWidth >= radius) {
        return r - (radius + halfWidth);
    }

    return abs(r - radius) - halfWidth;
}

float sdZeroArc(
    vec2 p,
    vec2 direction,
    float radius,
    float halfWidth,
    uint capStyle
) {
    vec2 delta = p - direction * radius;

    if (capStyle == CAP_ROUND) {
        return length(delta) - halfWidth;
    }

    vec2 tangent = vec2(-direction.y, direction.x);

    vec2 local = vec2(
        dot(delta, direction),
        dot(delta, tangent)
    );

    vec2 q = abs(local) - halfWidth;

    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0);
}

float sdArc(
    vec2 p,
    vec2 a,
    vec2 b,
    float radius,
    float halfWidth,
    uint sweepType,
    uint capStyle
) {
    if (sweepType == ARC_FULL) {
        return sdFullArc(p, radius, halfWidth);
    }

    if (sweepType == ARC_ZERO) {
        return sdZeroArc(
            p, a, radius, halfWidth, capStyle
        );
    }

    if (capStyle == CAP_ROUND) {
        return sdRoundArc(
            p, a, b, radius, halfWidth, sweepType
        );
    }

    if (capStyle == CAP_SQUARE) {
        return sdSquareArc(
            p, a, b, radius, halfWidth, sweepType
        );
    }

    float inner = max(0.0, radius - halfWidth);
    float outer = radius + halfWidth;

    return sdFlatArc(
        p, a, b, inner, outer, sweepType
    );
}

float coverage(
    vec2 p,
    vec2 a,
    vec2 b,
    float radius,
    float halfWidth,
    uint sweepType,
    uint capStyle
) {
    if (halfWidth <= 0.0) {
        return 0.0;
    }

    if (sweepType == ARC_ZERO && capStyle == CAP_FLAT) {
        return 0.0;
    }

    float d = sdArc(
        p, a, b, radius, halfWidth, sweepType, capStyle
    );

    if (abs(d) > 0.707107) {
        return d < 0.0 ? 1.0 : 0.0;
    }

    float hits = 0.0;

    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            vec2 offset = (vec2(x, y) - 1.5) * 0.25;

            float sampleDistance = sdArc(
                p + offset,
                a, b, radius, halfWidth,
                sweepType, capStyle
            );

            hits += sampleDistance <= 0.0 ? 1.0 : 0.0;
        }
    }

    return hits / 16.0;
}
