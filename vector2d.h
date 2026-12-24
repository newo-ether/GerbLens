#ifndef VECTOR2D_H
#define VECTOR2D_H

#include <cmath>
#include <concepts>

namespace GerbLens {

template<std::floating_point T>
class Vector2D {
public:
    T x = 0;
    T y = 0;

    constexpr Vector2D() = default;

    constexpr explicit Vector2D(T n):
        x(n),
        y(n) {}

    constexpr Vector2D(T x, T y):
        x(x),
        y(y) {}

    constexpr Vector2D operator+(Vector2D v) const {
        return {x + v.x, y + v.y};
    }

    constexpr Vector2D operator-(Vector2D v) const {
        return {x - v.x, y - v.y};
    }

    constexpr Vector2D operator-() const {
        return {-x, -y};
    }

    constexpr Vector2D operator*(Vector2D v) const {
        return {x * v.x, y * v.y};
    }

    constexpr Vector2D operator*(T n) const {
        return {x * n, y * n};
    }

    friend constexpr Vector2D operator*(T n, Vector2D v) {
        return v * n;
    }

    constexpr Vector2D operator/(T n) const {
        return {x / n, y / n};
    }

    constexpr Vector2D &operator+=(Vector2D v) {
        x += v.x;
        y += v.y;
        return *this;
    }

    constexpr Vector2D &operator-=(Vector2D v) {
        x -= v.x;
        y -= v.y;
        return *this;
    }

    constexpr Vector2D &operator*=(Vector2D v) {
        x *= v.x;
        y *= v.y;
        return *this;
    }

    constexpr Vector2D &operator*=(T n) {
        x *= n;
        y *= n;
        return *this;
    }

    constexpr Vector2D &operator/=(T n) {
        x /= n;
        y /= n;
        return *this;
    }

    static constexpr T Dot(Vector2D a, Vector2D b) {
        return a.x * b.x + a.y * b.y;
    }

    static constexpr T Cross(Vector2D a, Vector2D b) {
        return a.x * b.y - a.y * b.x;
    }

    static constexpr T LengthSquared(Vector2D v) {
        return Dot(v, v);
    }

    static T Length(Vector2D v) {
        return std::hypot(v.x, v.y);
    }

    static Vector2D Normalize(Vector2D v) {
        T length = Length(v);
        return length == 0 ? Vector2D{} : v / length;
    }

    static constexpr Vector2D Perpendicular(Vector2D v) {
        return {-v.y, v.x};
    }
};

using Vector2Df = Vector2D<float>;
using Vector2Dd = Vector2D<double>;

} // namespace GerbLens

#endif // VECTOR2D_H
