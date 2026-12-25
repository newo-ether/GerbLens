#ifndef POLARITY_H
#define POLARITY_H

#include <cstdint>

namespace GerbLens {

enum class Polarity : std::uint8_t {
    Clear = 0,
    Dark = 1
};

} // namespace GerbLens

#endif // POLARITY_H
