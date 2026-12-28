#ifndef SPRING_H
#define SPRING_H

#include <cmath>

template<typename T>
class Spring {
public:
    Spring() = default;

    explicit Spring(T position, double omega = 25.0):
        position(position),
        target(position),
        omega(omega) {
    }

    void update(double dt) {
        const T y = position - target;
        const T b = velocity + y * omega;
        const double decay = std::exp(-omega * dt);

        position = target + (y + b * dt) * decay;
        velocity = (velocity - b * (omega * dt)) * decay;
    }

    T position{};
    T velocity{};
    T target{};

    double omega = 25.0;
};

#endif // SPRING_H
