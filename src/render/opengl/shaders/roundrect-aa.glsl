float sdRoundRect(vec2 p, vec2 halfExtent, float radius) {
    vec2 q = abs(p) - (halfExtent - radius);
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
}

float coverage(vec2 p, vec2 halfExtent, float radius, vec2 axisX) {
    float d = sdRoundRect(p, halfExtent, radius);
    if (abs(d) > 0.707107) {
        return d < 0.0 ? 1.0 : 0.0;
    }

    vec2 axisY = vec2(-axisX.y, axisX.x);
    float hits = 0.0;
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            vec2 offset = (vec2(x, y) - 1.5) * 0.25;
            vec2 local = vec2(dot(offset, axisX), dot(offset, axisY));
            hits += sdRoundRect(p + local, halfExtent, radius) <= 0.0 ? 1.0 : 0.0;
        }
    }
    return hits / 16.0;
}
