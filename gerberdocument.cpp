#include "gerberdocument.h"

#include <stdexcept>
#include <type_traits>
#include <utility>

namespace GerbLens {

template<typename T>
static constexpr OperationType operationTypeOf() {
    if constexpr (std::is_same_v<T, Flash>) {
        return OperationType::Flash;
    }
    else if constexpr (std::is_same_v<T, Draw>) {
        return OperationType::Draw;
    }
    else if constexpr (std::is_same_v<T, Region>) {
        return OperationType::Region;
    }
    else {
        static_assert(std::is_same_v<T, ArcDraw>,
                      "Unsupported Gerber operation type.");
        return OperationType::ArcDraw;
    }
}

template<typename T>
static void appendOperation(std::vector<T> &data,
                            std::vector<Operation> &operations,
                            const T &value,
                            Polarity polarity) {
    constexpr auto type = operationTypeOf<T>();

    if (!std::in_range<std::uint32_t>(data.size())) {
        throw std::length_error("Too many primitives.");
    }

    const auto index = static_cast<std::uint32_t>(data.size());

    data.push_back(value);

    try {
        operations.push_back({index, type, polarity});
    }
    catch (...) {
        data.pop_back();
        throw;
    }
}

void GerberDocument::append(const Region &region, Polarity polarity) {
    appendOperation(regionData, operationData, region, polarity);
}

void GerberDocument::append(const Flash &flash, Polarity polarity) {
    appendOperation(flashData, operationData, flash, polarity);
}

void GerberDocument::append(const Draw &draw, Polarity polarity) {
    appendOperation(drawData, operationData, draw, polarity);
}

void GerberDocument::append(const ArcDraw &arc, Polarity polarity) {
    appendOperation(arcData, operationData, arc, polarity);
}

} // namespace GerbLens
